// See tsvitch/include/core/kodi_addon_host.hpp. Whole file is compiled only
// under TSVITCH_KODI_ADDONS, so a default build never touches CPython.

#ifdef TSVITCH_KODI_ADDONS

// Python.h must come first; PY_SSIZE_T_CLEAN is required for "#" arg formats.
#define PY_SSIZE_T_CLEAN
#include <Python.h>

#include "core/kodi_addon_host.hpp"

#include <chrono>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

#include <cpr/cpr.h>
#include <nlohmann/json.hpp>

#ifdef __SWITCH__
#include <switch.h>  // socketInitializeDefault / socketExit
// newlib/libnx has no pause(); CPython's PyThread_hang_thread references it.
extern "C" int pause(void) {
    for (;;) svcSleepThread(1000000000ULL);
}
#endif

namespace tsvitch {

namespace {

// Record a diagnostic line to the SD, next to the engine (<config>/kodi), so a
// failure that happens before any UI -- CPython init, importing host -- can be
// read back (e.g. over FTP) on a build with no nxlink/stdout. No-op off Switch.
void kodiDiag(const std::string& hostDir, const std::string& msg) {
#ifdef __SWITCH__
    std::string path = hostDir;
    const auto slash = path.find_last_of('/');
    if (slash != std::string::npos) path = path.substr(0, slash);  // drop trailing "/host"
    path += "/last_error.log";
    if (FILE* f = std::fopen(path.c_str(), "a")) {
        std::fputs(msg.c_str(), f);
        std::fputc('\n', f);
        std::fclose(f);
    }
#else
    (void)hostDir;
    (void)msg;
#endif
}

// Prepend a directory to sys.path (no-op on failure).
void addSysPath(const std::string& path) {
    PyObject* sysPath = PySys_GetObject("path");  // borrowed reference
    if (sysPath == nullptr) return;
    PyObject* entry = PyUnicode_FromString(path.c_str());
    if (entry == nullptr) return;
    if (!PySequence_Contains(sysPath, entry)) {
        PyList_Insert(sysPath, 0, entry);
    }
    Py_DECREF(entry);
}

// ---- HTTP bridge ----------------------------------------------------------
// A built-in `_tsvitch_http` module backed by cpr (curl). Addons reach it via a
// urllib handler installed by _tsvitch_urllib.py, so Python needs no `ssl`
// module — essential on Switch, which has no OpenSSL.
PyObject* tsvitch_http_request(PyObject* /*self*/, PyObject* args) {
    const char* url    = nullptr;
    const char* method = nullptr;
    PyObject* headersObj = nullptr;
    const char* body   = nullptr;
    Py_ssize_t bodyLen = 0;
    long timeoutMs     = 30000;
    if (!PyArg_ParseTuple(args, "ssOy#l", &url, &method, &headersObj, &body, &bodyLen, &timeoutMs)) {
        return nullptr;
    }

    cpr::Header header;
    if (headersObj != nullptr && PyDict_Check(headersObj)) {
        PyObject *k = nullptr, *v = nullptr;
        Py_ssize_t pos = 0;
        while (PyDict_Next(headersObj, &pos, &k, &v)) {
            const char* ks = PyUnicode_Check(k) ? PyUnicode_AsUTF8(k) : nullptr;
            const char* vs = PyUnicode_Check(v) ? PyUnicode_AsUTF8(v) : nullptr;
            if (ks != nullptr && vs != nullptr) header[ks] = vs;
        }
    }

    const std::string u = url;
    const std::string m = method;
    const std::string b(body != nullptr ? body : "", body != nullptr ? static_cast<size_t>(bodyLen) : 0);

    long status = 0;
    std::string respBody, finalUrl, reason, cprErr;
    std::vector<std::pair<std::string, std::string>> respHeaders;

    Py_BEGIN_ALLOW_THREADS
    cpr::Session session;
    session.SetUrl(cpr::Url{u});
    session.SetHeader(header);
    session.SetTimeout(cpr::Timeout{std::chrono::milliseconds(timeoutMs)});
    if (!b.empty()) session.SetBody(cpr::Body{b});
    cpr::Response r;
    if (m == "POST") {
        r = session.Post();
    } else if (m == "PUT") {
        r = session.Put();
    } else if (m == "HEAD") {
        r = session.Head();
    } else if (m == "DELETE") {
        r = session.Delete();
    } else {
        r = session.Get();
    }
    status   = r.status_code;
    respBody = r.text;
    finalUrl = r.url.c_str();
    reason   = r.status_line;
    for (const auto& kv : r.header) respHeaders.emplace_back(kv.first, kv.second);
    if (r.error) cprErr = r.error.message;
    Py_END_ALLOW_THREADS

    if (status == 0) {
        PyErr_SetString(PyExc_OSError, cprErr.empty() ? "request failed" : cprErr.c_str());
        return nullptr;
    }

    PyObject* hlist = PyList_New(0);
    for (const auto& kv : respHeaders) {
        PyObject* t = Py_BuildValue("(ss)", kv.first.c_str(), kv.second.c_str());
        if (t != nullptr) {
            PyList_Append(hlist, t);
            Py_DECREF(t);
        }
    }
    PyObject* bodyBytes = PyBytes_FromStringAndSize(respBody.data(), static_cast<Py_ssize_t>(respBody.size()));
    return Py_BuildValue("(isNNs)", static_cast<int>(status), reason.c_str(), hlist, bodyBytes, finalUrl.c_str());
}

PyMethodDef TsvitchHttpMethods[] = {
    {"request", tsvitch_http_request, METH_VARARGS,
     "request(url, method, headers_dict, body_bytes, timeout_ms)"
     " -> (status, reason, headers, body, final_url)"},
    {nullptr, nullptr, 0, nullptr},
};

PyModuleDef tsvitchHttpModule = {
    PyModuleDef_HEAD_INIT, "_tsvitch_http", "TsVitch HTTP bridge (curl-backed).", -1,
    TsvitchHttpMethods,    nullptr,         nullptr,                               nullptr, nullptr,
};

PyObject* PyInit__tsvitch_http() { return PyModule_Create(&tsvitchHttpModule); }

// Bring the interpreter up, registering the built-in HTTP module first so it is
// importable (AppendInittab must run before Py_Initialize). On Switch there is
// no installed Python prefix and no dynamic loading, so we also start the libnx
// socket service and point CPython at the stdlib zip + engine dir explicitly
// (both materialized on the SD card next to each other).
void ensureInterpreter(const std::string& hostDir) {
    if (Py_IsInitialized()) return;
    PyImport_AppendInittab("_tsvitch_http", &PyInit__tsvitch_http);
#ifdef __SWITCH__
    socketInitializeDefault();

    std::string parent = hostDir;
    const auto slash = parent.find_last_of('/');
    if (slash != std::string::npos) parent = parent.substr(0, slash);
    const std::string stdlibZip = parent + "/python3.14.zip";

    PyConfig config;
    PyConfig_InitPythonConfig(&config);
    // Switch has no getrandom()/getentropy()/dev/urandom, so CPython's startup
    // hash randomization aborts init ("failed to get random numbers to
    // initialize Python"). Use a fixed hash seed so init needs no OS entropy.
    config.use_hash_seed = 1;
    config.hash_seed     = 0;
    config.module_search_paths_set = 1;
    PyWideStringList_Append(&config.module_search_paths, Py_DecodeLocale(stdlibZip.c_str(), nullptr));
    PyWideStringList_Append(&config.module_search_paths, Py_DecodeLocale(hostDir.c_str(), nullptr));
    kodiDiag(hostDir, std::string("init: stdlib=") + stdlibZip);
    PyStatus status = Py_InitializeFromConfig(&config);
    PyConfig_Clear(&config);
    if (PyStatus_Exception(status)) {
        std::string m = "Py_InitializeFromConfig failed";
        if (status.err_msg != nullptr) m += std::string(": ") + status.err_msg;
        kodiDiag(hostDir, m);
    } else {
        kodiDiag(hostDir, "init: ok");
    }
#else
    (void)hostDir;
    Py_Initialize();
#endif
    if (Py_IsInitialized()) {
        // Initialization leaves the GIL held by this (the UI) thread. Addon
        // routes run on worker threads and acquire the GIL via
        // PyGILState_Ensure, which would deadlock forever against a GIL the UI
        // thread never released. Drop it here; every access (UI or worker) now
        // goes through PyGILState_Ensure/Release.
        PyEval_SaveThread();
    }
}

// Pull the current Python error (if any) into a readable string and clear it.
std::string fetchError() {
    if (PyErr_Occurred() == nullptr) return {};
    PyObject *type = nullptr, *value = nullptr, *tb = nullptr;
    PyErr_Fetch(&type, &value, &tb);
    PyErr_NormalizeException(&type, &value, &tb);

    std::string out = "Python error";
    PyObject* tbMod = PyImport_ImportModule("traceback");
    if (tbMod != nullptr) {
        PyObject* fmt = PyObject_CallMethod(
            tbMod, "format_exception", "OOO", type ? type : Py_None, value ? value : Py_None,
            tb ? tb : Py_None);
        if (fmt != nullptr) {
            PyObject* joined = PyUnicode_Join(PyUnicode_FromString(""), fmt);
            if (joined != nullptr) {
                const char* s = PyUnicode_AsUTF8(joined);
                if (s != nullptr) out = s;
                Py_DECREF(joined);
            }
            Py_DECREF(fmt);
        }
        Py_DECREF(tbMod);
    } else if (value != nullptr) {
        PyObject* str = PyObject_Str(value);
        if (str != nullptr) {
            const char* s = PyUnicode_AsUTF8(str);
            if (s != nullptr) out = s;
            Py_DECREF(str);
        }
    }
    Py_XDECREF(type);
    Py_XDECREF(value);
    Py_XDECREF(tb);
    return out;
}

// Ensure the interpreter is up with hostDir on sys.path, import `host`, and
// call host.<func>(*args) where each arg is a string. Returns the result as a
// std::string (the host function returns a str), and fills err with a Python
// traceback on failure. Caller holds no GIL.
std::string callHost(const std::string& hostDir, const char* func, const std::vector<std::string>& args,
                     std::string& err) {
    ensureInterpreter(hostDir);
    if (!Py_IsInitialized()) {
        err = "python init failed";
        kodiDiag(hostDir, std::string("callHost(") + func + "): python init failed");
        return {};
    }
    PyGILState_STATE gil = PyGILState_Ensure();
    std::string out;

    addSysPath(hostDir);

    PyObject* mod = PyImport_ImportModule("host");
    if (mod != nullptr) {
        PyObject* fn = PyObject_GetAttrString(mod, func);
        if (fn != nullptr) {
            PyObject* tuple = PyTuple_New(static_cast<Py_ssize_t>(args.size()));
            for (size_t i = 0; i < args.size(); ++i) {
                PyTuple_SetItem(tuple, static_cast<Py_ssize_t>(i), PyUnicode_FromString(args[i].c_str()));
            }
            PyObject* ret = PyObject_CallObject(fn, tuple);
            if (ret != nullptr) {
                if (PyUnicode_Check(ret)) {
                    const char* s = PyUnicode_AsUTF8(ret);
                    if (s != nullptr) out = s;
                }
                Py_DECREF(ret);
            }
            Py_DECREF(tuple);
            Py_DECREF(fn);
        }
        Py_DECREF(mod);
    }
    if (PyErr_Occurred() != nullptr) err = fetchError();
    if (!err.empty()) kodiDiag(hostDir, std::string("callHost(") + func + "): " + err);
    PyGILState_Release(gil);
    return out;
}

KodiAddonMeta parseMeta(const nlohmann::json& j) {
    KodiAddonMeta m;
    if (j.contains("id") && j["id"].is_string()) m.id = j["id"];
    if (j.contains("name") && j["name"].is_string()) m.name = j["name"];
    if (j.contains("version") && j["version"].is_string()) m.version = j["version"];
    if (j.contains("path") && j["path"].is_string()) m.path = j["path"];
    if (j.contains("provides") && j["provides"].is_string()) m.provides = j["provides"];
    return m;
}

std::map<std::string, std::string> toStringMap(const nlohmann::json& obj) {
    std::map<std::string, std::string> m;
    if (!obj.is_object()) return m;
    for (auto it = obj.begin(); it != obj.end(); ++it) {
        if (it.value().is_string()) {
            m[it.key()] = it.value().get<std::string>();
        } else if (!it.value().is_null()) {
            m[it.key()] = it.value().dump();
        }
    }
    return m;
}

}  // namespace

KodiAddonHost::KodiAddonHost(std::string pythonHostDir, std::string addonDir, std::string profileDir)
    : pythonHostDir_(std::move(pythonHostDir)),
      addonDir_(std::move(addonDir)),
      profileDir_(std::move(profileDir)) {
    if (!Py_IsInitialized()) {
        ensureInterpreter(pythonHostDir_);
        ownsInterpreter_ = Py_IsInitialized();
    }
    if (!Py_IsInitialized()) return;

    PyGILState_STATE gil = PyGILState_Ensure();
    addSysPath(pythonHostDir_);  // so `import host` / `import _kodihost` work
    ready_ = (PyErr_Occurred() == nullptr);
    if (!ready_) PyErr_Clear();
    PyGILState_Release(gil);
}

KodiAddonHost::~KodiAddonHost() {
    if (ownsInterpreter_ && Py_IsInitialized()) {
        PyGILState_Ensure();  // re-acquire the GIL released after init before teardown
        Py_FinalizeEx();
#ifdef __SWITCH__
        socketExit();
#endif
    }
}

std::string KodiAddonHost::runRouteJson(const std::string& route, int handle) {
    if (!Py_IsInitialized()) return {};
    PyGILState_STATE gil = PyGILState_Ensure();
    std::string result;

    PyObject* hostMod = PyImport_ImportModule("host");
    if (hostMod != nullptr) {
        PyObject* ret = PyObject_CallMethod(
            hostMod, "run_addon_json", "ssis", addonDir_.c_str(), route.c_str(), handle,
            profileDir_.c_str());
        if (ret != nullptr) {
            if (PyUnicode_Check(ret)) {
                const char* s = PyUnicode_AsUTF8(ret);
                if (s != nullptr) result = s;
            }
            Py_DECREF(ret);
        }
        Py_DECREF(hostMod);
    }
    if (PyErr_Occurred() != nullptr) {
        // Leave a JSON object describing the failure so callers have something.
        nlohmann::json err;
        err["error"] = fetchError();
        result = err.dump();
    }
    PyGILState_Release(gil);
    return result;
}

KodiRunResult KodiAddonHost::runRoute(const std::string& route, int handle) {
    KodiRunResult out;
    const std::string js = runRouteJson(route, handle);
    if (js.empty()) {
        out.error = "addon host returned nothing";
        return out;
    }

    nlohmann::json doc;
    try {
        doc = nlohmann::json::parse(js);
    } catch (const std::exception& e) {
        out.error = std::string("invalid JSON from host: ") + e.what();
        return out;
    }

    if (doc.contains("error") && !doc["error"].is_null()) {
        out.error = doc["error"].is_string() ? doc["error"].get<std::string>() : doc["error"].dump();
        return out;
    }

    out.ok = true;
    if (doc.contains("content") && doc["content"].is_string()) out.content = doc["content"];

    if (doc.contains("items") && doc["items"].is_array()) {
        for (const auto& it : doc["items"]) {
            KodiListItem item;
            if (it.contains("url") && it["url"].is_string()) item.url = it["url"];
            if (it.contains("label") && it["label"].is_string()) item.label = it["label"];
            if (it.contains("is_folder")) item.isFolder = it["is_folder"].get<bool>();
            if (it.contains("mimetype") && it["mimetype"].is_string()) item.mimetype = it["mimetype"];
            if (it.contains("art")) item.art = toStringMap(it["art"]);
            if (it.contains("properties")) item.properties = toStringMap(it["properties"]);
            out.items.push_back(std::move(item));
        }
    }

    if (doc.contains("resolved") && doc["resolved"].is_object()) {
        const auto& r = doc["resolved"];
        out.hasResolved = true;
        if (r.contains("url") && r["url"].is_string()) out.resolvedUrl = r["url"];
        if (r.contains("mimetype") && r["mimetype"].is_string()) out.resolvedMimeType = r["mimetype"];
        if (r.contains("properties")) out.resolvedProperties = toStringMap(r["properties"]);
    }

    return out;
}

KodiInstallResult kodiInstallAddon(const std::string& pythonHostDir, const std::string& zipPath,
                                   const std::string& destRoot) {
    KodiInstallResult result;
    std::string err;
    const std::string js = callHost(pythonHostDir, "install_addon_json", {zipPath, destRoot}, err);
    if (js.empty()) {
        result.error = err.empty() ? "addon host returned nothing" : err;
        return result;
    }
    try {
        nlohmann::json doc = nlohmann::json::parse(js);
        if (doc.contains("error") && !doc["error"].is_null()) {
            result.error =
                doc["error"].is_string() ? doc["error"].get<std::string>() : doc["error"].dump();
            return result;
        }
        result.meta = parseMeta(doc);
        result.ok   = !result.meta.id.empty();
        if (!result.ok) result.error = "addon has no id";
    } catch (const std::exception& e) {
        result.error = std::string("invalid JSON from host: ") + e.what();
    }
    return result;
}

std::vector<KodiAddonMeta> kodiListAddons(const std::string& pythonHostDir, const std::string& destRoot) {
    std::vector<KodiAddonMeta> out;
    std::string err;
    const std::string js = callHost(pythonHostDir, "list_addons_json", {destRoot}, err);
    if (js.empty()) return out;
    try {
        nlohmann::json doc = nlohmann::json::parse(js);
        if (doc.is_array()) {
            for (const auto& j : doc) out.push_back(parseMeta(j));
        }
    } catch (const std::exception&) {
        // Leave the list empty on a parse error.
    }
    return out;
}

}  // namespace tsvitch

#endif  // TSVITCH_KODI_ADDONS
