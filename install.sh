#!/bin/bash
# Run as the Dolphin desktop user. Only apt needs root access.
set -euo pipefail
cd "$(dirname "$0")"
if (( EUID == 0 )); then
    echo "Запустите ./install.sh от обычного пользователя." >&2
    exit 1
fi

arch=$(dpkg --print-architecture)
build=${BUILD_DIR:-build}
shopt -s nullglob
core=("$build"/kdolphinpreview_*_"$arch".deb)
if (( ${#core[@]} != 1 )); then
    echo "В $build нужен один DEB ядра kdolphinpreview для $arch." >&2
    exit 1
fi
version=$(dpkg-deb -f "${core[0]}" Version)
packages=("$(realpath "${core[0]}")")
formats=("$@")
if (( ! $# )); then
    for file in "$build"/kdolphinpreview-*_"$version"_"$arch".deb; do
        package=$(dpkg-deb -f "$file" Package)
        formats+=("${package#kdolphinpreview-}")
    done
fi
for format in "${formats[@]}"; do
    file="$build/kdolphinpreview-${format}_${version}_${arch}.deb"
    if [[ ! $format =~ ^[a-z0-9]+$ || ! -f $file ]] ||
       [[ $(dpkg-deb -f "$file" Package) != "kdolphinpreview-$format" ]]; then
        echo "Не найден пакет формата $format версии $version." >&2
        exit 1
    fi
    packages+=("$(realpath "$file")")
done
sudo apt install "${packages[@]}"

# Preserve other preview preferences, including the selection/hover setting.
key=(--file dolphinrc --group PreviewSettings --key Plugins)
plugins=$(kreadconfig6 "${key[@]}" --default __defaults__)
if [[ $plugins != __defaults__ ]]; then
    IFS=, read -ra current <<< "$plugins"
    updated=()
    for id in "${current[@]}"; do
        [[ $id == kdolphinextthumbnail ]] && continue
        # KIO picks only one thumbnailer for application/x-blender.
        if [[ $id == blenderthumbnail && " ${formats[*]} " == *" blender "* ]]; then
            continue
        fi
        updated+=("$id")
    done
    for format in "${formats[@]}"; do
        id="kdolphinpreview_${format}thumbnail"
        [[ " ${updated[*]} " == *" $id "* ]] || updated+=("$id")
    done
    value=$(IFS=,; echo "${updated[*]}")
    if [[ $value != "$plugins" ]]; then
        kwriteconfig6 "${key[@]}" --notify "$value"
    fi
fi
kbuildsycoca6
echo "Перезапустите Dolphin. Панель «Сведения» открывается по F11."
