#!/usr/bin/env bash
# Install an existing Linux build or structured hypershader package.
set -euo pipefail

PLUGIN_NAME=hypershader
repo="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
destination="${2:-${XDG_CONFIG_HOME:-$HOME/.config}/obs-studio/plugins/$PLUGIN_NAME}"

if (( $# > 2 )); then
    echo "Usage: $0 [build-or-package-directory] [destination]" >&2
    exit 2
fi

if (( $# )); then
    source_dir="$1"
elif [[ ( -f "$repo/bin/64bit/$PLUGIN_NAME.so" || -f "$repo/$PLUGIN_NAME.so" ) && -d "$repo/data" ]]; then
    source_dir="$repo"
else
    source_dir=""
    for candidate in build_x86_64 build-local build; do
        if [[ -f "$repo/$candidate/cmake_install.cmake" ]]; then
            source_dir="$repo/$candidate"
            break
        fi
    done
fi

if [[ -z "$source_dir" || ! -d "$source_dir" ]]; then
    echo "No build or package directory found. Build first or specify its path." >&2
    exit 1
fi

work="$(mktemp -d)"
stage=""
cleanup(){
    [[ -z "$stage" ]] || rm -rf -- "$stage"
    rm -rf -- "$work"
}
trap cleanup EXIT
if [[ -f "$source_dir/cmake_install.cmake" ]]; then
    # Install through CMake, including nested shaders, locale, and dependencies.
    # Stage before touching the destination so incomplete builds fail safely.
    payload="$work/stage"
    cmake --install "$source_dir" --prefix "$payload"
else
    payload="$source_dir"
fi

legacy="$payload/bin/64bit/$PLUGIN_NAME.so"
modern="$payload/$PLUGIN_NAME.so"
if [[ ( ! -s "$legacy" && ! -s "$modern" ) || ! -d "$payload/data/shaders/root" || ! -d "$payload/data/stdlib" || ! -d "$payload/data/locale" ]]; then
    echo "Incomplete hypershader package: module, shader library, stdlib and locale are required." >&2
    exit 1
fi
if [[ ( -e "$modern" || -L "$modern" ) && ( -e "$legacy" || -L "$legacy" ) ]] && ! cmp -s "$modern" "$legacy"; then
    echo "Package contains mismatched OBS 33 and legacy modules; refusing installation." >&2
    exit 1
fi
# A frontend-free embedding module intentionally does not register Type Studio
# or the authoring dock. Never publish it as a desktop OBS plugin, even if
# both layout aliases contain exactly the same binary.
module="$modern"
[[ ! -s "$legacy" ]] || module="$legacy"
if ! command -v readelf >/dev/null; then
    echo "Install requires readelf (binutils) to check the module ABI." >&2
    exit 1
fi
if readelf --dyn-syms --wide "$module" 2>/dev/null |
    awk '$7 != "UND" && $8 == "hypershader_headless_abi" { found=1 } END { exit !found }'; then
    echo "Refusing headless embedding module: build with ENABLE_QT=ON and ENABLE_FRONTEND_API=ON for OBS Studio." >&2
    exit 1
fi

if [[ "$(realpath -m "$payload")" == "$(realpath -m "$destination")" ]]; then
    echo "Source and destination must differ." >&2
    exit 1
fi

# A modern-only package targets OBS 33, not the older SDK ABI. Never
# silently retain a stale legacy module alongside it or manufacture one.
if [[ ! -s "$legacy" && ( -e "$destination/bin/64bit/$PLUGIN_NAME.so" || -L "$destination/bin/64bit/$PLUGIN_NAME.so" ) ]]; then
    echo "Move aside the previous legacy installation before installing an OBS 33-only package." >&2
    exit 1
fi

# Stage a complete incoming overlay on the destination filesystem.
# Never truncate a mapped module, dependency, or resource in place.
if [[ -L "$destination" ]]; then
    echo "Resolve symlinked plugin destination before installing." >&2
    exit 1
fi
mkdir -p "$destination"
stage="$(mktemp -d "$destination/.install.XXXXXX")"
if [[ -d "$payload/bin" ]]; then
    cp -a "$payload/bin" "$stage/"
fi
cp -a "$payload/data" "$stage/"
if [[ -f "$payload/LICENSE" ]]; then
    cp -a "$payload/LICENSE" "$stage/"
fi
if [[ -s "$legacy" ]]; then
    cp -L "$stage/bin/64bit/$PLUGIN_NAME.so" "$stage/$PLUGIN_NAME.so"
    cmp "$stage/bin/64bit/$PLUGIN_NAME.so" "$stage/$PLUGIN_NAME.so"
else
    cp -L "$modern" "$stage/$PLUGIN_NAME.so"
    cmp "$modern" "$stage/$PLUGIN_NAME.so"
fi

# Reject directory/symlink conflicts before publishing any files.
# Existing files not in the incoming overlay (including local presets)
# are preserved. The package is not an all-or-nothing generation swap.
find "$stage" -mindepth 1 -type d -print0 > "$work/directories"
find "$stage" -mindepth 1 ! -type d -print0 > "$work/files"
while IFS= read -r -d '' dir; do
    target="$destination/${dir#"$stage/"}"
    if [[ -L "$target" || ( -e "$target" && ! -d "$target" ) ]]; then
        echo "Conflicting install directory: $target" >&2
        exit 1
    fi
done < "$work/directories"
while IFS= read -r -d '' file; do
    target="$destination/${file#"$stage/"}"
    if [[ ( ! -f "$file" && ! -L "$file" ) || -d "$target" ]]; then
        echo "Unsupported install entry or conflicting target: $target" >&2
        exit 1
    fi
done < "$work/files"
while IFS= read -r -d '' dir; do
    mkdir -p "$destination/${dir#"$stage/"}"
done < "$work/directories"

# Preflight the filesystem boundary so mv does not fall back to copying.
device="$(stat -c %d "$stage")"
while IFS= read -r -d '' file; do
    target="$destination/${file#"$stage/"}"
    if [[ "$(stat -c %d "$(dirname "$target")")" != "$device" ]]; then
        echo "Install crosses a filesystem boundary: $target" >&2
        exit 1
    fi
done < "$work/files"

# Publish dependencies/resources before the entry-point modules.
while IFS= read -r -d '' file; do
    rel="${file#"$stage/"}"
    case "$rel" in
        "$PLUGIN_NAME.so"|"bin/64bit/$PLUGIN_NAME.so") continue;;
    esac
    mv -Tf -- "$file" "$destination/$rel"
done < "$work/files"
if [[ -s "$legacy" ]]; then
    mv -Tf -- "$stage/bin/64bit/$PLUGIN_NAME.so" "$destination/bin/64bit/$PLUGIN_NAME.so"
fi
mv -Tf -- "$stage/$PLUGIN_NAME.so" "$destination/$PLUGIN_NAME.so"
echo "Installed hypershader into $destination"
echo "Reopen OBS to load the new module. An existing session keeps its mapped binary; resources opened later may see updated files."
