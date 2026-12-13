#!/usr/bin/env bash
set -e

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT_DIR="$(cd "${SCRIPT_DIR}/.." && pwd)"
DIST_DIR="${ROOT_DIR}/dist"
OS="$(uname -s)"

echo "==> Building StreamSmith..."
cmake -S "${ROOT_DIR}" -B "${ROOT_DIR}/build" -DCMAKE_BUILD_TYPE=Release
cmake --build "${ROOT_DIR}/build"

echo "==> Creating distribution folder at ${DIST_DIR}..."
rm -rf "${DIST_DIR}"
mkdir -p "${DIST_DIR}"

cp "${ROOT_DIR}/build/main/streamsmith" "${DIST_DIR}/streamsmith"
chmod +x "${DIST_DIR}/streamsmith"

# Bundle standalone yt-dlp (avoid copying Python wrapper scripts like Homebrew's yt-dlp)
YTDLP_BIN="$(command -v yt-dlp || true)"
if [ -n "${YTDLP_BIN}" ] && file "${YTDLP_BIN}" | grep -qE "Mach-O|ELF|PE32"; then
    echo "==> Bundling standalone yt-dlp from ${YTDLP_BIN}..."
    cp -L "${YTDLP_BIN}" "${DIST_DIR}/yt-dlp"
    chmod +x "${DIST_DIR}/yt-dlp"
else
    echo "==> Downloading standalone yt-dlp..."
    if [ "$OS" = "Darwin" ]; then
        curl -L -o "${DIST_DIR}/yt-dlp" https://github.com/yt-dlp/yt-dlp/releases/latest/download/yt-dlp_macos || true
    else
        curl -L -o "${DIST_DIR}/yt-dlp" https://github.com/yt-dlp/yt-dlp/releases/latest/download/yt-dlp || true
    fi
    if [ -s "${DIST_DIR}/yt-dlp" ]; then
        chmod +x "${DIST_DIR}/yt-dlp"
    else
        rm -f "${DIST_DIR}/yt-dlp"
        echo "WARNING: Could not download yt-dlp. Please place a standalone yt-dlp binary in ${DIST_DIR}/"
    fi
fi

# Locate or copy FFmpeg
if command -v ffmpeg >/dev/null 2>&1; then
    echo "==> Bundling ffmpeg from $(which ffmpeg)..."
    cp -L "$(which ffmpeg)" "${DIST_DIR}/ffmpeg"
    chmod +x "${DIST_DIR}/ffmpeg"
else
    echo "WARNING: ffmpeg not found on PATH. Please place a static ffmpeg executable in ${DIST_DIR}/"
fi

# On macOS, bundle non-system dylibs recursively into dist/lib and rewrite install names
if [ "$OS" = "Darwin" ]; then
    LIB_DIR="${DIST_DIR}/lib"
    mkdir -p "${LIB_DIR}"

    resolve_dylib() {
        local dep="$1"
        local caller_dir="$2"
        case "$dep" in
            @rpath/*)
                local name="${dep#@rpath/}"
                for dir in "${caller_dir}" /opt/homebrew/lib /usr/local/lib; do
                    if [ -f "${dir}/${name}" ]; then
                        echo "${dir}/${name}"
                        return 0
                    fi
                done
                ;;
            @loader_path/*)
                local rel="${dep#@loader_path/}"
                if [ -f "${caller_dir}/${rel}" ]; then
                    echo "${caller_dir}/${rel}"
                    return 0
                fi
                ;;
            /*)
                if [ -f "$dep" ]; then
                    echo "$dep"
                    return 0
                fi
                ;;
        esac
        return 1
    }

    bundle_macho_deps() {
        local queue=("$@")
        local processed=""
        local idx=0

        while [ $idx -lt ${#queue[@]} ]; do
            local target="${queue[$idx]}"
            idx=$((idx + 1))

            local target_real
            target_real="$(cd "$(dirname "$target")" && pwd)/$(basename "$target")"
            case " $processed " in
                *" $target_real "*) continue ;;
            esac
            processed="$processed $target_real"

            local caller_dir
            caller_dir="$(dirname "$target")"

            while IFS= read -r dep; do
                [ -z "$dep" ] && continue
                case "$dep" in
                    /System/*|/usr/lib/*|@executable_path/*) continue ;;
                esac

                local dep_name
                dep_name="$(basename "$dep")"
                local bundled_dep="${LIB_DIR}/${dep_name}"

                if [ ! -f "$bundled_dep" ]; then
                    local src_path
                    src_path="$(resolve_dylib "$dep" "$caller_dir" || true)"
                    if [ -n "$src_path" ] && [ -f "$src_path" ]; then
                        cp -L "$src_path" "$bundled_dep"
                        chmod 755 "$bundled_dep"
                        install_name_tool -id "@executable_path/lib/${dep_name}" "$bundled_dep"
                        queue+=("$bundled_dep")
                    else
                        echo "WARNING: Could not resolve dylib dependency: $dep"
                        continue
                    fi
                fi

                install_name_tool -change "$dep" "@executable_path/lib/${dep_name}" "$target"
            done < <(otool -L "$target" | tail -n +2 | awk '{print $1}')
        done
    }

    echo "==> Bundling macOS dynamic libraries..."
    targets=("${DIST_DIR}/streamsmith")
    if [ -f "${DIST_DIR}/ffmpeg" ]; then
        targets+=("${DIST_DIR}/ffmpeg")
    fi
    bundle_macho_deps "${targets[@]}"

    echo "==> Re-signing macOS binaries..."
    for bin in "${DIST_DIR}/streamsmith" "${DIST_DIR}/ffmpeg" "${LIB_DIR}"/*.dylib; do
        [ -f "$bin" ] && codesign --force --sign - "$bin" >/dev/null 2>&1 || true
    done
fi

echo ""
echo "=========================================================="
echo " Standalone bundle created successfully in:"
echo "   ${DIST_DIR}"
echo ""
echo " Contents:"
ls -lh "${DIST_DIR}"
echo "=========================================================="
