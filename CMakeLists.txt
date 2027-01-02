cmake_minimum_required(VERSION 3.13)

set(BOREALIS_DIR ${CMAKE_CURRENT_SOURCE_DIR}/library/borealis)
set(BOREALIS_LIBRARY ${BOREALIS_DIR}/library)

# Include Platform common options
# TsVitch supports: PLATFORM_DESKTOP, PLATFORM_SWITCH, PLATFORM_ANDROID, PLATFORM_IOS
# example: cmake -B build -DPLATFORM_DESKTOP=ON
include(${BOREALIS_LIBRARY}/cmake/commonOption.cmake)

# NintendoSwitch
cmake_dependent_option(BUILTIN_NSP "Built in NSP forwarder" OFF "PLATFORM_SWITCH" OFF)

# macOS
# These four options are only for macOS app bundling usage.
# Do not use it until you know what you are doing.
cmake_dependent_option(MAC_IntelChip "Build for x86_64 (10.15)" OFF "APPLE;NOT PLATFORM_IOS" OFF)
cmake_dependent_option(MAC_AppleSilicon "Build for arm64 (11.0)" OFF "APPLE;NOT PLATFORM_IOS" OFF)
cmake_dependent_option(MAC_Universal "Support x86_64;arm64 at the same time" OFF "APPLE;NOT PLATFORM_IOS" OFF)
cmake_dependent_option(MAC_DOWNLOAD_DYLIB "Using precompiled dylib instead of system provided" OFF "APPLE;NOT PLATFORM_IOS" OFF)

# Linux
# Using CMAKE_INSTALL_PREFIX to specify the location where the application is installed.
cmake_dependent_option(INSTALL "Install to system path" OFF "UNIX;NOT APPLE" OFF)

# For Developer
option(DEBUG_SANITIZER "Turn on sanitizers (only available in debug build)" OFF)

# Google Analytics
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/GoogleAnalytics.cmake)

# Server URL
# NOTE: use set(... CACHE STRING ...) instead of option(), which only supports
# boolean ON/OFF values. Using option() for a string coerces the cache entry to
# BOOL and silently normalizes any non-"ON" default to the literal string "OFF",
# which then gets embedded as -DSERVER_URL="OFF" and breaks DNS resolution at
# runtime ("Could not resolve host: OFF").
set(SERVER_URL "" CACHE STRING "URL del server")
if (SERVER_URL)
    list(APPEND APP_PLATFORM_OPTION -DSERVER_URL="${SERVER_URL}")
else()
    message(WARNING "SERVER_URL not defined - backend features (user registration/check, ads, remote update API) will be disabled")
endif()

# Server Token
set(SERVER_TOKEN "" CACHE STRING "Token del server")
if (SERVER_TOKEN)
    list(APPEND APP_PLATFORM_OPTION -DSERVER_TOKEN="${SERVER_TOKEN}")
else()
    message(WARNING "SERVER_TOKEN not defined - backend features will be disabled")
endif()

# Default M3U8 URL
set(M3U8_URL "" CACHE STRING "Default M3U8 URL")
if (M3U8_URL)
    list(APPEND APP_PLATFORM_OPTION -DM3U8_URL="${M3U8_URL}")
endif ()

# Dependencies
option(USE_SHARED_LIB "Whether to use shared libs provided by system" OFF)
option(USE_SYSTEM_CURL "" ${USE_SHARED_LIB})
option(USE_SYSTEM_QRCODEGEN "" ${USE_SHARED_LIB})
option(USE_SYSTEM_PYSTRING "" ${USE_SHARED_LIB})
option(USE_SYSTEM_OPENCC "" ${USE_SHARED_LIB})
option(USE_SYSTEM_FMT "" ${USE_SHARED_LIB})
option(USE_SYSTEM_TINYXML2 "" ${USE_SHARED_LIB})
option(USE_SYSTEM_SDL2 "" ${USE_SHARED_LIB})
option(USE_SYSTEM_GLFW "Not recommended because we used a modified GLFW" OFF)

