"""Clean-room minimal reimplementation of Kodi's `xbmcaddon` module."""
import _kodihost


class Addon(object):
    def __init__(self, id=None):
        self._id = id or _kodihost.host().default_addon_id
        self._info = _kodihost.host().addon_info(self._id)

    def getAddonInfo(self, key):
        return self._info.get(key, "")

    def getSetting(self, id):
        return _kodihost.host().get_setting(self._id, id)

    def getSettingBool(self, id):
        return str(_kodihost.host().get_setting(self._id, id)).lower() in ("true", "1")

    def getSettingInt(self, id):
        try:
            return int(_kodihost.host().get_setting(self._id, id) or 0)
        except (TypeError, ValueError):
            return 0

    def getSettingString(self, id):
        return _kodihost.host().get_setting(self._id, id)

    def setSetting(self, id, value):
        _kodihost.host().set_setting(self._id, id, value)

    def setSettingBool(self, id, value):
        _kodihost.host().set_setting(self._id, id, "true" if value else "false")

    def getLocalizedString(self, id):
        return _kodihost.host().localized_string(self._id, id)

    def openSettings(self):
        pass
