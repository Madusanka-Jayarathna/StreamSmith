#!/usr/bin/env bash
set -e

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT_DIR="$(cd "${SCRIPT_DIR}/.." && pwd)"
BUILD_DIR="${ROOT_DIR}/build-bundle"
DIST_DIR="${ROOT_DIR}/dist"
OS="$(uname -s)"
APP_VERSION="$(grep -E 'project\(StreamSmith VERSION' "${ROOT_DIR}/CMakeLists.txt" | sed -E 's/.*VERSION ([0-9.]+).*/\1/' || true)"
[ -z "${APP_VERSION}" ] && APP_VERSION="1.0.0"

echo "==> Building StreamSmith v${APP_VERSION} (${OS})..."
if [ "$OS" = "Darwin" ]; then
    cmake -S "${ROOT_DIR}" -B "${BUILD_DIR}" -DCMAKE_BUILD_TYPE=Release -DBUILD_GUI=ON -DBUILD_MACOS_BUNDLE=ON
elif command -v ninja >/dev/null 2>&1; then
    cmake -S "${ROOT_DIR}" -B "${BUILD_DIR}" -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_GUI=ON
else
    MAKEFLAGS="" cmake -S "${ROOT_DIR}" -B "${BUILD_DIR}" -DCMAKE_BUILD_TYPE=Release -DBUILD_GUI=ON
fi
cmake --build "${BUILD_DIR}" --config Release

echo "==> Preparing distribution folder at ${DIST_DIR}..."
rm -rf "${DIST_DIR}"
mkdir -p "${DIST_DIR}"

fetch_ytdlp() {
    local target_path="$1"
    local ytdlp_bin
    ytdlp_bin="$(command -v yt-dlp || true)"
    if [ -n "${ytdlp_bin}" ] && file "${ytdlp_bin}" | grep -qE "Mach-O|ELF|PE32"; then
        echo "==> Bundling standalone yt-dlp from ${ytdlp_bin}..."
        cp -L "${ytdlp_bin}" "${target_path}"
        chmod +x "${target_path}"
        return 0
    fi

    echo "==> Downloading standalone yt-dlp..."
    if [ "$OS" = "Darwin" ]; then
        curl -fL -o "${target_path}" https://github.com/yt-dlp/yt-dlp/releases/latest/download/yt-dlp_macos || true
    else
        curl -fL -o "${target_path}" https://github.com/yt-dlp/yt-dlp/releases/latest/download/yt-dlp || true
    fi

    if [ -s "${target_path}" ]; then
        chmod +x "${target_path}"
    else
        rm -f "${target_path}"
        echo "WARNING: Could not download yt-dlp. Place a standalone yt-dlp binary in $(dirname "${target_path}")/"
    fi
}

