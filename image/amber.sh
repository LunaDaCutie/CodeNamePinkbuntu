#!/bin/bash
# Builds Mesa Amber's classic i915 driver: OpenGL 1.4 on the GMA 900 to 3150.
# Ubuntu packages Amber without this one driver. Needs no root; the result goes
# to ~/.local/share/customubuntu/amber, where image/theme.sh picks it up.
set -eo pipefail
D="$HOME/.local/share/customubuntu"; W="$D/amber-build"; S="$W/sys"; L=usr/lib/x86_64-linux-gnu
V=21.3.9; SHA=5fa886809cbad99d5a488677f2efcc69a0fa65ccd0518f3582d19943285cf3a6
export APT_CONFIG="${APT_CONFIG:-${VMDIR:-$D/vm}/apt.conf}" # build.sh made it
mkdir -p "$W/debs" "$S"; cd "$W"
src="mesa-amber_$V.orig.tar.gz"
[ -e "$src" ] || curl -sfLo "$src" "http://archive.ubuntu.com/ubuntu/pool/universe/m/mesa-amber/$src"
echo "$SHA  $src" | sha256sum -c --quiet
(cd debs
for p in meson ninja-build python3-mako python3-markupsafe python3-packaging \
	python3-setuptools bison flex m4 libfl2 pkgconf-bin libpkgconf7 libdrm-dev \
	libdrm-intel1 libdrm2 libpciaccess-dev libpciaccess0 libx11-dev libx11-6 \
	libx11-xcb-dev libx11-xcb1 libxext-dev libxext6 libxfixes-dev libxfixes3 \
	libxcb1-dev libxcb1 libxcb-glx0-dev libxcb-glx0 libxcb-dri2-0-dev \
	libxcb-dri2-0 libxcb-dri3-dev libxcb-dri3-0 libxcb-present-dev libxcb-present0 \
	libxcb-shm0-dev libxcb-shm0 libxcb-randr0-dev libxcb-randr0 libxcb-sync-dev \
	libxcb-sync1 libxcb-xfixes0-dev libxcb-xfixes0 libxcb-render0-dev \
	libxcb-render0 libxcb-shape0-dev libxcb-shape0 libxxf86vm-dev libxxf86vm1 \
	libxshmfence-dev libxshmfence1 libglvnd-core-dev libglvnd-dev libexpat1-dev \
	libexpat1 zlib1g-dev zlib1g libzstd-dev libzstd1 libxau-dev libxau6 \
	libxdmcp-dev libxdmcp6 x11proto-dev libxrandr-dev libxrender-dev; do
	ls "${p}"_* >/dev/null 2>&1 || echo $p
done | xargs -r -P 6 -n 8 apt-get download -qq)
for d in debs/*.deb; do dpkg-deb -x "$d" "$S"; done
rm -rf "mesa-amber-$V" b; tar xf "$src"
# Today's C library has these two names itself.
sed -i '0,/^#define ONCE_FLAG_INIT/s//#include <stdlib.h>\n#undef ONCE_FLAG_INIT\n#define once_flag mesa_once_flag\n#define call_once mesa_call_once\n&/' \
	"mesa-amber-$V/include/c11/threads_posix.h"
printf '#!/bin/sh\nexport PKG_CONFIG_SYSROOT_DIR=%s PKG_CONFIG_LIBDIR=%s\nexec %s "$@"\n' \
	"$S" "$S/$L/pkgconfig:$S/usr/share/pkgconfig" "$S/usr/bin/pkgconf" >pc
chmod +x pc
export PATH="$S/usr/bin:$PATH" PYTHONPATH="$S/usr/lib/python3/dist-packages" \
	LD_LIBRARY_PATH="$S/$L" BISON_PKGDATADIR="$S/usr/share/bison" M4="$S/usr/bin/m4" \
	PKG_CONFIG="$W/pc" CFLAGS="-O2 -mtune=bonnell -std=gnu11 -I$S/usr/include
	-Wno-error=incompatible-pointer-types -Wno-error=implicit-function-declaration -Wno-error=int-conversion" \
	CXXFLAGS="-O2 -I$S/usr/include" LDFLAGS="-L$S/$L -Wl,-rpath-link,$S/$L"
python3 "$S/usr/bin/meson" setup b "mesa-amber-$V" --prefix=/usr \
	--libdir=lib/x86_64-linux-gnu --buildtype=plain -Db_ndebug=true -Damber=true \
	-Ddri-drivers=i915 -Dgallium-drivers= -Dvulkan-drivers= -Dplatforms=x11 \
	-Dglx=dri -Dglvnd=true -Degl=disabled -Dgbm=disabled -Dgles1=disabled \
	-Dgles2=disabled -Dllvm=disabled -Dshared-llvm=disabled -Dvalgrind=disabled \
	-Dlibunwind=disabled -Dgallium-vdpau=disabled -Dgallium-xvmc=disabled \
	-Dgallium-va=disabled -Dgallium-xa=disabled -Dbuild-tests=false >conf.log 2>&1 ||
	{ tail -5 conf.log; exit 1; }
ninja -C b >ninja.log 2>&1 || { grep -E -m8 'error|FAILED' ninja.log; exit 1; }
mkdir -p "$D/amber/dri"
# Meson's own install drops the build folder's path from the files.
rm -rf out; DESTDIR="$W/out" python3 "$S/usr/bin/meson" install -C b --no-rebuild >install.log
install -s -m644 "out/$L/libGLX_amber.so.0.0.0" "$D/amber/libGLX_amber.so.0"
install -s -m644 "out/$L/libglapi.so.0.0.0" "$D/amber/libglapi.so.0"
install -s -m644 "out/$L/dri/i915_dri.so" "$D/amber/dri/i915_dri.so"
if grep -lr "$HOME" "$D/amber"; then echo "the build folder is still in there"; exit 1; fi
sed -n '/^License/,$p' "mesa-amber-$V/docs/license.rst" >"$D/amber/LICENSE"
ls -l "$D/amber" "$D/amber/dri"
