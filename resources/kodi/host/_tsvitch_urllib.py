"""Route urllib HTTP(S) through TsVitch's C++ curl bridge (``_tsvitch_http``).

host.py calls :func:`install` when the engine runs embedded in TsVitch. It lets
addons use ``urllib.request`` without Python's ``ssl`` module, which the Switch
CPython build lacks (devkitPro ships no OpenSSL). On desktop it works too; the
C++ side does the TLS. A no-op when ``_tsvitch_http`` is not available (e.g. the
plain ``python3 host.py`` CLI), so normal urllib is left untouched there.
"""

import email.message
import io
import urllib.request
import urllib.response

_DEFAULT_TIMEOUT_MS = 30000


def _open(req):
    method = req.get_method()
    headers = {}
    headers.update(getattr(req, "unredirected_hdrs", {}) or {})
    headers.update(req.headers or {})

    data = req.data
    if data is None:
        data = b""
    elif isinstance(data, str):
        data = data.encode("utf-8")
    else:
        data = bytes(data)

    import _tsvitch_http

    status, reason, hdrs, body, final_url = _tsvitch_http.request(
        req.full_url,
        method,
        {str(k): str(v) for k, v in headers.items()},
        data,
        _DEFAULT_TIMEOUT_MS,
    )

    msg = email.message.Message()
    for key, value in hdrs:
        msg[key] = value
    resp = urllib.response.addinfourl(io.BytesIO(body), msg, final_url, status)
    resp.msg = reason or ""
    return resp


class _TsvitchHandler(urllib.request.BaseHandler):
    # Run before urllib's own HTTP/HTTPS handlers (handler_order 500).
    handler_order = 100

    def http_open(self, req):
        return _open(req)

    def https_open(self, req):
        return _open(req)


def install():
    """Install a global opener backed by the C++ bridge. Returns True if active.

    Builds the OpenerDirector by hand, deliberately without urllib's HTTP/HTTPS
    handlers, so the ``ssl`` module is never imported (it does not exist on
    Switch). No-op and returns False if the bridge module is unavailable.
    """
    try:
        import _tsvitch_http  # noqa: F401
    except ImportError:
        return False

    u = urllib.request
    opener = u.OpenerDirector()
    opener.add_handler(_TsvitchHandler())
    opener.add_handler(u.HTTPDefaultErrorHandler())
    opener.add_handler(u.HTTPErrorProcessor())
    opener.add_handler(u.UnknownHandler())
    u.install_opener(opener)
    return True
