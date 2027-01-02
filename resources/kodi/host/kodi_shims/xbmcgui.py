"""Clean-room minimal reimplementation of Kodi's `xbmcgui` module.

ListItem collects the data an addon attaches to an entry; the host reads it
back (see host.Host._listitem_to_dict). Dialogs drive the real borealis UI
through the `_tsvitch_ui` bridge when it is present (on device), and fall
back to safe non-interactive defaults otherwise (e.g. the desktop CLI).
"""
import _kodihost


def _ui():
    """Return the native UI bridge module, or None when running headless."""
    try:
        import _tsvitch_ui
        return _tsvitch_ui
    except Exception:
        return None


def _label_of(item):
    """Coerce a select() entry (str or ListItem) to its display label."""
    getter = getattr(item, "getLabel", None)
    if callable(getter):
        try:
            return getter() or ""
        except Exception:
            pass
    label = getattr(item, "label", None)
    if label is not None:
        return str(label)
    return str(item)


class ListItem(object):
    def __init__(self, label="", label2="", path="", offscreen=False):
        self.label = label
        self.label2 = label2
        self.path = path
        self.art = {}
        self.info = {}
        self.properties = {}
        self.stream_info = {}
        self.mimetype = None
        self.content_lookup = True
        self.is_folder = False

    def setLabel(self, label):
        self.label = label

    def getLabel(self):
        return self.label

    def setLabel2(self, label):
        self.label2 = label

    def setPath(self, path):
        self.path = path

    def getPath(self):
        return self.path

    def setArt(self, values):
        self.art.update(values or {})

    def setInfo(self, type, infoLabels):
        self.info.setdefault(type, {}).update(infoLabels or {})

    def setProperty(self, key, value):
        self.properties[str(key)] = value

    def getProperty(self, key):
        return self.properties.get(str(key), "")

    def setProperties(self, values):
        for k, v in (values or {}).items():
            self.properties[str(k)] = v

    def setMimeType(self, mimetype):
        self.mimetype = mimetype

    def setContentLookup(self, enable):
        self.content_lookup = enable

    def addStreamInfo(self, type, values):
        self.stream_info.setdefault(type, {}).update(values or {})

    def setIsFolder(self, is_folder):
        self.is_folder = is_folder

    def addContextMenuItems(self, items, replaceItems=False):
        pass

    def setSubtitles(self, subtitles):
        self.properties["_subtitles"] = list(subtitles or [])

    def getVideoInfoTag(self):
        return _VideoInfoTag(self)


class _VideoInfoTag(object):
    def __init__(self, listitem):
        self._v = listitem.info.setdefault("video", {})

    def setTitle(self, value):
        self._v["title"] = value

    def setPlot(self, value):
        self._v["plot"] = value

    def setMediaType(self, value):
        self._v["mediatype"] = value

    def setSeason(self, value):
        self._v["season"] = value

    def setEpisode(self, value):
        self._v["episode"] = value

    def setDuration(self, value):
        self._v["duration"] = value

    def setGenres(self, value):
        self._v["genre"] = value


class Dialog(object):
    def ok(self, heading, message=""):
        ui = _ui()
        if ui is not None:
            try:
                ui.ok(str(heading), str(message))
                return True
            except Exception:
                pass
        _kodihost.host().log("Dialog.ok: %s / %s" % (heading, message))
        return True

    def yesno(self, heading, message="", nolabel="", yeslabel="", *args, **kwargs):
        ui = _ui()
        if ui is not None:
            try:
                return bool(ui.yesno(str(heading), str(message), str(nolabel), str(yeslabel)))
            except Exception:
                pass
        return False

    def notification(self, heading, message, *args, **kwargs):
        ui = _ui()
        if ui is not None:
            try:
                ui.notification(str(heading), str(message))
                return
            except Exception:
                pass
        _kodihost.host().log("notification: %s: %s" % (heading, message))

    def select(self, heading, list, *args, **kwargs):
        ui = _ui()
        if ui is not None:
            try:
                options = [_label_of(x) for x in list]
                return int(ui.select(str(heading), options))
            except Exception:
                pass
        return -1

    def input(self, heading, defaultt="", *args, **kwargs):
        ui = _ui()
        if ui is not None:
            try:
                return ui.input(str(heading), str(defaultt))
            except Exception:
                pass
        return ""

    def textviewer(self, heading, text, *args, **kwargs):
        ui = _ui()
        if ui is not None:
            try:
                ui.ok(str(heading), str(text))
            except Exception:
                pass


class DialogProgress(object):
    def create(self, heading, message=""):
        pass

    def update(self, percent, message=""):
        pass

    def iscanceled(self):
        return False

    def close(self):
        pass


class DialogProgressBG(DialogProgress):
    pass


def __getattr__(name):
    if name.isupper():
        return 0
    raise AttributeError(name)
