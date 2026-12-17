# StreamSmith

StreamSmith is a lightweight desktop (Slint GUI) and command-line (CLI) application written in C++ for downloading online media via `yt-dlp` and converting/transcoding local video and audio files via `FFmpeg`.

---

## Quick Start (For End Users — Zero Prerequisites)

Pre-built standalone installers and archives include `StreamSmith` (GUI + CLI), `ffmpeg`, `yt-dlp`, and all required shared libraries.

### 1. Download
Download the installer or archive for your OS from the **[Releases](https://github.com/Madusanka-Jayarathna/StreamSmith/releases)** page:
- **macOS:** `StreamSmith-macOS.dmg` (drag-and-drop installer) or `streamsmith-macos.zip`
- **Windows (x64):** `StreamSmith-Windows-x64-Setup.exe` (installer) or `streamsmith-windows-x64.zip`
- **Linux (x64):** `streamsmith_<version>_amd64.deb` (Debian/Ubuntu package) or `streamsmith-linux-x64.tar.gz`

### 2. Install & Run (GUI & CLI)

#### macOS
1. Open `StreamSmith-macOS.dmg` and drag **StreamSmith.app** into **Applications**.
2. *(First launch if Gatekeeper prompts for unsigned apps)*:
   ```sh
   xattr -dr com.apple.quarantine /Applications/StreamSmith.app
   ```
3. **Run GUI:** Double-click **StreamSmith** in Applications (or `open /Applications/StreamSmith.app`).
4. **Run CLI:**
   ```sh
   /Applications/StreamSmith.app/Contents/MacOS/streamsmith-cli
   ```

#### Windows
1. Double-click `StreamSmith-Windows-x64-Setup.exe` and follow the installer wizard.
2. **Run GUI:** Launch **StreamSmith** from the Start Menu or Desktop shortcut.
3. **Run CLI:** Open PowerShell/Command Prompt in the install folder (`C:\Program Files\StreamSmith`) and run:
   ```powershell
   .\streamsmith-cli.exe
   ```

#### Linux (Debian / Ubuntu)
1. Install the `.deb` package:
   ```sh
   sudo apt install ./streamsmith_<version>_amd64.deb
   ```
2. **Run GUI:** Open **StreamSmith** from your Applications menu, or run `streamsmith-gui`.
3. **Run CLI:** Run `streamsmith` in a terminal.

---

## Features

- **Media Downloader (`yt-dlp`)**
  - Analyze URLs and inspect available video/audio streams and approximate file sizes.
  - Download using **Highest Quality** (`MP4`), **Video Only**, **Audio Only** (`MP3` 192k), or **Custom** (combine any video + audio stream into `MKV`).
- **Media Converter (`FFmpeg`)**
  - Inspect local media containers, codecs, bitrates, duration, and resolution.
  - Convert between `MKV`, `MP4`, `MP3`, `AAC`, and `M4A`.
  - Choose video codecs (`H.264`, `HEVC`, `AV1`, `VP9`, `MPEG2`), audio codecs (`AAC`, `MP3`, `Opus`), compression sliders, and even output dimensions (`2`–`5000`).
- **Updates (`⚙ → Search Update`)**
  - Checks StreamSmith's GitHub Releases for newer app versions and lets you open the Releases page directly.

---

## Building from Source (For Developers)

### Requirements
- **CMake** 3.21 or newer
- **C++17 / C++20 compiler** (Clang, GCC, or MSVC)
- **FFmpeg development libraries** (`libavformat`, `libavcodec`, `libavutil`)
- **Rust toolchain** (`1.95+`, via `rustup`) when building the Slint GUI (`BUILD_GUI=ON`)

### CMake Build Switches

| Option | Default | Description |
| :--- | :--- | :--- |
| `-DCMAKE_BUILD_TYPE=Release` | — | Optimized release build |
| `-DBUILD_GUI=ON \| OFF` | `ON` | Build `streamsmith-gui` (`OFF` builds CLI only without Rust/Slint) |
| `-DBUILD_MACOS_BUNDLE=ON \| OFF` | `OFF` | *(macOS only)* Build `StreamSmith.app` bundle with `.icns` icon (`OFF` builds plain `build/gui/streamsmith-gui` binary) |

### Build & Run by OS

#### macOS
```sh
# Install dependencies (once)
brew install cmake ffmpeg rustup
rustup default stable

# 1) Plain GUI + CLI executables
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DBUILD_GUI=ON
cmake --build build --config Release

# Run GUI / CLI
./build/gui/streamsmith-gui
./build/main/streamsmith

# 2) Or build macOS .app bundle
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DBUILD_GUI=ON -DBUILD_MACOS_BUNDLE=ON
cmake --build build --config Release
open build/gui/StreamSmith.app
```

*(To build CLI only without Rust/Slint, pass `-DBUILD_GUI=OFF`.)*

#### Linux (Ubuntu / Debian)
```sh
# Install dependencies
sudo apt-get update
sudo apt-get install -y \
  cmake ninja-build g++ pkg-config curl patchelf dpkg \
  libavformat-dev libavcodec-dev libavutil-dev \
  libxkbcommon-dev libwayland-dev libx11-dev libfontconfig1-dev \
  libgl1-mesa-dev libxcb-shape0-dev libxcb-xfixes0-dev
# Plus Rust via https://rustup.rs

cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_GUI=ON
cmake --build build --config Release

# Run GUI / CLI
./build/gui/streamsmith-gui
./build/main/streamsmith
```

#### Windows (x64 + vcpkg)
```powershell
vcpkg install ffmpeg[avcodec,avformat]:x64-windows

cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DBUILD_GUI=ON -DCMAKE_TOOLCHAIN_FILE="$env:VCPKG_INSTALLATION_ROOT/scripts/buildsystems/vcpkg.cmake"
cmake --build build --config Release

# Run GUI / CLI
.\build\gui\Release\StreamSmith.exe
.\build\main\Release\streamsmith.exe
```

---

## Creating Standalone Bundles & Releases

### Local Standalone Packaging (`bundle_local.sh`)
Run on your target OS to compile Release binaries, bundle your local `ffmpeg` + standalone `yt-dlp`, bundle shared libraries, and package an installer:
```sh
./scripts/bundle_local.sh
```
- **On macOS:** Generates standalone `dist/StreamSmith.app` and `dist/StreamSmith-macOS.dmg`.
- **On Linux:** Generates `dist/streamsmith-linux-x64.tar.gz` and `dist/streamsmith_<version>_amd64.deb` (when `dpkg-deb` and `patchelf` are installed).
- **On Windows:** CI uses Inno Setup (`scripts/packaging/windows/StreamSmith.iss`) to generate `StreamSmith-Windows-x64-Setup.exe`.

### Publishing New Releases (Including Newer `yt-dlp` / `ffmpeg`)
GitHub Actions ([.github/workflows/release.yml](file:///Users/madusanka/Projects/StreamSmith/.github/workflows/release.yml)) automatically downloads the latest `yt-dlp` and `ffmpeg` releases when building installers:
1. Update the version in `CMakeLists.txt` (`project(StreamSmith VERSION X.Y.Z)`) and commit.
2. Push a matching version tag:
   ```sh
   git tag vX.Y.Z
   git push origin vX.Y.Z
   ```
3. GitHub Actions builds `StreamSmith-macOS.dmg`, `StreamSmith-Windows-x64-Setup.exe`, and `streamsmith_X.Y.Z_amd64.deb` and publishes them to Releases. Users clicking **⚙ → Search Update** inside `streamsmith-gui` will see the new release and can click **Open Releases** to download the updated installer.

---

## Author & License

**Author:** Madusanka Jayarathna (2026)  
**License:** [MIT License](LICENSE)

### Third-Party Licenses
- **[yt-dlp](https://github.com/yt-dlp/yt-dlp):** [The Unlicense](https://github.com/yt-dlp/yt-dlp/blob/master/LICENSE)
- **[FFmpeg](https://ffmpeg.org/):** [LGPL v2.1+](https://www.gnu.org/licenses/old-licenses/lgpl-2.1.html) / [GPL v2+/v3](https://www.gnu.org/licenses/gpl-3.0.html)
- **[Slint](https://slint.dev/):** [GPL-3.0 / Royalty-free](https://github.com/slint-ui/slint)
- **[nlohmann/json](https://github.com/nlohmann/json):** [MIT License](https://github.com/nlohmann/json/blob/develop/LICENSE.MIT)
