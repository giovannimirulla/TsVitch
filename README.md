<p align="center">
    <img src="resources/icon/icon.png" alt="logo" height="128" width="128"/>
</p>
<p align="center">
  TV finally on Switch
</p>

- - -
<div align="center">
<img src="https://img.shields.io/github/v/release/giovannimirulla/TsVitch"/>
<img src="https://img.shields.io/endpoint?url=https://giovannimirulla.github.io/TsVitch/downloads.json">
<img src="https://img.shields.io/github/stars/giovannimirulla/TsVitch?style=flat"/>
<img src="https://img.shields.io/github/forks/giovannimirulla/TsVitch"/>
</div>


<div align="center"><img src="https://img.shields.io/badge/-Nintendo%20Switch-e4000f?style=flat&logo=Nintendo%20Switch"/>
<img src="https://img.shields.io/badge/-macOS%2010.11+-black?style=flat&logo=Apple">
<img src="https://img.shields.io/badge/-Android%205.0+-3DDC84?style=flat&logo=Android&logoColor=white">
</div>
<br>
<p align="center">
<img src="docs/images/home-light.png" alt="Home page, light theme">
</p>
<p align="center">
<img src="docs/images/home-dark.png" alt="Home page, dark theme">
</p>


# ❤️ Keep TsVitch alive

TsVitch is free and open source. **Donations are what keep the project going.**
If you enjoy the app and want it to have a future, please support it: even a small amount helps.

<p align="center">
<a href="https://ko-fi.com/giovannimirulla"><img src="https://img.shields.io/badge/Donate%20on-Ko--fi-FF5E5B?style=for-the-badge&logo=ko-fi&logoColor=white" alt="Donate on Ko-fi"></a>
<a href="https://github.com/sponsors/giovannimirulla"><img src="https://img.shields.io/badge/Sponsor%20on-GitHub-EA4AAA?style=for-the-badge&logo=githubsponsors&logoColor=white" alt="Sponsor on GitHub"></a>
</p>

Supporters are listed in the app, in **Settings > About**. No money? A star, a translation or a bug report help too.

# Introduction

This app turns your Nintendo Switch into a powerful multimedia streaming device. With a user-friendly interface and extensive customization options, you can easily access and enjoy your favorite IPTV channels.

- **Flexible Playlists & Sources**: Supports both standard M3U/M3U8 playlists and full integration with the **Xtream Codes API**, enabling streaming of live TV, movies, and on-demand series.
- **Optimized Interface**: A clean, intuitive design tailored for Nintendo Switch's touchscreen and Joy-Con controls.
- **TV guide**: Shows what is on now and next, from the XMLTV guide of the playlist or from the Xtream provider.
- **Audio tracks and subtitles**: Choose them from the settings of the player.
- **Favorites, history, downloads**: Movies and episodes can be downloaded, paused, resumed and watched offline.
- **Parental control**: Adult categories are locked by a PIN.
- **Multilanguage Support**: The interface is translated in many languages.
- **Privacy control**: Anonymous usage analytics can be enabled or disabled from the app settings. At startup the official builds also send the language, the platform, the app version and a random identifier to the TsVitch server, which records when the app was last opened. They also send the playlist address or the IPTV account currently set up, so the developer can reproduce a problem you report; these can contain your username and password.

<br>

## IPTV Configuration Modes

TsVitch supports two IPTV configuration modes, which can be selected and configured under **Settings**:

### 1. M3U / M3U8 Mode
* **Overview**: Stream from a static or dynamic remote M3U playlist file.
* **How to set up**:
  1. Navigate to **Settings** > **IPTV** > **Source type** and select `M3U8 playlist`.
  2. Under **Playlist URL**, enter the link to your playlist (e.g., `http://example.com/playlist.m3u8`).
  3. Go back to the main screen to automatically parse and load your channels.

