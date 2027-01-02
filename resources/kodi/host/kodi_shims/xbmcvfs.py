"""Clean-room minimal reimplementation of Kodi's `xbmcvfs` module.

Maps Kodi virtual paths (special://) to real paths via the host and offers the
handful of filesystem helpers addons use for their settings/cache.
"""
import os

import _kodihost


def translatePath(path):
    return _kodihost.host().translate_path(path)


def exists(path):
    return os.path.exists(_kodihost.host().translate_path(path))


def mkdir(path):
    return mkdirs(path)


def mkdirs(path):
    try:
        os.makedirs(_kodihost.host().translate_path(path), exist_ok=True)
        return True
    except OSError:
        return False


def rmdir(path, force=False):
    try:
        os.rmdir(_kodihost.host().translate_path(path))
        return True
    except OSError:
        return False


def delete(path):
    try:
        os.remove(_kodihost.host().translate_path(path))
        return True
    except OSError:
        return False


def listdir(path):
    base = _kodihost.host().translate_path(path)
    dirs, files = [], []
    try:
        for name in os.listdir(base):
            if os.path.isdir(os.path.join(base, name)):
                dirs.append(name)
            else:
                files.append(name)
    except OSError:
        pass
    return dirs, files


class File(object):
    def __init__(self, path, mode="r"):
        real = _kodihost.host().translate_path(path)
        self._binary = "b" in mode
        self._f = open(real, mode if self._binary else mode, **({} if self._binary else {"encoding": "utf-8"}))

    def read(self, numBytes=-1):
        return self._f.read(numBytes if numBytes and numBytes > 0 else -1)

    def readBytes(self, numBytes=-1):
        return self._f.read(numBytes if numBytes and numBytes > 0 else -1)

    def write(self, data):
        self._f.write(data)
        return True

    def size(self):
        pos = self._f.tell()
        self._f.seek(0, os.SEEK_END)
        n = self._f.tell()
        self._f.seek(pos)
        return n

    def seek(self, offset, whence=0):
        return self._f.seek(offset, whence)

    def close(self):
        self._f.close()

    def __enter__(self):
        return self

    def __exit__(self, *exc):
        self._f.close()
