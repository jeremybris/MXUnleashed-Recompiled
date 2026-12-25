#!/bin/bash
# Linux release: ./release.sh <version> [--llvm /usr/lib/llvm-15] packs MXUnleashed-<version>-Linux-x64.tar.xz from the
# Linux build. No game code goes in it: the first start builds that from the player's copy.
#
# --llvm names an LLVM install (the folder with bin/clang and bin/ld.lld). Its clang and lld go into compiler/llvm
# with the libraries they load, so the player needs no compiler; without it the release uses the player's clang.
# Build, and take LLVM, on the oldest system the release should run on: the glibc there is the oldest it runs with.
set -euo pipefail
VERSION="${1:?usage: release.sh <version> [--llvm <folder>]}"
LLVM=""
if [ "${2:-}" = "--llvm" ]; then LLVM="${3:?--llvm needs a folder}"; fi
cd "$(dirname "$0")"
NAME="MXUnleashed-$VERSION-Linux-x64"
OUT=out/build/linux-release
[ -x "$OUT/MXUnleashed" ] || ./build.sh
SDK=$(cat "$OUT/sdk_dir.txt")
STAGE=$(mktemp -d)
trap 'rm -rf "$STAGE"' EXIT
DIR="$STAGE/$NAME"
mkdir -p "$DIR/assets" "$DIR/compiler"
# RecompLauncher reads recomplauncher.json from the top of the archive, beside the executable
cp "$OUT/MXUnleashed" "$OUT/libdxcompiler.so" "$OUT/libdxil.so" recomplauncher.json README.md "$SDK/THIRD_PARTY.txt" "$DIR/"
# the compiler folder without its work folder
for part in xbe_recomp config include xdk; do cp -r "$OUT/compiler/$part" "$DIR/compiler/"; done
strip "$DIR/MXUnleashed" "$DIR/compiler/xbe_recomp"

if [ -n "$LLVM" ]; then
    OWN="$DIR/compiler/llvm"
    mkdir -p "$OWN/bin" "$OWN/lib"
    for tool in clang ld.lld; do
        cp -L "$LLVM/bin/$tool" "$OWN/bin/$tool"
        # it looks in ../lib first; for what those libraries load in turn the game sets LD_LIBRARY_PATH
        readelf -d "$OWN/bin/$tool" | grep -q 'ORIGIN/../lib' ||
            { echo "$tool does not look for its libraries in ../lib: this LLVM cannot be bundled as it is."; exit 1; }
        # every library it loads except the C and C++ runtimes, which each system has its own of
        ldd "$LLVM/bin/$tool" | awk '$3 ~ /^\// { print $3 }' | while read -r lib; do
            case "$(basename "$lib")" in
                libc.so.* | libm.so.* | libdl.so.* | libpthread.so.* | librt.so.* | libstdc++.so.* | libgcc_s.so.*) ;;
                *) cp -Ln "$lib" "$OWN/lib/" ;;
            esac
        done
    done
    cp "$SDK/tools/LLVM-LICENSE.txt" "$OWN/"
fi
chmod 755 "$DIR/MXUnleashed" "$DIR/compiler/xbe_recomp"

# nothing made from the game may be in it
BAD=$(find "$DIR" -type f \( -name 'MXUnleashed.so' -o -iname '*.xbe' -o -iname '*.iso' -o -path '*/work/*' \))
[ -z "$BAD" ] || { echo "Files made from the game in the release: $BAD"; exit 1; }
XZ_OPT=${XZ_OPT:--T0} tar -C "$STAGE" --owner=0 --group=0 -cJf "$NAME.tar.xz" "$NAME"
echo "$NAME.tar.xz"