option(DISABLE_OPENCC "Disable Chinese Simplified and Chinese Traditional Conversion" OFF)
option(DISABLE_WEBP "Disable webp" OFF)

# mpv related
# If your system does not support OpenGL(ES), you can use software rendering, but it will affect performance.
option(MPV_SW_RENDER "Using CPU to draw videos" OFF)
if (MPV_SW_RENDER)
    list(APPEND APP_PLATFORM_OPTION -DMPV_SW_RENDER)
endif ()

# On systems that do not support framebuffer, let MPV to draw to full screen and
# then cover unnecessary areas with UI.
option(MPV_NO_FB "Using system provided framebuffer" OFF)
if (MPV_NO_FB)
    list(APPEND APP_PLATFORM_OPTION -DMPV_NO_FB)
endif()

# Bundle mpv.dll into TsVitch.exe (Windows only)
cmake_dependent_option(MPV_BUNDLE_DLL "Bundle mpv.dll" OFF "USE_LIBROMFS;WIN32" OFF)
if (MPV_BUNDLE_DLL)
    list(APPEND APP_PLATFORM_OPTION -DMPV_BUNDLE_DLL)
    list(APPEND APP_PLATFORM_LIB MemoryModule)
endif ()

include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/extra.cmake)

# toolchain
include(${BOREALIS_LIBRARY}/cmake/toolchain.cmake)

# Git Info
git_info(GIT_TAG_VERSION GIT_TAG_SHORT)
list(APPEND APP_PLATFORM_OPTION -DBUILD_TAG_VERSION=${GIT_TAG_VERSION} -DBUILD_TAG_SHORT=${GIT_TAG_SHORT})

# nanovg
add_definitions(-DFONS_HASH_LUT_SIZE=4096)

# Project Info
project(TsVitch)
set(VERSION_MAJOR "1")
set(VERSION_MINOR "0")
set(VERSION_REVISION "2")
if (NOT VERSION_BUILD)
    set(VERSION_BUILD "0")
endif ()
set(PROJECT_AUTHOR "giovannimirulla")
set(PACKAGE_NAME com.giovannimirulla.tsvitch)
set(VITA_TITLEID "TSVITCH0")
set(PSN_TITLE_ID "TVSI00000")
set(VITA_VERSION "01.00")
set(PROJECT_ICON ${CMAKE_CURRENT_SOURCE_DIR}/resources/icon/icon.jpg)
set(PROJECT_RESOURCES ${CMAKE_CURRENT_SOURCE_DIR}/resources)
set(APP_VERSION "${VERSION_MAJOR}.${VERSION_MINOR}.${VERSION_REVISION}")
set(CMAKE_MODULE_PATH ${CMAKE_MODULE_PATH} "${CMAKE_CURRENT_SOURCE_DIR}/cmake/")

find_package(Threads REQUIRED)
list(APPEND APP_PLATFORM_LIB ${CMAKE_THREAD_LIBS_INIT})

add_subdirectory(library/nlohmann_json)
list(APPEND APP_PLATFORM_LIB nlohmann_json)

# Find libmpv and libwebp
if (MAC_DOWNLOAD_DYLIB)
    include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/macos.cmake)
    list(APPEND CMAKE_MODULE_PATH
            ${CMAKE_BINARY_DIR}/deps/lib/cmake)
