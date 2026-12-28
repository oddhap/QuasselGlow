#!/usr/bin/env bash
# Fetches the pinned Blood compiler, and on Linux wgpu-native, into the folder $1, and checks both
# against their known checksums. wgpu-native is installed in /usr/local. Prints the lines a GitHub Actions job adds to its environment.
set -euo pipefail
into="$1"; mkdir -p "$into"; into="$(cd "$into" && pwd)"
get() { # url sha256 file
    curl -fsSL --retry 3 -o "$into/$3" "$1"
    if command -v sha256sum >/dev/null; then echo "$2  $into/$3" | sha256sum -c - >&2; else echo "$2  $into/$3" | shasum -a 256 -c - >&2; fi
}
case "$(uname -s)-$(uname -m)" in
    Linux-x86_64)  blood=linux-x86_64 sum=0c5e90877eda2a174500dbe02f37b35b0c5e771a7e60919b3eb42cb517fd7e84 gpu=x86_64 gpu_sum=95a4d90c071005a98d03eab348beaa6b07e16eb00d1dcdb9f8348f75eb97ec5a ;;
    Linux-aarch64) blood=linux-arm64 sum=68a0dd09f4386ee8a39c4120857e015fc94afa1830ca98341bb7a0fb294b2249 gpu=aarch64 gpu_sum=015fcdf1dbae82e614a783cc38017e5399ae0927a889fe9b69c9b664bc61b47a ;;
    Darwin-arm64)  blood=macos-arm64 sum=d480f13c805a11a829297fd5dcc9cb0cef71fbcbbacae87725dd3edaabdbe566 gpu= ;;
    *) echo "No Blood compiler for $(uname -sm)" >&2; exit 1 ;;
esac
get "https://github.com/anomalyco/blood/releases/download/v0.0.25/blood-0.0.25-$blood.tar.gz" "$sum" blood.tar.gz
mkdir -p "$into/blood" && tar -xzf "$into/blood.tar.gz" -C "$into/blood"
echo "BLOOD_HOME_DIR=$(dirname "$(find "$into/blood" -name blood -type f | head -n 1)")"
if [ -n "$gpu" ]; then
    get "https://github.com/gfx-rs/wgpu-native/releases/download/v29.0.1.1/wgpu-linux-$gpu-release.zip" "$gpu_sum" wgpu.zip
    mkdir -p "$into/wgpu" && unzip -qo "$into/wgpu.zip" -d "$into/wgpu"
    # Blood takes headers from the system's own folders only.
    sudo cp -R "$into/wgpu/include/webgpu" /usr/local/include/
    sudo cp "$into/wgpu/lib/libwgpu_native.so" /usr/local/lib/
    sudo ldconfig
    echo "BLOOD_CC=clang-19"
    echo "WGPU_DIR=$into/wgpu"
fi
