"""Clean-room minimal reimplementation of Kodi's `xbmc` module.

Only the surface a simple video/directory plugin uses is provided. No Kodi
source is copied; this mirrors the documented public API for interoperability.
"""
import time

import _kodihost

LOGDEBUG = 0
LOGINFO = 1
LOGWARNING = 2
LOGERROR = 3
LOGFATAL = 4
LOGNONE = 5


def log(msg, level=LOGINFO):
    _kodihost.host().log(str(msg), level)


def translatePath(path):
    return _kodihost.host().translate_path(path)


def getInfoLabel(label):
    return _kodihost.host().info_label(label)


def getLocalizedString(string_id):
    return _kodihost.host().localized_string(None, string_id)


def getCondVisibility(condition):
    return False


def executebuiltin(function, wait=False):
    _kodihost.host().log("executebuiltin: %s" % function, LOGINFO)


def sleep(ms):
    time.sleep((ms or 0) / 1000.0)


def getLanguage(fmt=None, region=False):
    return "Italian"


def getRegion(key):
    return ""


class Monitor(object):
    def abortRequested(self):
        return False

    def waitForAbort(self, timeout=0):
        time.sleep(timeout or 0)
        return False


class Keyboard(object):
    # Text entry. On device doModal() raises the borealis software keyboard via
    # the _tsvitch_ui bridge; headless (desktop CLI) it stays unconfirmed.
    def __init__(self, default="", heading="", hidden=False):
        self._text = default
        self._heading = heading
        self._confirmed = False

    def setDefault(self, text):
        self._text = text

    def setHeading(self, heading):
        self._heading = heading

    def setHiddenInput(self, hidden):
        pass

    def doModal(self, autoclose=0):
        try:
            import _tsvitch_ui
        except Exception:
            self._confirmed = False
            return
        try:
            text = _tsvitch_ui.input(str(self._heading or ""), str(self._text or ""))
        except Exception:
            self._confirmed = False
            return
        if text:
            self._text = text
            self._confirmed = True
        else:
            self._confirmed = False

    def isConfirmed(self):
        return self._confirmed

    def getText(self):
        return self._text


class Player(object):
    def play(self, item="", listitem=None, windowed=False, startpos=-1):
        _kodihost.host().play(item, listitem)

    def isPlaying(self):
        return False

    def stop(self):
        pass

    def getPlayingFile(self):
        return ""


def __getattr__(name):
    # Addons reference many uppercase constants (log levels, tolerance flags…).
    # Return a harmless 0 for ones we have not modelled; let missing callables
    # (mixed-case names) raise, so gaps surface instead of hiding.
    if name.isupper():
        return 0
    raise AttributeError(name)