elseif (PLATFORM_DESKTOP)
    find_package(MPV REQUIRED)
    message(STATUS "Found libmpv: ${MPV_VERSION} ${MPV_INCLUDE_DIR} ${MPV_LIBRARY}")
    list(APPEND APP_PLATFORM_INCLUDE ${MPV_INCLUDE_DIR})
    if (NOT MPV_BUNDLE_DLL)
        list(APPEND APP_PLATFORM_LIB ${MPV_LIBRARY})
    endif ()

    find_package(WebP)
    if (WebP_FOUND AND NOT DISABLE_WEBP)
        message(STATUS "Found webp: ${WebP_INCLUDE_DIRS} ${WebP_LIBRARY}")
        list(APPEND APP_PLATFORM_OPTION -DUSE_WEBP)
        list(APPEND APP_PLATFORM_INCLUDE ${WebP_INCLUDE_DIRS})
        list(APPEND APP_PLATFORM_LIB ${WebP_LIBRARY})
    endif ()

    if (APPLE)
        list(APPEND APP_PLATFORM_LIB "-framework CoreWLAN" "-framework SystemConfiguration")
    endif ()

    if (MINGW)
        set(CMAKE_EXE_LINKER_FLAGS "-static-libgcc -static-libstdc++ -static" CACHE STRING "" FORCE)
    endif ()
