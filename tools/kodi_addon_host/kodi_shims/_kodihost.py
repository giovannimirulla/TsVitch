# Holds the active host object that the xbmc* shims delegate to.
# Set by host.py before an addon runs. Not part of Kodi's public API.

HOST = None


def host():
    if HOST is None:
        raise RuntimeError("TsVitch Kodi addon host is not initialised")
    return HOST
