#!/usr/bin/env bash
# macos.sh vendor: puts OpenSSL's static libraries in vendor/openssl, to link into the app.
# macos.sh pack:   packs build/quasselglow as Quassel Glow.app in a .dmg in dist/.
set -euo pipefail
cd "$(dirname "$0")/.."
ssl="$(brew --prefix openssl@4)"
if [ "$1" = vendor ]; then
    rm -rf vendor/openssl; mkdir -p vendor/openssl/lib
    # Only the static ones, so the linker has no other choice.
    cp "$ssl/lib/libssl.a" "$ssl/lib/libcrypto.a" vendor/openssl/lib/
    cp -RL "$ssl/include" vendor/openssl/include
    exit
fi
version="$(sed -n 's/^    version: "\(.*\)"$/\1/p' package.blood)"
app="build/dmg/Quassel Glow.app"; rm -rf build/dmg; mkdir -p dist "$app/Contents/MacOS" "$app/Contents/Resources/Fonts" "$app/Contents/Resources/Licenses"
cp build/quasselglow "$app/Contents/MacOS/quasselglow"
if otool -L "$app/Contents/MacOS/quasselglow" | tail -n +2 | grep -vE '^\s(/usr/lib/|/System/)'; then echo "links to something macOS does not have" >&2; exit 1; fi
cp ../src/QuasselGlow/Assets/Icons/QuasselGlow.icns "$app/Contents/Resources/"
cp ../LICENSE "$app/Contents/Resources/Licenses/QuasselGlow.txt"
cp "$ssl"/LICENSE* "$app/Contents/Resources/Licenses/OpenSSL.txt"
# The chat's typeface, which macOS does not come with.
curl -fsSL --retry 3 -o build/inter.zip https://github.com/rsms/inter/releases/download/v4.1/Inter-4.1.zip
echo "9883fdd4a49d4fb66bd8177ba6625ef9a64aa45899767dde3d36aa425756b11e  build/inter.zip" | shasum -a 256 -c -
rm -rf build/inter; unzip -qo build/inter.zip -d build/inter
for face in Regular SemiBold Bold Italic BoldItalic; do cp "build/inter/extras/otf/Inter-$face.otf" "$app/Contents/Resources/Fonts/"; done
cp build/inter/LICENSE.txt "$app/Contents/Resources/Licenses/Inter.txt"
sed "s/@VERSION@/$version/g" packaging/Info.plist > "$app/Contents/Info.plist"
plutil -lint "$app/Contents/Info.plist"
# Signed by nobody in particular: enough for macOS to run it, not to vouch for it.
codesign --force --sign - "$app"
codesign --verify --strict "$app"
ln -s /Applications build/dmg/Applications
hdiutil create -quiet -ov -volname "Quassel Glow" -srcfolder build/dmg -format UDZO "dist/quasselglow-blood-$version-macos-arm64.dmg"
# Blood refuses to load a package with links in it, so the next build would stop at this one.
rm build/dmg/Applications