### 2. Xtream Codes API Mode
* **Overview**: Full integration with your Xtream Codes IPTV provider. This mode dynamically fetches and organizes live TV, VOD (Movies), and TV Series content in the main channel experience.
* **How to set up**:
  1. Navigate to **Settings** > **IPTV** > **Source type** and select `Xtream Codes`.
  2. Configure the connection settings:
     * **Server**: The base URL of your provider (e.g., `http://server.com:8080`).
     * **Username**
     * **Password**
  3. *(Optional but recommended)* Click **Test IPTV** to check if your credentials are valid.
  4. Go back to the main screen; all content categories and streams will load dynamically.

<br>

## Default Playlist

The app comes preloaded with a default playlist sourced from the [Free-TV/IPTV repository](https://github.com/Free-TV/IPTV). This repository provides a wide range of free and publicly available IPTV channels.

### Nintendo Switch

1. Download TsVitch.nro from: [TsVitch releases](https://github.com/giovannimirulla/TsVitch/releases)
2. Place it in the SD card under the `switch` directory.
3. On the home screen, hold the R button while opening any game to access hbmenu. From the list, select TsVitch and click to launch.
4. [Optional] Install a desktop shortcut within the app via: Settings/Utilities/User Guide.

# Clone & Build

```shell
# Pulling code
git clone --recursive https://github.com/giovannimirulla/TsVitch.git
cd TsVitch
```

### PC

TsVitch can be built for macOS, Linux and Windows.

<details>

#### Windows (MinGW)

```shell
# In the UCRT64 shell of MSYS2
pacman -S --needed git mingw-w64-ucrt-x86_64-{gcc,cmake,ninja,mpv,curl,libwebp,pkgconf}

cmake -B build -G Ninja -DPLATFORM_DESKTOP=ON
cmake --build build
```

#### Linux

```shell
# Debian / Ubuntu
sudo apt install ninja-build libmpv-dev libwebp-dev libcurl4-openssl-dev libssl-dev libdbus-1-dev \
  libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev libgl1-mesa-dev libwayland-dev \
  libxkbcommon-dev wayland-protocols extra-cmake-modules

cmake -B build -G Ninja -DPLATFORM_DESKTOP=ON
cmake --build build
cd build && ./TsVitch
```

#### macOS

```shell
# macOS: install dependencies
brew install mpv webp

cmake -B build -DCPR_USE_SYSTEM_CURL=ON \
  -DCPR_USE_BOOST_FILESYSTEM=ON \
  -DCURL_INCLUDE_DIR=/opt/homebrew/opt/curl/include \
  -DCURL_LIBRARY=/opt/homebrew/opt/curl/lib/libcurl.dylib \
  -DBOOST_ROOT=/opt/homebrew/opt/boost \
  -DBoost_NO_SYSTEM_PATHS=ON \
  -DPLATFORM_DESKTOP=ON
make -C build TsVitch -j$(sysctl -n hw.ncpu)
```

</details>

### Android

<details>

#### Prerequisites

- [Android Studio](https://developer.android.com/studio) (latest stable)
- NDK r22+ (install via Android Studio → SDK Manager → SDK Tools → NDK)
- CMake 3.16+ (install via Android Studio → SDK Manager → SDK Tools → CMake)
- Java 11+
- Precompiled `libmpv` `.so` files (see below)

#### 1. Get precompiled libmpv libraries

Download the precompiled `.so` files from [mpv-android releases](https://github.com/mpv-android/mpv-android/releases) and place them in:

```
android-project/app/libs/arm64-v8a/    ← libmpv.so, libavcodec.so, libavformat.so, libavutil.so, libswresample.so, libswscale.so, libavfilter.so
android-project/app/libs/armeabi-v7a/  ← same files for 32-bit ARM
```

See `android-project/app/libs/README.md` for detailed instructions.

#### 2. Build

```shell
export SERVER_URL="https://your-server.com"
export SERVER_TOKEN="your-token"
bash scripts/build_android.sh
```

The APK will be generated at `android-project/app/build/outputs/apk/release/app-release.apk`.

#### 3. Install on device

```shell
# Install via adb (device must be connected with USB debugging enabled)
adb install android-project/app/build/outputs/apk/release/app-release.apk

# Or install debug build directly
cd android-project && ./gradlew installDebug
```

#### 4. Sign for distribution

To sign the release APK, generate a keystore and update `android-project/app/build.gradle`:

```shell
keytool -genkey -alias tsvitch -keyalg RSA -keypass yourpassword \
  -keystore android-project/app/tsvitch.jks -storepass yourpassword -validity 100000
```

Then update the `signingConfigs.release` block in `android-project/app/build.gradle` with your keystore path and passwords.

</details>

### Cross-compile the Switch executable (TsVitch.nro)

Recommended to use docker build, local build configuration environment is slightly cumbersome, but can be used to switch the underlying ffmpeg or mpv and other dependent libraries for more flexible debugging.

<details>

`scripts/build_switch.sh` builds with deko3d (better hardware decoding) by default; add `--renderer opengl` for OpenGL. The manual steps below are for OpenGL.

#### Docker

```shell
docker run --rm -v $(pwd):/data devkitpro/devkita64:latest \
  bash -c "/data/scripts/build_switch.sh"
```

#### Compilation 

```shell
# 1. Install the devkitpro environment: https://github.com/devkitPro/pacman/releases

# 2. Installation of dependencies
sudo dkp-pacman -S switch-glfw switch-libwebp switch-cmake switch-curl devkitA64

# 3. Installing custom dependencies
base_url="https://github.com/xfangfang/wiliwili/releases/download/v0.1.0"
sudo dkp-pacman -U \
    $base_url/switch-ffmpeg-7.1-1-any.pkg.tar.zst \
    $base_url/switch-libmpv-0.36.0-3-any.pkg.tar.zst

# 4. Build
cmake -B cmake-build-switch -DPLATFORM_SWITCH=ON
make -C cmake-build-switch TsVitch.nro -j$(nproc)
```

</details>

### Tests

```shell
cmake -B build-tests tests && cmake --build build-tests && ctest --test-dir build-tests
```

# Disclaimer
This project is for educational purposes only. The author is not responsible for any damage caused by the use of this project. Please comply with the laws of your country.

This app does not host or provide any IPTV content. Users are responsible for ensuring their playlists contain only legal and authorized content.

# Acknowledgement

The development of TsVitch cannot do without the support of the following open source projects.

- Toolchain: devkitpro, switchbrew, vitasdk OpenOrbis and PacBrew
    - https://github.com/devkitPro
    - https://github.com/switchbrew/libnx
    - https://github.com/vitasdk
    - https://github.com/OpenOrbis
    - https://github.com/PacBrew
- UI Library: natinusala and XITRIX
    - https://github.com/natinusala/borealis
    - https://github.com/XITRIX/borealis
- Video Player: Cpasjuste, proconsule fish47 and averne
    - https://github.com/Cpasjuste/pplay
    - https://github.com/proconsule/nxmp
    - https://github.com/fish47/FFmpeg-vita
    - https://github.com/averne
- wiliwili
    - https://github.com/xfangfang/wiliwili
- Forks of TsVitch whose work is included here
    - https://github.com/ratk (Xtream Codes: hub, seasons, parental control)
    - https://github.com/proconsule (Windows and MinGW)
    - https://github.com/YusufGuntekin95 (idea of the audio and subtitle selection)
    - https://github.com/rtk19 (idea of the now/next guide)
- Misc
    - https://github.com/nlohmann/json
    - https://github.com/nayuki/QR-Code-generator
    - https://github.com/BYVoid/OpenCC
    - https://github.com/imageworks/pystring
    - https://github.com/sammycage/lunasvg
    - https://chromium.googlesource.com/webm/libwebp
    - https://github.com/fancycode/MemoryModule
    - https://github.com/dacap/clip

# Projects based on TsVitch

Open-source forks that build on TsVitch under the GPL-3.0:

- [IPTV Player](https://github.com/murat303/iptv-player) by muratgokce — a Nintendo Switch fork focused on Xtream Codes movies and series, with a Discover/TMDB tab, downloads and an EPG guide.
