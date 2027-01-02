#!/bin/bash
# TsVitch Nintendo Switch Build Script
# 
# Supports multiple rendering backends and mpv versions:
#   - deko3d (default): Primary GPU-accelerated rendering with OpenGL fallback
#   - opengl: OpenGL-only rendering (legacy, for compatibility)
#
# Usage:
#   ./scripts/build_switch.sh [OPTIONS]
#
# Options:
#   --renderer deko3d|opengl    Renderer backend (default: deko3d)
#   --mpv-version 0.36.0|0.41.0 MPV version to use (default: 0.41.0)
#
# Examples:
#   ./scripts/build_switch.sh                                  # deko3d + mpv 0.41.0
#   ./scripts/build_switch.sh --renderer opengl                # OpenGL + mpv 0.41.0
#   ./scripts/build_switch.sh --mpv-version 0.36.0             # deko3d + mpv 0.36.0
#   ./scripts/build_switch.sh --renderer opengl --mpv-version 0.36.0
#

set -e

# Default values
RENDERER="deko3d"
MPV_VERSION="0.41.0"
BUILD_DIR="cmake-build-switch"
USE_DEKO3D="ON"
BUILTIN_NSP="ON"

# DevkitPro root (allows override via DEVKITPRO env)
if [ -z "${DEVKITPRO:-}" ]; then
    DEVKITPRO="/opt/devkitpro"
    export DEVKITPRO
fi

# Prefer toolchain binaries on PATH (aarch64-none-elf-pkg-config, etc.)
if [ -d "${DEVKITPRO}/tools/bin" ]; then
    export PATH="${DEVKITPRO}/tools/bin:$PATH"
fi

# Add Homebrew paths to PATH for meson/ninja (macOS only)
if [ -d "/opt/homebrew/bin" ]; then
    export PATH="/opt/homebrew/bin:$PATH"
elif [ -d "/usr/local/bin" ]; then
    export PATH="/usr/local/bin:$PATH"
fi

# Parse arguments
while [[ $# -gt 0 ]]; do
    case "$1" in
        --renderer)
            RENDERER="$2"
            shift 2
            case "$RENDERER" in
                deko3d|opengl)
                    ;;
                *)
                    echo "❌ Invalid renderer: $RENDERER"
                    echo "Valid options: deko3d, opengl"
                    exit 1
                    ;;
            esac
            ;;
        --mpv-version)
            MPV_VERSION="$2"
            shift 2
            case "$MPV_VERSION" in
                0.36.0|0.41.0)
                    ;;
                *)
                    echo "❌ Invalid mpv version: $MPV_VERSION"
                    echo "Valid options: 0.36.0, 0.41.0"
                    exit 1
                    ;;
            esac
            ;;
        --builtin-nsp)
            case "$2" in
                on|ON|On|1|true|TRUE)
                    BUILTIN_NSP="ON"
                    ;;
                off|OFF|Off|0|false|FALSE)
                    BUILTIN_NSP="OFF"
                    ;;
                *)
                    echo "❌ Invalid builtin-nsp value: $2"
                    echo "Valid options: on, off"
                    exit 1
                    ;;
            esac
            shift 2
            ;;
        *)
            echo "❌ Unknown option: $1"
            echo "Usage: $0 [--renderer deko3d|opengl] [--mpv-version 0.36.0|0.41.0] [--builtin-nsp on|off]"
            exit 1
            ;;
    esac
done

# Configure based on renderer choice
if [ "$RENDERER" = "opengl" ]; then
    BUILD_DIR="cmake-build-switch-opengl"
    USE_DEKO3D="OFF"
fi

# cd to TsVitch
cd "$(dirname $0)/.."
git config --global --add safe.directory `pwd`

# Update the packages of the container. Their server sometimes refuses the requests:
# the packages already in the container are enough to build.
for attempt in 1 2 3; do
    dkp-pacman -Syu --noconfirm && break
    echo "⚠️  Cannot update the devkitPro packages (attempt ${attempt}/3)"
    sleep 5
done

# Ensure pkg-config can see Switch portlibs early (for libmpv detection)
export PKG_CONFIG_PATH="${DEVKITPRO}/portlibs/switch/lib/pkgconfig:${PKG_CONFIG_PATH}"

