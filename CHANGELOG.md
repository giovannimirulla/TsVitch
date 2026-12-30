# Changelog

All notable changes to this project will be documented in this file.

---

## [1.1.0]

> ❤️ **TsVitch lives on donations.** If you want the project to stay alive, please support it on
> [Ko-fi](https://ko-fi.com/giovannimirulla) or [GitHub Sponsors](https://github.com/sponsors/giovannimirulla).

Most of this release ports features from the [IPTV Player](https://github.com/murat303/iptv-player) fork (by muratgokce) and adapts them to TsVitch's interface.

### ✨ New

- **Discover**: a new tab that suggests movies and series — a highlighted title, collections and genres — built from TMDB metadata for the content already in your playlist.
- **"More like this"** on a movie's page, with related titles from the same collection and genre.
- **Trailers**: play a title's YouTube trailer straight from its page.
- **"Start over"** on a movie you had already begun, to watch it from the beginning.
- **Download button** on the movie page.
- **TMDB rating** shown on the page when the provider gives none.
- **"Read more"** on the synopsis: the full plot, director and cast open in a dialog when the text is cut short.
- **Watched marks on episodes**: a series episode shows a tick once watched, and Y marks it watched or unwatched.
- **History**: remove a single entry with Y, or clear the whole history.
- **Favorites**: filter the tab by type — live, movies or series — with chips (LB/RB to switch).

### 💅 Interface

- Discover's highlighted title now uses the TsVitch brand orange.
- "Start over" and "Trailer" have their own icons instead of reusing the play icon.

### 🌐 Translations

- The new texts are written in English and Italian; the other languages fall back to English for now. Corrections from native speakers are welcome.

### 🧹 Cleanup

- Removed dead DLNA/casting leftovers inherited from the old upstream base.

## [1.0.2]

### 🐛 Fixes

- **Switch: fixed the crash when opening a channel or a video.** The hardware H.264 decoder could follow a null reference on streams that use long-term references, crashing the app as playback started (it hit live channels like Rai 1 too). The patched FFmpeg is now compiled into the official Switch build.
- **Switch: fixed a graphics crash** by waiting for the GPU before freeing memory in the deko3d renderer.
- The interface no longer takes focus from hidden lists.

### ✨ New (thanks to ratk)

- **Live preview and TV guide beside the channel list**, with "All" and "Favorites" categories and resume of the last watched channel.
- **A page about movies and series** before playing them.
- **Reworked player controls.**

## [1.0.1]

- **28 languages**: the interface is now really translated, before only Italian and Brazilian Portuguese were. New: Afrikaans, Catalan, Chinese (simplified and traditional), Czech, Danish, Dutch, European Portuguese, Finnish, French, German, Greek, Hungarian, Japanese, Korean, Norwegian, Polish, Romanian, Russian, Serbian, Spanish, Swedish, Turkish, Ukrainian and Vietnamese. They are machine translations: corrections from native speakers are welcome.
- All the languages can be chosen in the settings, and the automatic choice follows the language of the console, the phone or the computer.
- Central European, Turkish, Greek, Cyrillic and Vietnamese letters are now displayed on every platform.

## [1.0.0]

> ❤️ **TsVitch lives on donations.** If you want the project to stay alive, please support it on
> [Ko-fi](https://ko-fi.com/giovannimirulla) or [GitHub Sponsors](https://github.com/sponsors/giovannimirulla).

### ✨ New

- **New look**: orange, cream and ink palette, new home page, rounder cards and buttons, new icon on every platform.
- **Xtream Codes redesigned**: choose between live TV, movies and series, browse seasons and episodes, search and refresh (thanks to ratk).
- **TV guide**: what is on now and next while watching a channel, from Xtream or from the XMLTV guide of the playlist, also compressed (idea from rtk19).
- **Audio track and subtitle selection** in the player settings (idea from YusufGuntekin95).
- **Parental control** with a PIN, now for M3U playlists too.
- **Downloads rewritten**: pause, resume after closing the app, retry when the connection drops or the provider is busy, check of the free space.
- Movies and episodes resume from where they were left.
- "Support" button, with the codes to donate from the phone.
- Windows builds with MinGW (thanks to proconsule) and automatic system language on desktop too.

### 🐛 Fixes

- The app no longer freezes when a channel or a movie does not start, nor crashes when closed after watching a video.
- Playlists: channels whose name has a comma, missing channels, invalid characters, Windows line endings and other formats are read correctly.
- The controls of the player can be opened with the Y button again. In the player, download is now on LT.
- A damaged favorites, history or settings file no longer prevents the app from starting, and files are not lost if the app is closed while saving.
- The update notice is no longer shown when the installed version is already the latest.
- Changing source, account or tab while a list is loading no longer mixes channels or crashes.
- The app works when its server cannot be reached.
- In the settings the focus no longer ends on hidden entries, and the player shows which audio track is active.
- Playlists could fail to load on some systems because of a malformed request.
- The Android app has the icon of TsVitch.
- When a secure connection is refused because the clock of the console is wrong, the app says so.
- Channel logos on Switch, icons and colours in the dark theme, texts not translated.

### 🔒 Privacy

- Addresses, user names and passwords of the playlists are no longer written to the log nor sent to analytics or to the server of the app.

### 🔧 Build

- Automatic tests, and builds for Linux and Switch at every change.
- The Switch build no longer requires the private keys of the project.

---

## [0.3.2] - Hot Fix

### 🔧 Build & Compatibility

- **Recompiled with the latest libnx** to ensure compatibility with the current devkitPro toolchain and Switch SDK.
- No functional changes; this hotfix focuses on build stability and forward compatibility.

---

## [0.3.1] - Bug Fixes

### 🐛 Bug Fixes

#### macOS Compatibility
- **Fixed macOS build compatibility** with proper i18n string handling in live stream error dialog
- **Fixed unsafe type casting** in platform detection - replaced unchecked cast with safe null checks in settings, contributors, and sponsors views
- **Fixed missing header include** - added `<thread>` header in ChannelManager.cpp for proper compilation
- **Fixed DownloadManager constructor initialization order** on macOS for member variable initialization compliance

#### Crash Fixes
- **Fixed segmentation fault in HomeLive destructor** - initialized `exitEventSubscription` member variable to prevent undefined behavior on app exit
- **Fixed memory safety issue** in event subscription cleanup

#### Initialization & Type Safety
- **Fixed platform pointer null checks** to prevent crashes when platform is unavailable
- **Fixed string localization** in live download error dialogs to use proper brls::getStr() instead of macro expansion

### 📊 Affected Components
- ChannelManager
- DownloadManager  
- SettingsActivity
- ContributorsView
- SponsorsView
- StreamHelper utilities
- HomeLive fragment

### 🔧 Technical Details
- Improved type safety by removing unsafe casts
- Enhanced macOS compatibility layer
- Fixed member initialization order in structs
- Proper initialization of event subscription members to prevent crashes on destruction

---

## [0.3.0] - Happy Holidays

### 🎉 Major Features

#### 📥 Full Download System
- **Download Manager** with multi-threaded + chunked downloads (optimized for Nintendo Switch)
- **Downloads Tab** to monitor active and completed downloads
- **Advanced Controls**: pause, resume, cancel
- **Auto Cover Fetch** for each downloaded video
- **Live Progress** with speed and ETA
- **Persistent State**: resume incomplete downloads after restart
- **Parallel Downloads** to maximize throughput

#### 📺 Xtream Codes IPTV
- **Full Xtream API** integration for IPTV providers
- **IPTV Mode Switcher** between M3U8 and Xtream
- **Category-Based** channel organization
- **Secure Auth** for Xtream servers
- **⚡ 4.5x Faster Loading** via optimized caching

#### ⏯️ Playback Position Restore
- **Smart Auto-Resume**: videos continue where you left off
- **Mode-Aware**: differentiates live streams vs VOD
- **Persistent Cache** with 30-day expiry
- **Smart Tracking**: ignores positions too close to start or end

#### 🚫 Live Download Prevention
- **Auto Detection** of live content by URL/title heuristics
- **Live Download Block** with clear, localized errors
- **Centralized Helper** for consistent behavior app-wide

#### 👥 Contributors & Sponsors
- **Contributors View** with avatars and stats from GitHub
- **Sponsors View** to highlight supporters
- **QR Codes** for quick access to repo and sponsor page
- **GitHub API** (REST + GraphQL) with 24h cache

#### 📺 Ad Handling Improvements
- **Automatic Fallback**: if an ad fails, skip to content
- **No Interruptions** even when ad servers are down

### 🎨 UI/UX Improvements

- **Video Progress Slider** more responsive with better gestures
- **Improved OSD** for clearer on-screen controls
- **Settings Reorg** with a refreshed About section
- **Fullscreen** control handling polished

### 🔧 Technical Improvements

#### Performance
- **350% faster** channel loading
- **Memory Optimized** RecyclingGrid
- **Better Threading** for background tasks
- **Crash Fixes** on app shutdown

#### Networking & API
- **HTTP Chunked Transfer** for large downloads
- **Smarter Timeouts** for slow networks
- **Batch Requests** to cut latency
- **Robust Error Handling** on network calls

#### Channel System
- **Full Refactor** with multi-source support
- **Event System** for IPTV change notifications
- **Download Detection** of already-downloaded items
- **Optimized Cache** for metadata and playlists

### 🌍 Localization

New strings in **Italian**, **English**, and **Brazilian Portuguese**:
- `live_download_error` / `live_download_error_desc`
- `contributors_header` / `sponsors_header`
- `contrib_text` / `sponsor_qr`

### 🐛 Bug Fixes

**Stability**
- Fixed crashes on activity shutdown
- Fixed cache memory leak
- Fixed download race conditions
- Fixed thread sync issues

**Functionality**
- Fixed IPTV channel cache
- Fixed Switch download banner
- Fixed duplicate download IDs
- Fixed live vs on-demand detection
- Fixed runtime IPTV mode switching

**UI/UX**
- Fixed RecyclingGrid layout
- Fixed controller focus navigation
- Fixed transition glitches
- Fixed progress bars across themes

### 📦 Dependencies & Build

- **Borealis UI** updated (submodule)
- **OpenCC** updated (submodule)
- **Crowdin** configured for translations
- **GitHub Actions** for automatic download badges
- **3 New SVG Assets** for download UI

### 📊 Release Stats

- **76 files changed** (+8,621 / -322 lines)
- **19 new files** added
- **5 new classes**: DownloadManager, DownloadProgressManager, XtreamAPI, PlaybackPositionManager, Contributors/SponsorsView
- **4 refactored classes**: ChannelManager, VideoView, LivePlayerActivity, HomeFragments

### 💡 Installation Notes

**Requirements**:
- Nintendo Switch with Atmosphère/CFW
- Enough storage for downloads (2GB+ recommended)
- Internet connection for streaming and downloads

**Compatibility**:
- ✅ Nintendo Switch
- ✅ M3U8 playlists
- ✅ Xtream Codes servers
- ⚠️ Xtream credentials required for compatible providers

**Install**:
1. Download `TsVitch.nro` from the release
2. Copy to `/switch/` on the SD card
3. Launch from Homebrew Launcher
4. Configure playlist/Xtream in settings


### Disclaimers
- **Legal Compliance**: The app does not host or provide IPTV content. Users must ensure their playlists comply with local laws.
- **Educational Purpose**: Provided "as-is" without warranties. The author disclaims responsibility for misuse or damages.

---

This release lays the foundation for turning your Nintendo Switch into a multimedia powerhouse! 🚀