if [ "$OS" = "Darwin" ]; then
    APP_DIR="${DIST_DIR}/StreamSmith.app"
    MACOS_DIR="${APP_DIR}/Contents/MacOS"
    LIB_DIR="${MACOS_DIR}/lib"

    cp -R "${BUILD_DIR}/gui/StreamSmith.app" "${APP_DIR}"
    mkdir -p "${LIB_DIR}"

    # Include CLI executable inside the app bundle (named streamsmith-cli to avoid case-insensitive collision with StreamSmith)
    cp "${BUILD_DIR}/main/streamsmith" "${MACOS_DIR}/streamsmith-cli"
    chmod 755 "${MACOS_DIR}/StreamSmith" "${MACOS_DIR}/streamsmith-cli"

    fetch_ytdlp "${MACOS_DIR}/yt-dlp"

    if command -v ffmpeg >/dev/null 2>&1; then
        echo "==> Bundling ffmpeg from $(which ffmpeg)..."
        cp -L "$(which ffmpeg)" "${MACOS_DIR}/ffmpeg"
        chmod 755 "${MACOS_DIR}/ffmpeg"
    else
        echo "WARNING: ffmpeg not found on PATH. Place a static ffmpeg binary in ${MACOS_DIR}/"
    fi

    resolve_dylib() {
        local dep="$1"
        local caller_dir="$2"
        case "$dep" in
            @rpath/*)
                local name="${dep#@rpath/}"
                for dir in "${caller_dir}" /opt/homebrew/lib /usr/local/lib "${BUILD_DIR}/_deps/slint-build"; do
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

    echo "==> Bundling macOS dynamic libraries into StreamSmith.app..."
    targets=("${MACOS_DIR}/StreamSmith" "${MACOS_DIR}/streamsmith-cli")
    if [ -f "${MACOS_DIR}/ffmpeg" ]; then
        targets+=("${MACOS_DIR}/ffmpeg")
    fi
    bundle_macho_deps "${targets[@]}"

    echo "==> Re-signing StreamSmith.app..."
    chmod -R u+w "${APP_DIR}"
    for bin in "${LIB_DIR}"/*.dylib "${MACOS_DIR}/ffmpeg" "${MACOS_DIR}/streamsmith-cli" "${MACOS_DIR}/StreamSmith"; do
        [ -f "$bin" ] && codesign --force --sign - "$bin" >/dev/null 2>&1 || true
    done
    codesign --force --deep --sign - "${APP_DIR}" >/dev/null 2>&1 || true

    echo "==> Creating drag-and-drop DMG (${DIST_DIR}/StreamSmith-macOS.dmg)..."
    DMG_STAGE="${DIST_DIR}/dmg_staging"
    mkdir -p "${DMG_STAGE}"
    cp -R "${APP_DIR}" "${DMG_STAGE}/StreamSmith.app"
    ln -s /Applications "${DMG_STAGE}/Applications"
    if hdiutil create -volname "StreamSmith" -srcfolder "${DMG_STAGE}" -ov -format UDZO "${DIST_DIR}/StreamSmith-macOS.dmg"; then
        echo "==> Created ${DIST_DIR}/StreamSmith-macOS.dmg"
    else
        echo "WARNING: hdiutil could not create DMG in this environment; standalone StreamSmith.app is ready in ${APP_DIR}"
    fi
    rm -rf "${DMG_STAGE}"

else
    # Linux standalone bundle + .deb package
    BUNDLE_DIR="${DIST_DIR}/bundle"
    LIB_DIR="${BUNDLE_DIR}/lib"
    mkdir -p "${LIB_DIR}"

    cp "${BUILD_DIR}/main/streamsmith" "${BUNDLE_DIR}/streamsmith"
    cp "${BUILD_DIR}/gui/streamsmith-gui" "${BUNDLE_DIR}/streamsmith-gui"
    chmod +x "${BUNDLE_DIR}/streamsmith" "${BUNDLE_DIR}/streamsmith-gui"

    fetch_ytdlp "${BUNDLE_DIR}/yt-dlp"

    if command -v ffmpeg >/dev/null 2>&1; then
        echo "==> Bundling ffmpeg from $(which ffmpeg)..."
        cp -L "$(which ffmpeg)" "${BUNDLE_DIR}/ffmpeg"
        chmod +x "${BUNDLE_DIR}/ffmpeg"
    else
        echo "WARNING: ffmpeg not found on PATH. Place a static ffmpeg binary in ${BUNDLE_DIR}/"
    fi

    if command -v patchelf >/dev/null 2>&1; then
        for bin in "${BUNDLE_DIR}/streamsmith" "${BUNDLE_DIR}/streamsmith-gui"; do
            ldd "$bin" | awk '/=> \// {print $3}' | while read -r lib; do
                base=$(basename "$lib")
                case "$base" in
                    libc.so*|libm.so*|libpthread.so*|libdl.so*|librt.so*|libstdc++.so*|libgcc_s.so*|ld-linux*) ;;
                    *) [ -f "${LIB_DIR}/$base" ] || cp -L "$lib" "${LIB_DIR}/$base" ;;
                esac
            done
            patchelf --set-rpath '$ORIGIN/lib' "$bin"
        done
        if [ -f "${BUILD_DIR}/_deps/slint-build/libslint_cpp.so" ]; then
            cp -L "${BUILD_DIR}/_deps/slint-build/libslint_cpp.so" "${LIB_DIR}/"
        fi
        for so in "${LIB_DIR}"/*.so*; do
            [ -f "$so" ] && patchelf --set-rpath '$ORIGIN' "$so" || true
        done
    else
        echo "WARNING: patchelf not found; shared library RPATH rewriting skipped."
    fi

    tar -czvf "${DIST_DIR}/streamsmith-linux-x64.tar.gz" -C "${BUNDLE_DIR}" .

    if command -v dpkg-deb >/dev/null 2>&1; then
        ARCH="$(dpkg --print-architecture 2>/dev/null || echo amd64)"
        DEB_ROOT="${DIST_DIR}/deb_staging"
        mkdir -p "${DEB_ROOT}/DEBIAN" \
                 "${DEB_ROOT}/opt/streamsmith" \
                 "${DEB_ROOT}/usr/bin" \
                 "${DEB_ROOT}/usr/share/applications" \
                 "${DEB_ROOT}/usr/share/icons/hicolor/512x512/apps"

        cp -R "${BUNDLE_DIR}/." "${DEB_ROOT}/opt/streamsmith/"
        ln -s /opt/streamsmith/streamsmith-gui "${DEB_ROOT}/usr/bin/streamsmith-gui"
        ln -s /opt/streamsmith/streamsmith "${DEB_ROOT}/usr/bin/streamsmith"
        cp "${ROOT_DIR}/scripts/packaging/linux/streamsmith.desktop" "${DEB_ROOT}/usr/share/applications/streamsmith.desktop"
        cp "${ROOT_DIR}/gui/ui/assets/app-icon.png" "${DEB_ROOT}/usr/share/icons/hicolor/512x512/apps/streamsmith.png"

        cat > "${DEB_ROOT}/DEBIAN/control" <<EOF
Package: streamsmith
Version: ${APP_VERSION}
Section: video
Priority: optional
Architecture: ${ARCH}
Maintainer: Madusanka Jayarathna
Description: StreamSmith Media Downloader & Local Converter (GUI + CLI)
EOF
        dpkg-deb --build "${DEB_ROOT}" "${DIST_DIR}/streamsmith_${APP_VERSION}_${ARCH}.deb"
        rm -rf "${DEB_ROOT}"
    fi
fi

echo ""
echo "=========================================================="
echo " Standalone bundle created in: ${DIST_DIR}"
ls -lh "${DIST_DIR}"
echo "=========================================================="
