#!/usr/bin/env bash
# Packs build/quasselglow as a .deb and a .tar.gz in dist/. Needs patchelf and WGPU_DIR; see toolchain.sh.
set -euo pipefail
cd "$(dirname "$0")/.."
version="$(sed -n 's/^    version: "\(.*\)"$/\1/p' package.blood)"
arch="$(dpkg --print-architecture)"
root="$PWD/build/package"; rm -rf "$root"; mkdir -p dist "$root"
app=quasselglow-blood
install -Dm755 build/quasselglow "$root/usr/bin/$app"
patchelf --set-rpath "\$ORIGIN/../lib/$app" "$root/usr/bin/$app"
install -Dm644 "$WGPU_DIR/lib/libwgpu_native.so" "$root/usr/lib/$app/libwgpu_native.so"
strip --strip-unneeded "$root/usr/lib/$app/libwgpu_native.so"
install -Dm644 "packaging/$app.desktop" "$root/usr/share/applications/$app.desktop"
for size in 16 32 48 64 128 256 512; do
    install -Dm644 "../src/QuasselGlow/Assets/Icons/icon_$size.png" "$root/usr/share/icons/hicolor/${size}x$size/apps/$app.png"
done
install -Dm644 ../LICENSE "$root/usr/share/doc/$app/copyright"
install -Dm644 packaging/wgpu-native-LICENSE "$root/usr/share/doc/$app/wgpu-native-LICENSE"
tar -C "$root/usr" --owner=0 --group=0 --transform "s,^\.,$app-$version," -czf "dist/$app-$version-linux-$arch.tar.gz" .
# What the two binaries are linked to, by the names this distribution gives it.
mkdir -p build/shlib/debian; printf 'Source: %s\n\nPackage: %s\nArchitecture: any\n' "$app" "$app" > build/shlib/debian/control
needs="$(cd build/shlib && dpkg-shlibdeps -O -l"$root/usr/lib/$app" "$root/usr/bin/$app" "$root/usr/lib/$app/libwgpu_native.so" | sed -n 's/^shlibs:Depends=//p')"
mkdir -p "$root/DEBIAN"
cat > "$root/DEBIAN/control" <<C
Package: $app
Version: $version
Architecture: $arch
Maintainer: QuasselGlow <oddhap@users.noreply.github.com>
Section: net
Priority: optional
Installed-Size: $(du -sk "$root/usr" | cut -f1)
Depends: $needs, fonts-inter, fonts-dejavu-core, fonts-noto-color-emoji, mesa-vulkan-drivers | libvulkan1, xdg-utils
Recommends: libsecret-1-0, libnotify4, fonts-noto-cjk
Homepage: https://github.com/oddhap/QuasselGlow
Description: Fast native client for the Quassel IRC core
 QuasselGlow connects to a Quassel core and shows its networks, channels and
 private chats. This is the small client written in Blood.
C
dpkg-deb --root-owner-group --build "$root" "dist/$app-$version-linux-$arch.deb"
