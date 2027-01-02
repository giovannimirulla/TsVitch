// See tsvitch/include/core/kodi_addon_host.hpp. Whole file is compiled only
// under TSVITCH_KODI_ADDONS, so a default build never touches CPython.

#ifdef TSVITCH_KODI_ADDONS

// Python.h must come first.
#include <Python.h>

#include "core/kodi_addon_host.hpp"

#include <nlohmann/json.hpp>

namespace tsvitch {

namespace {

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
    if (!Py_IsInitialized()) Py_Initialize();
    if (!Py_IsInitialized()) {
        err = "python init failed";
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
        Py_Initialize();
        ownsInterpreter_ = true;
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
        Py_FinalizeEx();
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
