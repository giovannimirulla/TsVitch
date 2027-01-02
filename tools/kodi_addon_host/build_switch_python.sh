#!/usr/bin/env bash
# Build a static CPython for Nintendo Switch (devkitA64 / libnx) suitable for
# the TsVitch Kodi addon host, and install it into $DEVKITPRO/portlibs/switch.
#
# It wraps nx-mod/python-nx (the upstream porting patches) but enables the
# modules real addons need -- pyexpat, _elementtree (XML) and the bundled hash
# modules -- and drops _sqlite3 (no sqlite portlib for Switch). _ssl is NOT
# built: devkitPro ships no OpenSSL for Switch, so HTTPS from addons is routed
# through TsVitch's C++ curl/mbedtls layer instead (see SWITCH.md).
#
# Verified on macOS (arm64) with devkitA64 release 27 / GCC 14.2.0 against
# CPython 3.14.6. Requires: devkitA64, libnx, switch-libexpat, switch-zlib,
# and a host C toolchain + python3, make, zip, curl, patch, git.
#
# Usage:  DEVKITPRO=/opt/devkitpro ./build_switch_python.sh
set -euo pipefail

export DEVKITPRO="${DEVKITPRO:-/opt/devkitpro}"
export DEVKITA64="$DEVKITPRO/devkitA64"
export PATH="$DEVKITA64/bin:$DEVKITPRO/tools/bin:$PATH"
# devkitPro's Linux docker image sets the env here; elsewhere we set it above.
[ -f /etc/profile.d/devkit-env.sh ] && source /etc/profile.d/devkit-env.sh

PYVER="${PYVER:-3.14.6}"
PYMAJOR="${PYVER%.*}"
WORK="${WORK:-${TMPDIR:-/tmp}/tsvitch-switch-python}"
PREFIX="$DEVKITPRO/portlibs/switch"
HOST=aarch64-none-elf
JOBS="${JOBS:-$(getconf _NPROCESSORS_ONLN 2>/dev/null || echo 4)}"

mkdir -p "$WORK"; cd "$WORK"

# Upstream porting patches (configure/host fixes, pyconfig.h, Setup.local).
if [ ! -d python-nx ]; then
  git clone --depth 1 https://github.com/nx-mod/python-nx.git
fi
ROOT="$WORK/python-nx"

TARBALL="Python-$PYVER.tgz"
[ -f "$TARBALL" ] || curl -fsSL "https://www.python.org/ftp/python/$PYVER/$TARBALL" -o "$TARBALL"

echo "== host CPython =="
if [ ! -x "$WORK/host/bin/python$PYMAJOR" ]; then
  rm -rf host-src; mkdir -p host-src
  tar -xzf "$TARBALL" -C host-src --strip-components=1
  ( cd host-src && ./configure --prefix="$WORK/host" --without-ensurepip --disable-test-modules >/dev/null \
      && make -j"$JOBS" >/dev/null && make install >/dev/null )
fi
export PATH="$WORK/host/bin:$PATH"

echo "== target (Switch) CPython =="
rm -rf target; mkdir -p target
tar -xzf "$TARBALL" -C target
cd "target/Python-$PYVER"

patch -p1 < "$ROOT/patches/switch-python.patch"
cp "$ROOT/patches/pyconfig.h" pyconfig.h
cp "$ROOT/patches/Setup.local" Modules/Setup.local
# No sqlite portlib for Switch; the addon host does not need sqlite3.
grep -v '^_sqlite3 ' Modules/Setup.local > Modules/Setup.local.tmp
mv Modules/Setup.local.tmp Modules/Setup.local

