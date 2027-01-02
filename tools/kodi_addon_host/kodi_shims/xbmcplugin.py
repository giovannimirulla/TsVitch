"""Clean-room minimal reimplementation of Kodi's `xbmcplugin` module.

These calls are how an addon reports its results. We forward them to the host,
which collects the directory items and the resolved playback URL.
"""
import _kodihost


def addDirectoryItem(handle, url, listitem, isFolder=False, totalItems=0):
    _kodihost.host().add_directory_item(handle, url, listitem, isFolder)
    return True


def addDirectoryItems(handle, items, totalItems=0):
    for entry in items:
        url = entry[0]
        listitem = entry[1]
        is_folder = entry[2] if len(entry) > 2 else False
        _kodihost.host().add_directory_item(handle, url, listitem, is_folder)
    return True


def endOfDirectory(handle, succeeded=True, updateListing=False, cacheToDisc=True):
    _kodihost.host().end_of_directory(handle, succeeded)


def setResolvedUrl(handle, succeeded, listitem):
    _kodihost.host().set_resolved_url(handle, succeeded, listitem)


def setContent(handle, content):
    _kodihost.host().set_content(handle, content)


def setPluginCategory(handle, category):
    _kodihost.host().set_category(handle, category)


def setPluginFanart(handle, image=None, color1=None, color2=None, color3=None):
    pass


def addSortMethod(handle, sortMethod, label2Mask=""):
    pass


def getSetting(handle, id):
    return ""


def setSetting(handle, id, value):
    pass


def __getattr__(name):
    # SORT_METHOD_* and other uppercase constants addons pass to addSortMethod.
    if name.isupper():
        return 0
    raise AttributeError(name)