elseif (PLATFORM_ANDROID)
    # Android: use precompiled libmpv .so files
    # Download from: https://github.com/mpv-android/mpv-android/releases
    # Place in: android-project/app/libs/${ANDROID_ABI}/
    #
    # ANDROID_PROJECT_LIBS_DIR and ANDROID_PROJECT_MPV_INCLUDE_DIR are set by the JNI CMakeLists.txt
    # (android-project/app/jni/CMakeLists.txt) before calling add_subdirectory(tsvitch).
    # This avoids path resolution issues with CMAKE_SOURCE_DIR when using symlinks.
    if (DEFINED ANDROID_PROJECT_LIBS_DIR)
        set(MPV_ANDROID_LIBS_DIR "${ANDROID_PROJECT_LIBS_DIR}/${ANDROID_ABI}")
        set(MPV_ANDROID_INCLUDE_DIR "${ANDROID_PROJECT_MPV_INCLUDE_DIR}")
    else ()
        # Fallback for direct cmake invocation from TsVitch root
        set(MPV_ANDROID_LIBS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/android-project/app/libs/${ANDROID_ABI}")
        set(MPV_ANDROID_INCLUDE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/android-project/app/jni/mpv/include")
    endif ()

    message(STATUS "Android: using precompiled libmpv from ${MPV_ANDROID_LIBS_DIR}")
    list(APPEND APP_PLATFORM_INCLUDE ${MPV_ANDROID_INCLUDE_DIR})

    # Link precompiled mpv and ffmpeg shared libraries
    foreach(mpv_lib mpv avcodec avformat avutil swresample swscale avfilter)
        list(APPEND APP_PLATFORM_LIB "${MPV_ANDROID_LIBS_DIR}/lib${mpv_lib}.so")
    endforeach()

    # Android: use OpenGL ES rendering with system framebuffer (MPV_NO_FB)
    # MPV_SW_RENDER causes heap corruption on Android due to mpv's internal buffer management
    # MPV_NO_FB tells mpv to render directly to the system framebuffer via OpenGL ES
    list(APPEND APP_PLATFORM_OPTION -DMPV_NO_FB)

    # Android system libraries
    list(APPEND APP_PLATFORM_LIB android log)

    # OpenSSL for HTTPS support (compiled via scripts/build_openssl_android.sh)
    # cpr is built without SSL, but we link OpenSSL directly to TsVitch
    # and patch curl to use it via CURLOPT_CAINFO at runtime
    if (DEFINED ANDROID_PROJECT_LIBS_DIR)
        set(_ANDROID_OPENSSL_INCLUDE "${ANDROID_PROJECT_LIBS_DIR}/../jni/openssl/include")
        list(APPEND APP_PLATFORM_INCLUDE ${_ANDROID_OPENSSL_INCLUDE})
        list(APPEND APP_PLATFORM_LIB
            "${ANDROID_PROJECT_LIBS_DIR}/${ANDROID_ABI}/libssl.so"
            "${ANDROID_PROJECT_LIBS_DIR}/${ANDROID_ABI}/libcrypto.so"
        )
    endif()

elseif (APP_PLATFORM_CUSTOM_LIBS)
    message(STATUS "Using custom libraries for mpv and webp")
    # If you want to manually specify dependencies:
    # cmake -B build -DPLATFORM_PSV \
    #   -DAPP_PLATFORM_CUSTOM_LIBS=ON \
    #   -DAPP_PLATFORM_INCLUDE="/opt/vita/include" \
    #   -DAPP_PLATFORM_LINK_OPTION="-L/opt/vita/lib -lmpv -lwebp"
else ()
    # Used for Cross Compile such as NintendoSwitch
    # If dependent files cannot be found, environment variables can be set before executing the cmake command:
    # PKG_CONFIG_LIBDIR=/some/path/arm64/lib/pkgconfig
    find_package(PkgConfig REQUIRED)

    pkg_search_module(MPV REQUIRED mpv)
    message(STATUS "Found libmpv: ${MPV_VERSION} ${MPV_INCLUDE_DIRS} ${MPV_STATIC_LIBRARIES}")
    list(APPEND APP_PLATFORM_INCLUDE ${MPV_INCLUDE_DIRS})
    
    # For deko3d: manually control linking to avoid EGL/glapi from Libs.private
    if (USE_DEKO3D)
        # Link only libmpv, not the GL/EGL stack from Libs.private
        # Note: pkg-config's Libs.private includes EGL/glapi which conflict with deko3d
        if (MPV_LIBRARIES)
            list(APPEND APP_PLATFORM_LIB ${MPV_LIBRARIES})
        else ()
            # Fallback: use static mpv only (not the private libs with EGL)
            list(APPEND APP_PLATFORM_LIB "-lmpv")
        endif ()
        if (PLATFORM_SWITCH)
            # Only some builds of ffmpeg come with libpostproc
            pkg_search_module(POSTPROC QUIET libpostproc)
            if (POSTPROC_FOUND)
                list(APPEND APP_PLATFORM_LIB postproc)
            endif ()
            list(APPEND APP_PLATFORM_LIB EGL glapi GLESv2 drm_nouveau)
        endif ()
    else ()
        # OpenGL: Use full linking including EGL/glapi from static libs
        list(APPEND APP_PLATFORM_LIB ${MPV_STATIC_LIBRARIES})
    endif ()
    link_directories(${MPV_LIBRARY_DIRS})
    
    # Additional dependencies for mpv 0.41.0 (libplacebo, lua, libuam)
    pkg_search_module(LIBPLACEBO QUIET libplacebo)
    if (LIBPLACEBO_FOUND)
        message(STATUS "Found libplacebo: ${LIBPLACEBO_INCLUDE_DIRS} ${LIBPLACEBO_LIBRARIES}")
        list(APPEND APP_PLATFORM_INCLUDE ${LIBPLACEBO_INCLUDE_DIRS})
        list(APPEND APP_PLATFORM_LIB ${LIBPLACEBO_LIBRARIES})
        link_directories(${LIBPLACEBO_LIBRARY_DIRS})
    endif ()
    
    pkg_search_module(LUA QUIET lua51)
    if (NOT LUA_FOUND)
        pkg_search_module(LUA QUIET lua)
    endif ()
    if (LUA_FOUND)
        message(STATUS "Found Lua: ${LUA_INCLUDE_DIRS} ${LUA_LIBRARIES}")
        list(APPEND APP_PLATFORM_INCLUDE ${LUA_INCLUDE_DIRS})
        list(APPEND APP_PLATFORM_LIB ${LUA_LIBRARIES})
        link_directories(${LUA_LIBRARY_DIRS})
    endif ()
    
    # libuam for deko3d shader compilation (required if mpv was built with deko3d)
    # Try both pkg-config names: 'uam' (preferred) and 'libuam' (fallback)
    pkg_search_module(UAM QUIET uam)
    if (NOT UAM_FOUND)
        pkg_search_module(UAM QUIET libuam)
    endif ()
    if (UAM_FOUND)
        message(STATUS "Found libuam: ${UAM_INCLUDE_DIRS} ${UAM_LIBRARIES}")
        list(APPEND APP_PLATFORM_INCLUDE ${UAM_INCLUDE_DIRS})
        list(APPEND APP_PLATFORM_LIB ${UAM_LIBRARIES})
        link_directories(${UAM_LIBRARY_DIRS})
    else ()
        message(STATUS "libuam not found (optional, only needed for mpv 0.41.0 with deko3d)")
    endif ()
    
    if (PLATFORM_IOS)
        list(APPEND APP_PLATFORM_LIB "-framework CoreMedia -framework CoreText -framework VideoToolbox")
    endif ()

    pkg_search_module(LIBWEBP QUIET libwebp)
    if (LIBWEBP_FOUND AND NOT DISABLE_WEBP)
        message(STATUS "Found libwebp: ${LIBWEBP_INCLUDE_DIRS} ${LIBWEBP_LIBRARIES}")
        list(APPEND APP_PLATFORM_INCLUDE ${LIBWEBP_INCLUDE_DIRS})
        list(APPEND APP_PLATFORM_LIB ${LIBWEBP_LIBRARIES})
        list(APPEND APP_PLATFORM_OPTION -DUSE_WEBP)
        link_directories(${LIBWEBP_LIBRARY_DIRS})
    endif ()
endif ()

list(APPEND APP_PLATFORM_OPTION
   -DBUILD_PACKAGE_NAME=${PACKAGE_NAME}
   -DBUILD_VERSION_MAJOR=${VERSION_MAJOR}
   -DBUILD_VERSION_MINOR=${VERSION_MINOR}
   -DBUILD_VERSION_REVISION=${VERSION_REVISION}
)

if (BUILTIN_NSP)
    list(APPEND APP_PLATFORM_LIB nsp)
    list(APPEND APP_PLATFORM_OPTION -DBUILTIN_NSP)
    add_subdirectory(scripts/switch-forwarder)
endif ()

if (USE_LIBROMFS)
    add_libromfs(${PROJECT_NAME} ${PROJECT_RESOURCES})
endif ()

# set resources dir
if (CUSTOM_RESOURCES_DIR)
    set(BRLS_RESOURCES_DIR ${CUSTOM_RESOURCES_DIR})
elseif (INSTALL)
    set(BRLS_RESOURCES_DIR ${CMAKE_INSTALL_PREFIX}/share/tsvitch)
else ()
    set(BRLS_RESOURCES_DIR ".")
endif ()

# source cpp
file(GLOB_RECURSE MAIN_SRC tsvitch/source/*.cpp)
if (WIN32)
    configure_file("${CMAKE_SOURCE_DIR}/tsvitch/app_win32.rc.in" "${CMAKE_BINARY_DIR}/app_win32.rc")
    list(APPEND MAIN_SRC ${CMAKE_BINARY_DIR}/app_win32.rc)
elseif (PLATFORM_SWITCH)
    # System service initialization functions required for libnx
    list(APPEND MAIN_SRC ${BOREALIS_LIBRARY}/lib/platforms/switch/switch_wrapper.c)
elseif (PLATFORM_PS4)
    # Show backtrace when app crash
    list(APPEND MAIN_SRC ${BOREALIS_LIBRARY}/lib/platforms/ps4/crashlog.c)
endif ()

# build borealis qrcode and other third party libraries
add_subdirectory(library)

# Main Target
program_target(${PROJECT_NAME} "${MAIN_SRC}")
set_target_properties(${PROJECT_NAME} PROPERTIES
        CXX_STANDARD 17
        UNITY_BUILD ${BRLS_UNITY_BUILD}
)
set_source_files_properties(
        tsvitch/source/utils/config_helper.cpp
        tsvitch/source/utils/xtream_helper.cpp
        tsvitch/source/activity/settings_activity.cpp
        tsvitch/source/activity/dlna_activity.cpp
        PROPERTIES SKIP_UNITY_BUILD_INCLUSION ON)

# building release file
if (PLATFORM_DESKTOP)
    # Copy resources to build dir
    if (NOT USE_LIBROMFS)
        add_custom_target(${PROJECT_NAME}.data
            COMMAND "${CMAKE_COMMAND}" -E copy_directory ${PROJECT_RESOURCES} ${CMAKE_BINARY_DIR}/resources
            COMMAND "echo" "copy resources"
        )
        add_dependencies(${PROJECT_NAME} ${PROJECT_NAME}.data)
    endif ()

    if (MINGW)
        # Copy the DLLs needed at runtime next to the executable
        add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
                COMMAND ${CMAKE_COMMAND}
                "-DTARGET_FILE=$<TARGET_FILE:${PROJECT_NAME}>"
                "-DOUTPUT_DIR=$<TARGET_FILE_DIR:${PROJECT_NAME}>"
                "-DSEARCH_DIR=${CMAKE_PREFIX_PATH}"
                -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/mingw_copy_dlls.cmake")
    elseif (APPLE)
        if (MAC_DOWNLOAD_DYLIB)
            set(bundle_args1 "-nb")
            set(bundle_args2 "${CMAKE_BINARY_DIR}/deps/lib")
        else ()
            # Use system provided dylib
            set(bundle_args1 "-b")
            set(bundle_args2 "system")
        endif ()
        add_custom_target(
            ${PROJECT_NAME}.app
            COMMAND "bash" "${CMAKE_SOURCE_DIR}/scripts/build_mac.sh" "${bundle_args1}" "${bundle_args2}" "${APP_VERSION}"
        )
        add_dependencies(${PROJECT_NAME}.app ${PROJECT_NAME})
    elseif (UNIX AND INSTALL)
        set(icon_dirs 16x16 24x24 32x32 48x48 64x64 128x128 256x256)
        linux_install(
                "${PROJECT_RESOURCES}" "${BRLS_RESOURCES_DIR}"
                "${CMAKE_CURRENT_SOURCE_DIR}/resources/svg/${PACKAGE_NAME}.svg"
                "${CMAKE_CURRENT_SOURCE_DIR}/scripts/linux/icons" "${icon_dirs}"
                "${CMAKE_CURRENT_SOURCE_DIR}/scripts/linux/${PACKAGE_NAME}.appdata.xml"
                "${CMAKE_CURRENT_SOURCE_DIR}/scripts/linux/${PACKAGE_NAME}.desktop")
    endif ()
elseif (PLATFORM_IOS)
    ios_bundle(
            "${CMAKE_CURRENT_SOURCE_DIR}/library/borealis/demo/ios/tvos/Splash.storyboard"
            "${CMAKE_CURRENT_SOURCE_DIR}/library/borealis/demo/ios/iphoneos/Splash.storyboard"
            "${CMAKE_CURRENT_SOURCE_DIR}/library/borealis/demo/ios/Images.xcassets"
            "${CMAKE_CURRENT_SOURCE_DIR}/scripts/ios/iOSBundleInfo.plist.in"
            "tsvitch"
            "${APP_VERSION}")
elseif (PLATFORM_PSV)
    set(VITA_MKSFOEX_FLAGS "${VITA_MKSFOEX_FLAGS} -d ATTRIBUTE2=12") # max heap size mode
    # I don't know why, but only manually specifying the link libraries in this order will not cause the program to crash
    set(APP_PLATFORM_LIB
            stdc++;mpv;
            avfilter;swscale;avformat;avcodec;swresample;avutil;
            ass;harfbuzz;fribidi;freetype;bz2;png16;
            webp;sharpyuv;
            m;z;
            SceCodecEngine_stub
            SceVideodec_stub
            SceAudiodec_stub)
    vita_create_self(${PROJECT_NAME}.self ${PROJECT_NAME} UNSAFE NOASLR)
    vita_create_vpk(${PROJECT_NAME}.vpk ${VITA_TITLEID} ${PROJECT_NAME}.self
            VERSION ${VITA_VERSION}
            NAME ${PROJECT_NAME}
            FILE ${CMAKE_SOURCE_DIR}/resources resources
            FILE ${CMAKE_SOURCE_DIR}/scripts/psv/sce_sys sce_sys
            FILE ${CMAKE_SOURCE_DIR}/scripts/psv/module/ module
            )
elseif (PLATFORM_PS4)
    add_self(${PROJECT_NAME})
    add_pkg(${PROJECT_NAME}
            ${CMAKE_BINARY_DIR}/ps4
            ${PSN_TITLE_ID}
            "TsVitch"
            ${VITA_VERSION}
            8388608
    )
    add_custom_target(${PROJECT_NAME}.data
            COMMAND "${CMAKE_COMMAND}" -E copy_directory ${BOREALIS_DIR}/ps4/sce_module ${CMAKE_BINARY_DIR}/ps4/sce_module
            COMMAND "${CMAKE_COMMAND}" -E copy_directory ${CMAKE_SOURCE_DIR}/scripts/ps4/sce_sys ${CMAKE_BINARY_DIR}/ps4/sce_sys
            COMMAND "${CMAKE_COMMAND}" -E copy_directory ${BOREALIS_DIR}/ps4/sce_sys/about ${CMAKE_BINARY_DIR}/ps4/sce_sys/about
            COMMAND "${CMAKE_COMMAND}" -E copy_directory ${PROJECT_RESOURCES} ${CMAKE_BINARY_DIR}/ps4/resources
            # Rename ja-RYU to RYU, as there may be a bug in PkgTool that not allow dirs with the same prefix exist.
            COMMAND "${CMAKE_COMMAND}" -E remove_directory ${CMAKE_BINARY_DIR}/ps4/resources/i18n/RYU
    )
    add_dependencies(${PROJECT_NAME} ${PROJECT_NAME}.data)
elseif (PLATFORM_SWITCH)
    set(BUILD_FONT_DIR ${CMAKE_BINARY_DIR}/resources/font)
    if (GIT_TAG_VERSION)
        string(SUBSTRING ${GIT_TAG_VERSION} 1 -1 APP_VERSION)
    endif ()
    if (BUILTIN_NSP)
        add_dependencies(${PROJECT_NAME} nsp_forwarder.nsp)
    endif ()
    if (USE_DEKO3D)
        gen_dksh("${PROJECT_RESOURCES}/shaders")
    endif ()
    add_custom_target(${PROJECT_NAME}.nro
        DEPENDS ${PROJECT_NAME}
        COMMAND ${NX_NACPTOOL_EXE} --create ${PROJECT_NAME} ${PROJECT_AUTHOR} ${APP_VERSION} ${PROJECT_NAME}.nacp
        COMMAND ${CMAKE_COMMAND} -E copy_directory ${PROJECT_RESOURCES} ${CMAKE_BINARY_DIR}/resources
        COMMAND ${CMAKE_COMMAND} -E remove -f ${BUILD_FONT_DIR}/*.txt ${BUILD_FONT_DIR}/switch_font.ttf
            ${BUILD_FONT_DIR}/keymap*.ttf
        COMMAND ${NX_ELF2NRO_EXE} ${PROJECT_NAME}.elf ${PROJECT_NAME}.nro --icon=${PROJECT_ICON}
            --nacp=${PROJECT_NAME}.nacp --romfsdir=${CMAKE_BINARY_DIR}/resources
        ALL
    )
endif ()

target_include_directories(${PROJECT_NAME} PRIVATE tsvitch/include tsvitch/include/api ${APP_PLATFORM_INCLUDE})
target_compile_definitions(${PROJECT_NAME} PRIVATE APP_NAME="${PROJECT_NAME}")
target_compile_options(${PROJECT_NAME} PRIVATE -ffunction-sections -fdata-sections -Wunused-variable ${APP_PLATFORM_OPTION})
if (NOT PLATFORM_ANDROID)
    target_compile_options(${PROJECT_NAME} PRIVATE
        $<$<CXX_COMPILER_ID:AppleClang,Clang>:-Wno-deprecated-literal-operator>
    )
endif ()
target_link_libraries(${PROJECT_NAME} PRIVATE wiliwiliLibExtra borealis lunasvg pystring z ${APP_PLATFORM_LIB})
target_link_options(${PROJECT_NAME} PRIVATE ${APP_PLATFORM_LINK_OPTION})

# Experimental: run Kodi Python plugin addons via an embedded CPython.
# OFF by default and desktop-only; needs Python3 development headers. When off,
# tsvitch/source/core/kodi_addon_host.cpp compiles to nothing (guarded by the
# TSVITCH_KODI_ADDONS macro), so other platforms and CI are unaffected.
option(TSVITCH_KODI_ADDONS "Experimental: host Kodi Python addons (needs an embeddable Python3)" OFF)
if (TSVITCH_KODI_ADDONS)
    if (PLATFORM_SWITCH)
        # Switch needs a STATIC CPython for libnx (no dynamic loading) installed
        # in $DEVKITPRO/portlibs/switch. See tools/kodi_addon_host/SWITCH.md for
        # how to build it (based on nx-mod/python-nx) and ship its stdlib zip.
        # Not linked unless that library is present, so a normal Switch build
        # (and CI) is unaffected.
        find_library(SWITCH_PYTHON_LIB NAMES python3.14 python3.13 python3
                     PATHS $ENV{DEVKITPRO}/portlibs/switch/lib)
        find_path(SWITCH_PYTHON_INC NAMES Python.h
                  PATHS $ENV{DEVKITPRO}/portlibs/switch/include/python3.14
                        $ENV{DEVKITPRO}/portlibs/switch/include/python3.13)
        if (SWITCH_PYTHON_LIB AND SWITCH_PYTHON_INC)
            target_compile_definitions(${PROJECT_NAME} PRIVATE TSVITCH_KODI_ADDONS)
            target_include_directories(${PROJECT_NAME} PRIVATE ${SWITCH_PYTHON_INC})
            target_link_libraries(${PROJECT_NAME} PRIVATE ${SWITCH_PYTHON_LIB})
            # Static libpython needs text relocations allowed when linked PIE.
            target_link_options(${PROJECT_NAME} PRIVATE -Wl,-z,notext)
            # Ship the Python standard library (built alongside the static lib) in
            # romfs, next to the engine, so the host can import from SD at runtime.
            get_filename_component(_switch_python_libdir ${SWITCH_PYTHON_LIB} DIRECTORY)
            set(_switch_python_zip "${_switch_python_libdir}/python3.14.zip")
            if (EXISTS "${_switch_python_zip}")
                file(COPY "${_switch_python_zip}" DESTINATION "${PROJECT_RESOURCES}/kodi")
                message(STATUS "TsVitch: staged ${_switch_python_zip} into romfs (resources/kodi)")
            else ()
                message(WARNING "TSVITCH_KODI_ADDONS on Switch: ${_switch_python_zip} not found; "
                                "the stdlib will be missing from romfs. See tools/kodi_addon_host/SWITCH.md.")
            endif ()
            message(STATUS "TsVitch: Kodi addon host ENABLED on Switch (${SWITCH_PYTHON_LIB})")
        else ()
            message(WARNING "TSVITCH_KODI_ADDONS requested on Switch but no static CPython was found in "
                            "$DEVKITPRO/portlibs/switch; the feature stays OFF. See "
                            "tools/kodi_addon_host/SWITCH.md.")
        endif ()
    else ()
        find_package(Python3 REQUIRED COMPONENTS Development)
        target_compile_definitions(${PROJECT_NAME} PRIVATE TSVITCH_KODI_ADDONS)
        target_include_directories(${PROJECT_NAME} PRIVATE ${Python3_INCLUDE_DIRS})
        target_link_libraries(${PROJECT_NAME} PRIVATE ${Python3_LIBRARIES})
        message(STATUS "TsVitch: Kodi addon host ENABLED (Python3 ${Python3_VERSION})")
    endif ()
endif ()