printf 'ac_cv_file__dev_ptmx=no\nac_cv_file__dev_tty=no\nac_cv_file__dev_ptc=no\nac_cv_header_sys_resource_h=no\nac_cv_header_ffi_h=no\nac_cv_header_sys_statvfs_h=no\nac_cv_have_decl_tzname=no\nac_cv_var_tzname=no\nac_cv_func_dirfd=no\nac_cv_have_decl_dirfd=no\nac_cv_func_fork=no\nac_cv_func_setgroups=no\nac_cv_have_decl_setgroups=no\nac_cv_func_fchdir=no\nac_cv_have_decl_fchdir=no\n' > config.site
for name in chroot fchown lchown getgrouplist initgroups seteuid setegid fdatasync; do
  printf 'ac_cv_func_%s=no\nac_cv_have_decl_%s=no\n' "$name" "$name" >> config.site
done

export CONFIG_SITE="$PWD/config.site"
export PKG_CONFIG_LIBDIR=/nonexistent
export MODULE_BUILDTYPE=static
export CFLAGS="-g -O2 -ffunction-sections -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE -D_GNU_SOURCE -I${PREFIX}/include -I${DEVKITPRO}/libnx/include"
export CXXFLAGS="$CFLAGS -fno-rtti -fno-exceptions"
export LDFLAGS="-L${PREFIX}/lib -specs=${DEVKITPRO}/libnx/switch.specs"

./configure --host="$HOST" --build="$(./config.guess)" \
  --prefix="$PREFIX" --disable-shared --without-ensurepip \
  --disable-test-modules --disable-ipv6 --without-system-expat \
  --without-system-libmpdec --without-readline --without-mimalloc \
  --with-build-python="$WORK/host/bin/python$PYMAJOR"

grep -q '^#define SSIZE_MAX' pyconfig.h || printf '#define SSIZE_MAX 0x7fffffffffffffffL\n' >> pyconfig.h

# Neutralize init_timezone (no tzset on Switch) and stub ONLY the heavy modules
# the addon host does not need. pyexpat/_elementtree and the bundled hash
# modules are intentionally kept so XML and hashlib work for real addons.
python3 - <<'PY'
from pathlib import Path
p = Path('Modules/timemodule.c'); s = p.read_text()
start = s.index('init_timezone(PyObject *m)\n{'); end = s.index('\n}\n', start) + 3
p.write_text(s[:start] + 'init_timezone(PyObject *m)\n{\n    return 0;\n}\n' + s[end:])
for module, source in (
    ('_posixsubprocess', '_posixsubprocess'),
    ('_bz2', '_bz2module'),
    ('_lzma', '_lzmamodule'),
    ('_zstd', '_zstd/_zstdmodule'),
    ('_decimal', '_decimal/_decimal'),
    ('_remote_debugging', '_remote_debugging_module'),
):
    Path(f'Modules/{source}.c').write_text(
        '#include <Python.h>\n'
        f'PyMODINIT_FUNC PyInit_{module}(void)\n'
        '{\n    return NULL;\n}\n')
PY

make -j"$JOBS" "libpython$PYMAJOR.a"

# The libpython target omits some in-tree object deps; archive them with the
# CROSS ar (the host ar corrupts the ELF archive). Needed so the hash modules
# (HACL crypto) and pyexpat/_elementtree (bundled expat) link.
aarch64-none-elf-ar rs "libpython$PYMAJOR.a" Modules/_hacl/*.o
aarch64-none-elf-ar rs "libpython$PYMAJOR.a" Modules/expat/*.o

install -m644 "libpython$PYMAJOR.a" "$PREFIX/lib/"
mkdir -p "$PREFIX/include/python$PYMAJOR"
cp -a Include/. "$PREFIX/include/python$PYMAJOR/"
install -m644 pyconfig.h "$PREFIX/include/python$PYMAJOR/"
( cd Lib && zip -qr "$PREFIX/lib/python$PYMAJOR.zip" . -x '__pycache__/*' 'test/*' 'idlelib/*' )

echo "BUILD_DONE_OK libpython$PYMAJOR.a + python$PYMAJOR.zip -> $PREFIX/lib/"
