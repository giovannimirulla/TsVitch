"""Stub of the `script.common.plugin.cache` (StorageServer) addon dependency.

Many Kodi addons import ``StorageServer`` to cache expensive calls. We provide
a minimal, clean-room, in-memory passthrough: ``cacheFunction`` simply calls the
function (no persistence), which is correct behaviour, just without caching.
The addon uses it as ``StorageServer.StorageServer(name, hours)``.

A later milestone can back this with a real on-disk cache in the addon's data
dir; for now it keeps dependent addons running.
"""


class StorageServer(object):
    def __init__(self, table="", timeout=0, *args, **kwargs):
        self.table = table
        self.timeout = timeout
        self._store = {}

    def cacheFunction(self, function, *args):
        # No cache layer: just call through and return the result the addon
        # would otherwise have cached (typically a list/dict).
        return function(*args)

    def cacheFunctionNoCache(self, function, *args):
        return function(*args)

    def get(self, name):
        return self._store.get(name, "")

    def set(self, name, data):
        self._store[name] = data

    def delete(self, name):
        self._store.pop(name, None)

    def lock(self, name):
        return True

    def unlock(self, name):
        return True