# Ensure build prerequisites are installed
ensure_prerequisites() {
    # Install pip3 if missing (needed for Meson)
    if ! command -v pip3 &> /dev/null; then
        if command -v pacman &> /dev/null; then
            pacman -Sy --noconfirm python-pip 2>/dev/null || true
        elif command -v apt-get &> /dev/null; then
            apt-get update && apt-get install -y python3-pip 2>/dev/null || true
        fi
    fi
    
    # Auto-install Meson in Docker/CI environments
    if ! command -v meson &> /dev/null; then
        if command -v pip3 &> /dev/null; then
            echo "📦 Installing Meson via pip3..."
            pip3 install --break-system-packages meson 2>/dev/null || pip3 install meson 2>/dev/null || true
            # Add user bin to PATH for pip installs
            export PATH="$HOME/.local/bin:$PATH"
        elif command -v pacman &> /dev/null; then
            echo "📦 Installing Meson via pacman..."
            pacman -Sy --noconfirm meson 2>/dev/null || true
        fi
    fi
    
    # Auto-install Ninja in Docker/CI environments
    if ! command -v ninja &> /dev/null; then
        if command -v pacman &> /dev/null; then
            echo "📦 Installing Ninja via pacman..."
            pacman -Sy --noconfirm ninja 2>/dev/null || true
        elif command -v apt-get &> /dev/null; then
            apt-get update && apt-get install -y ninja-build 2>/dev/null || true
        fi
    fi
    
    # Upgrade Meson if version too old (mpv 0.41.0 requires >= 1.3.0)
    if command -v meson &> /dev/null; then
        local meson_version=$(meson --version 2>/dev/null | head -1)
        local major=$(echo "$meson_version" | cut -d. -f1)
        local minor=$(echo "$meson_version" | cut -d. -f2)
        
        if [ -z "$major" ] || [ "$major" -lt 1 ] || ([ "$major" -eq 1 ] && [ "$minor" -lt 3 ]); then
            if command -v pip3 &> /dev/null; then
                echo "📦 Upgrading Meson to >= 1.3.0..."
                pip3 install --break-system-packages --upgrade meson 2>/dev/null || pip3 install --upgrade meson 2>/dev/null || true
            fi
        fi
    fi
}

# Check if prerequisites for mpv 0.41.0 build are available
has_build_prerequisites() {
    local missing=""
    
    command -v meson &>/dev/null || missing="${missing}Meson "
    command -v ninja &>/dev/null || missing="${missing}Ninja "
    [ -d "${DEVKITPRO}" ] || missing="${missing}DevKit-Pro "
    
    if [ -n "$missing" ]; then
        return 1
    fi
    return 0
}


# Check if libmpv is installed and version >= the specified version
mpv_installed_ge() {
    local want_version="$1"
    # Prefer target pkg-config for Switch if available
    local PC="aarch64-none-elf-pkg-config"
    if ! command -v "$PC" &>/dev/null; then
        PC="pkg-config"
    fi
    if ! command -v "$PC" &>/dev/null; then
        return 1
    fi
    local pc_name=""
    if "$PC" --exists libmpv; then
        pc_name="libmpv"
    elif "$PC" --exists mpv; then
        pc_name="mpv"
    else
        return 1
    fi
    local have_version=$("$PC" --modversion "$pc_name" 2>/dev/null | tr -d '\r')
    if [ -z "$have_version" ]; then
        return 1
    fi
    # Use sort -V to compare versions
    if [ "$(printf '%s\n' "$want_version" "$have_version" | sort -V | tail -n1)" = "$have_version" ]; then
        return 0
    fi
    return 1
}

