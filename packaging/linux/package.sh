#!/bin/bash
# Usage: package.sh <build dir configured with -DOPENPRESENTER_DEPLOY=ON> <appimagetool> <output dir>
# Makes the AppImage and the .rpm from one installed tree, in a new temporary folder.
set -euo pipefail
src=$(cd "$(dirname "$0")/../.." && pwd); build=$(realpath "$1"); tool=$(realpath "$2"); mkdir -p "$3"; out=$(realpath "$3")
ver=$(sed -n 's/^project(OpenPresenter VERSION \([0-9.]*\).*/\1/p' "$src/CMakeLists.txt")
work=$(mktemp -d); tree=$work/tree
cmake --install "$build" --prefix "$tree" --strip
# Libraries that Qt needs and that many systems lack or have in another version
for l in libxcb-cursor.so.0 libxcb-icccm.so.4 libxcb-image.so.0 libxcb-keysyms.so.1 libxcb-render-util.so.0 libxcb-util.so.1 \
         libxkbcommon-x11.so.0 libssl.so.3 libcrypto.so.3; do
    cp -L "$(ldconfig -p | awk -v l="$l" '$1 == l && /x86-64/ {print $NF; exit}')" "$tree/lib/"
done
mkdir -p "$tree/share/licenses"; cp "$src/LICENSE" "$src/THIRD-PARTY.md" "$tree/share/licenses/"
missing=$(find "$tree" \( -name '*.so*' -o -name openpresenter \) -type f -exec ldd {} + 2>/dev/null | grep 'not found' | sort -u || true)
[ -z "$missing" ] || echo "Not on this machine (optional plugins): $missing"

mkdir "$work/AppDir"; cp -a "$tree" "$work/AppDir/usr"
cp "$src/packaging/linux/openpresenter.desktop" "$work/AppDir/"; cp "$src/src/icon.png" "$work/AppDir/openpresenter.png"
ln -s usr/bin/openpresenter "$work/AppDir/AppRun"
ARCH=x86_64 "$tool" --appimage-extract-and-run "$work/AppDir" "$out/OpenPresenter-$ver-x86_64.AppImage"

rpmbuild -bb --quiet --target x86_64 -D "_topdir $work/rpm" -D "ver $ver" -D "tree $tree" -D "src $src" "$src/packaging/linux/openpresenter.spec"
cp "$work"/rpm/RPMS/x86_64/*.rpm "$out/OpenPresenter-$ver-x86_64.rpm"
