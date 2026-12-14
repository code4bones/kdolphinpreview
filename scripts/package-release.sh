#!/bin/bash
# Run after configuring, building and testing. Package only this CPack invocation.
set -euo pipefail
cd "$(dirname "$0")/.."
build=$(realpath "${BUILD_DIR:-build}")
version=$(sed -n 's/^CMAKE_PROJECT_VERSION:STATIC=//p' "$build/CMakeCache.txt")
if [[ ! $version =~ ^[0-9]+\.[0-9]+\.[0-9]+$ || ${1:-v$version} != "v$version" ]]; then
    echo "Expected a release tag matching CMake version $version" >&2
    exit 1
fi

work=$(mktemp -d "$build/package.XXXXXX")
cpack --config "$build/CPackConfig.cmake" -G DEB -B "$work"
bundle="kdolphinpreview-$version"
mkdir -p "$work/$bundle/build"
for name in kdolphinpreview kdolphinpreview-{glb,stl,blender}; do
    file="$work/${name}_${version}_amd64.deb"
    test "$(dpkg-deb -f "$file" Package)" = "$name"
    test "$(dpkg-deb -f "$file" Version)" = "$version"
    test "$(dpkg-deb -f "$file" Architecture)" = amd64
    dpkg-deb --contents "$file" >/dev/null
    cp "$file" "$work/$bundle/build/"
done
install -m 755 install.sh "$work/$bundle/"
install -m 644 README.md "$work/$bundle/"
cd "$work"
tar --owner=0 --group=0 -czf "$bundle-full.tar.gz" "$bundle"
sha256sum ./*.deb "$bundle-full.tar.gz" > SHA256SUMS
sha256sum -c SHA256SUMS
# Keep previous releases intact and expose only the files for this version.
out="$build/release/$version"
mkdir -p "$build/release"
mkdir "$out"
mv ./*.deb "$bundle-full.tar.gz" SHA256SUMS "$out/"
echo "Release files in $out"