# Try to build or use mpv 0.41.0, fallback to 0.36.0 if needed
try_mpv_0_41() {
    # If libmpv >= 0.41.0 already installed, nothing to do
    if mpv_installed_ge "0.41.0"; then
        # When using deko3d, ensure both the deko header and patched render.h are present
        if [ "$RENDERER" = "deko3d" ]; then
            NEED_FIX=0
            if [ ! -f "${DEVKITPRO}/portlibs/switch/include/mpv/render_dk3d.h" ]; then
                NEED_FIX=1
            fi
            if [ -f "${DEVKITPRO}/portlibs/switch/include/mpv/render.h" ]; then
                if ! grep -q "MPV_RENDER_PARAM_DEKO3D_FBO" \
                    "${DEVKITPRO}/portlibs/switch/include/mpv/render.h"; then
                    NEED_FIX=1
                fi
            else
                NEED_FIX=1
            fi
            if [ "$NEED_FIX" -eq 1 ]; then
                echo "ℹ️  libmpv >= 0.41.0 detected, but deko3d headers are incomplete; fixing install..."
                # Try to copy from mpv-build source if available (supports Docker mounts)
                if [ -f "/data/mpv-build/mpv-0.41.0/include/mpv/render_dk3d.h" ]; then
                    echo "📋 Copying deko3d headers from local mpv-build source..."
                    mkdir -p "${DEVKITPRO}/portlibs/switch/include/mpv"
                    # Copy both render_dk3d.h AND the patched render.h
                    cp -f "/data/mpv-build/mpv-0.41.0/include/mpv/render_dk3d.h" \
                        "${DEVKITPRO}/portlibs/switch/include/mpv/"
                    cp -f "/data/mpv-build/mpv-0.41.0/include/mpv/render.h" \
                        "${DEVKITPRO}/portlibs/switch/include/mpv/"
                    echo "✅ Copied render_dk3d.h and patched render.h"
                    return 0
                fi
                ensure_prerequisites
                if ! bash "scripts/build_mpv_0.41.0.sh" "$RENDERER"; then
                    echo "❌ Cannot build mpv 0.41.0 with $RENDERER"
                    return 1
                fi
            else
                echo "ℹ️  Detected system libmpv >= 0.41.0 with deko3d headers; skipping build"
            fi
        else
            echo "ℹ️  Detected system libmpv >= 0.41.0; skipping build"
        fi
        return 0
    fi
    
    echo "⚠️  mpv 0.41.0 package not found, checking build prerequisites..."
    ensure_prerequisites
    
    if ! has_build_prerequisites; then
        local missing=""
        command -v meson &>/dev/null || missing="${missing}meson "
        command -v ninja &>/dev/null || missing="${missing}ninja "
        [ -d "${DEVKITPRO}" ] || missing="${missing}devkitpro "
        echo "❌ Missing build prerequisites: $missing"
        echo "   Install via: pacman -S meson ninja"
        return 1
    fi
    
    echo "🔨 Building mpv 0.41.0 with $RENDERER renderer (30-45 min)..."
    if bash "scripts/build_mpv_0.41.0.sh" "$RENDERER"; then
        echo "✅ mpv 0.41.0 built successfully!"
        # Verify installation succeeded
        if mpv_installed_ge "0.41.0"; then
            return 0
        else
            echo "⚠️  mpv 0.41.0 build finished but not detected via pkg-config"
            return 1
        fi
    else
        echo "⚠️  Build failed - falling back to 0.36.0"
        return 1
    fi
}

# Select packages based on renderer and mpv version
select_packages() {
    local renderer="$1"
    local mpv_version="$2"
    
    # Base packages (always needed)
    local base_pkgs=(
        "switch-libass-0.17.1-1-any.pkg.tar.zst"
        "switch-nspmini-48d4fc2-1-any.pkg.tar.xz"
        "hacBrewPack-3.05-1-any.pkg.tar.zst"
    )
    
    if [ "$renderer" = "deko3d" ]; then
        # deko3d requires additional libraries
        # switch-ffmpeg is built from source below (build_ffmpeg_from_source) so that our
        # ffmpeg.patch — including the H.264 null-reference fix — is actually compiled in,
        # instead of the prebuilt package that carries no patches.
        printf '%s\n' \
            "deko3d-8939ff80f94d061dbc7d107e08b8e3be53e2938b-1-any.pkg.tar.zst" \
            "libuam-f8c9eef01ffe06334d530393d636d69e2b52744b-1-any.pkg.tar.zst" \
            "${base_pkgs[@]}"
        
        # deko3d-specific mpv packages
        if [ "$mpv_version" = "0.41.0" ]; then
            # For mpv 0.41.0 we build and install via Meson; do not install a fake pacman package
            # If a real pacman package exists locally with any compression, you could list it here.
            :
        else
            echo "switch-libmpv_deko3d-0.36.0-2-any.pkg.tar.zst"
        fi
    else
        # OpenGL: standard ffmpeg, no deko3d deps
        printf '%s\n' \
            "switch-ffmpeg-6.1-5-any.pkg.tar.zst" \
            "${base_pkgs[@]}" \
            "switch-libmpv-0.36.0-2-any.pkg.tar.zst"
    fi
}

# Download and install package
install_package() {
    local pkg="$1"
    if [ -f "$pkg" ]; then
        echo "📦 Using local: $pkg"
    else
        echo "📥 Downloading: $pkg"
        curl -LO "${BASE_URL}${pkg}" 2>/dev/null || {
            echo "❌ Failed to download $pkg"
            return 1
        }
    fi
    
    local local_pkg="$pkg"
    if [ ! -f "$local_pkg" ] && [ -f "packages/$pkg" ]; then
        local_pkg="packages/$pkg"
    fi

    if [ -f "$local_pkg" ]; then
        echo "📦 Using local: $local_pkg"
    else
        echo "📥 Downloading: $pkg"
        curl -LO "${BASE_URL}${pkg}" 2>/dev/null || {
            echo "❌ Failed to download $pkg"
            return 1
        }
        local_pkg="$pkg"
    fi
    dkp-pacman -U --noconfirm "$local_pkg" || {
        echo "❌ Failed to install $pkg"
        return 1
    }
}

# Build switch-ffmpeg from the local PKGBUILD so that ffmpeg.patch (which carries the
# Switch nvtegra decode port and the H.264 null-reference fix) is compiled in. The prebuilt
# package pulled from the wiliwili release has no patches, so the decoder crash would remain.
build_ffmpeg_from_source() {
    local dir="scripts/switch/ffmpeg"
    echo "🔨 Building switch-ffmpeg from source (applying ffmpeg.patch)..."

    # Build/link dependencies (standard devkitPro portlibs)
    dkp-pacman -S --needed --noconfirm \
        switch-pkg-config dkp-toolchain-vars switch-zlib switch-bzip2 \
        switch-libass switch-libfribidi switch-freetype switch-harfbuzz \
        switch-mbedtls switch-dav1d || { echo "❌ Failed to install ffmpeg build dependencies"; return 1; }

    # makepkg needs fakeroot (and zstd/xz to compress the package); the devkitPro image
    # (Debian-based) ships dkp-pacman but not these, so install them via the system apt.
    if ! command -v fakeroot >/dev/null 2>&1; then
        if command -v apt-get >/dev/null 2>&1; then
            apt-get update && apt-get install -y fakeroot zstd xz-utils || {
                echo "❌ Failed to install fakeroot (needed by makepkg)"; return 1; }
        elif command -v pacman >/dev/null 2>&1; then
            pacman -Sy --needed --noconfirm fakeroot zstd xz || {
                echo "❌ Failed to install fakeroot (needed by makepkg)"; return 1; }
        else
            echo "❌ No system package manager to install fakeroot"; return 1
        fi
    fi

    ( cd "$dir" && rm -f ./*.pkg.tar.* )

    # makepkg refuses to run as root, so build as an unprivileged user when we are root (CI docker).
    if [ "$(id -u)" -eq 0 ]; then
        id builder >/dev/null 2>&1 || useradd -m builder
        chown -R builder "$dir"
        su builder -s /bin/bash -c "export DEVKITPRO='${DEVKITPRO}' DEVKITA64='${DEVKITPRO}/devkitA64' PATH='${DEVKITPRO}/tools/bin:/usr/local/bin:/usr/bin:/bin'; cd '$(pwd)/${dir}' && dkp-makepkg -f --skipinteg" \
            || { echo "❌ switch-ffmpeg build failed"; return 1; }
    else
        ( cd "$dir" && dkp-makepkg -f --skipinteg ) || { echo "❌ switch-ffmpeg build failed"; return 1; }
    fi

    local pkg
    pkg=$(ls -1 "$dir"/switch-ffmpeg-*.pkg.tar.* 2>/dev/null | head -1)
    [ -n "$pkg" ] || { echo "❌ switch-ffmpeg package was not produced"; return 1; }
    dkp-pacman -U --noconfirm "$pkg" || { echo "❌ Failed to install the built switch-ffmpeg"; return 1; }
    echo "✅ switch-ffmpeg (patched) built and installed"
}

# CPU core detection (portable between Linux/macOS)
cpu_cores() {
    if command -v nproc >/dev/null 2>&1; then
        nproc
    elif command -v sysctl >/dev/null 2>&1; then
        sysctl -n hw.ncpu 2>/dev/null || echo 4
    else
        echo 4
    fi
}

# Main build flow

BASE_URL="https://github.com/xfangfang/wiliwili/releases/download/v0.1.0/"

# mpv is built against these packages (ffmpeg, deko3d, libuam): install them first
if [ "$RENDERER" = "deko3d" ]; then
    echo "📦 Installing dependencies..."
    while IFS= read -r pkg; do
        install_package "$pkg" || exit 1
    done < <(select_packages "$RENDERER" "$MPV_VERSION")

    # Build the patched switch-ffmpeg from source (before mpv, which links against it)
    build_ffmpeg_from_source || exit 1
fi

# Attempt to use mpv 0.41.0 if requested (must succeed for deko3d)
if [ "$MPV_VERSION" = "0.41.0" ]; then
    if ! try_mpv_0_41; then
        if [ "$RENDERER" = "deko3d" ]; then
            echo "❌ FATAL: deko3d requires mpv 0.41.0, but build or install failed"
            echo "   Cannot fallback to mpv 0.36.0 with deko3d"
            exit 1
        else
            # OpenGL can use 0.36.0
            MPV_VERSION="0.36.0"
            echo "⏹️  Falling back to mpv 0.36.0 for OpenGL rendering"
        fi
    fi
fi

# Display build configuration
echo ""
echo "━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━"
echo "TsVitch Nintendo Switch Build Configuration"
echo "  Renderer:            $RENDERER"
echo "  MPV Version:         $MPV_VERSION"
echo "  Build Directory:     $BUILD_DIR"
echo "━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━"
echo ""

# Load environment variables from .env if it exists
if [ -f ".env" ]; then
    echo "📄 Loading environment variables from .env"
    export $(grep -v '^#' .env | xargs)
fi

# Without these the app works the same, but the features that need them are left out
for var in GA_ID GA_KEY SERVER_URL SERVER_TOKEN M3U8_URL; do
    if [ -z "${!var}" ]; then
        echo "ℹ️  $var is not set (environment or .env file)"
    fi
done
ANALYTICS="OFF"
[ -n "$GA_ID" ] && [ -n "$GA_KEY" ] && ANALYTICS="ON"

# Build environment flags
UNITY_BUILD_FLAG="-DBRLS_UNITY_BUILD=OFF"
[ "${ENABLE_UNITY_BUILD}" = "true" ] && UNITY_BUILD_FLAG="-DBRLS_UNITY_BUILD=ON"

# Download and install packages
if [ "$RENDERER" != "deko3d" ]; then
    echo "📦 Installing dependencies..."
    while IFS= read -r pkg; do
        install_package "$pkg" || exit 1
    done < <(select_packages "$RENDERER" "$MPV_VERSION")
fi

# Optional: build the static CPython and enable the Kodi addon host.
# Off by default; set TSVITCH_KODI_ADDONS=ON (CI does this for the addon build).
KODI_ADDONS="OFF"
case "${TSVITCH_KODI_ADDONS:-}" in
    on|ON|On|1|true|TRUE)
        KODI_ADDONS="ON"
        echo ""
        echo "🐍 Building static CPython for the Kodi addon host..."
        # Host C toolchain (to build the host CPython) and the Switch libs that
        # libpython links against (expat for XML, zlib for the stdlib zip).
        if command -v apt-get >/dev/null 2>&1; then
            apt-get update >/dev/null 2>&1 || true
            # build-essential + the dev libs CPython's configure auto-enables for
            # the *host* interpreter (lzma/bz2/ffi/ssl/...). Without them the host
            # build fails at link (e.g. "cannot find -llzma").
            apt-get install -y \
                build-essential pkg-config zip \
                zlib1g-dev libffi-dev liblzma-dev libbz2-dev libzstd-dev libssl-dev \
                libreadline-dev libsqlite3-dev libncurses-dev libgdbm-dev uuid-dev \
                >/dev/null 2>&1 || true
        fi
        dkp-pacman -S --needed --noconfirm switch-libexpat switch-zlib >/dev/null 2>&1 || true
        bash "tools/kodi_addon_host/build_switch_python.sh" \
            || { echo "❌ Switch CPython build failed"; exit 1; }
        ;;
esac

# Build TsVitch
echo ""
echo "🔨 Building TsVitch..."
# Ensure pkg-config sees portlibs (needed for libuam detection)
export PKG_CONFIG_PATH="${DEVKITPRO}/portlibs/switch/lib/pkgconfig:${PKG_CONFIG_PATH}"
cmake -B ${BUILD_DIR} \
  -DCMAKE_BUILD_TYPE=Release \
  -DBUILTIN_NSP=${BUILTIN_NSP} \
  -DPLATFORM_SWITCH=ON \
  -DTSVITCH_KODI_ADDONS=${KODI_ADDONS} \
  -DUSE_DEKO3D=${USE_DEKO3D} \
  ${UNITY_BUILD_FLAG} \
  -DCMAKE_UNITY_BUILD_BATCH_SIZE=16 \
  -DANALYTICS=${ANALYTICS} \
  -DANALYTICS_ID="${GA_ID}" \
  -DANALYTICS_KEY="${GA_KEY}" \
  -DSERVER_URL="${SERVER_URL}" \
  -DSERVER_TOKEN="${SERVER_TOKEN}" \
  -DM3U8_URL="${M3U8_URL}"

make -C ${BUILD_DIR} TsVitch.nro -j$(cpu_cores)