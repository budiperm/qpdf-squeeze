<p align="center">
  <img src="qpdf-squeeze/assets/qpdf-squeeze.svg" alt="QPDF Squeeze Logo" width="96" height="96">
</p>

<h1 align="center">QPDF Squeeze</h1>

<p align="center">
  Fast, open-source cross-platform PDF compressor for <b>Windows</b> and <b>Linux</b>, powered by <code>libqpdf</code>, <code>libjpeg</code>, and <b>Qt 6</b>.
</p>

<p align="center">
  <a href="https://github.com/budiperm/qpdf-squeeze/actions/workflows/qpdf-squeeze-release.yml">
    <img src="https://github.com/budiperm/qpdf-squeeze/actions/workflows/qpdf-squeeze-release.yml/badge.svg" alt="Build & Release">
  </a>
  <a href="https://github.com/budiperm/qpdf-squeeze/releases/latest">
    <img src="https://img.shields.io/github/v/release/budiperm/qpdf-squeeze" alt="Latest Release">
  </a>
  <a href="LICENSE.txt">
    <img src="https://img.shields.io/badge/License-Apache_2.0-blue.svg" alt="Apache 2.0 License">
  </a>
</p>

---

## Features

- **Lossless Compression** — Optimizes PDF structure using `libqpdf` (Flate level 9 recompression, object streams, and unreferenced object removal) without altering image resolution or quality.
- **Resolution Downsampling (`75%`, `50%`, `25%`, or `Custom`)** — Downsamples embedded RGB, Grayscale, and CMYK image streams with area-averaging filtering and re-encodes them via `libjpeg` (`optimize_coding` enabled). Streams are only replaced when the compressed result is strictly smaller than the original.
- **Drag & Drop + Batch Processing** — Drop single PDFs, multiple PDFs, or entire folders onto the app and compress them in a background thread with live progress and cancellation support.
- **Before / After Size Comparison** — Displays original size, compressed size, and percentage saved per file and across the entire batch, with quick **Open File** and **Open Folder** actions.
- **Automatic `_compressed` Output Naming** — Saves compressed PDFs next to each source file (e.g. `document.pdf` → `document_compressed.pdf`), or to a custom output file/folder.
- **Right-Click Context Menu (Windows Explorer & Linux File Managers)** — One-click install/uninstall right from the app (no administrator/`sudo` required). Right-click 1 or multiple PDFs for instant compression without opening the full window:
  - *Lossless (Original Resolution)*
  - *75% Resolution (High)*
  - *50% Resolution (Balanced)*
  - *25% Resolution (Smallest)*
  - *Custom Options...* (opens the full app with custom sliders ready)

---

## Download & Install

Pre-built binaries for **Windows (`x64`)** and **Linux (`x86_64`)** are published automatically on the [Releases](https://github.com/budiperm/qpdf-squeeze/releases) page.

### Windows (`x64`)
1. Download `qpdf-squeeze-windows-x64.zip` and extract it to a permanent folder.
2. Run `qpdf-squeeze.exe`.
3. Optional: click **Context Menu → Install Context Menu** in the app (or run `install-context-menu.bat`) to add **Compress with QPDF Squeeze** to Windows Explorer's right-click menu *(no admin rights required; on Windows 11 it appears under "Show more options" / `Shift+F10`)*.

### Linux (`x86_64`)
1. Download `qpdf-squeeze-linux-x86_64.tar.gz` and extract it.
2. Run `./qpdf-squeeze.sh` (requires system Qt 6 libraries, e.g. `qt6-base` / `libqt6widgets6`).
3. Optional: click **Context Menu → Install Context Menu** in the app (or run `./install-context-menu.sh`) to add right-click integration for **GNOME Files (Nautilus)**, **Dolphin (KDE)**, and **Nemo**.

---

## CLI Usage

```bash
qpdf-squeeze [options] [files...]
```

| Option | Description |
|---|---|
| `--mode <lossless\|downsample>` | Select compression mode |
| `--resolution <10..100>` | Resolution scale percentage in downsample mode |
| `--quality <10..95>` | JPEG quality in downsample mode |
| `--custom` | Open full GUI with custom sliders expanded |
| `--auto-start` | Immediately start compressing in the full GUI |
| `--quick` | Compress directly and show compact result popup (*Open File* / *Open Folder*) |
| `--install-context-menu` | Install user-level Explorer / file manager right-click submenu |
| `--uninstall-context-menu` | Remove user-level right-click submenu |

---

## Building from Source

### Prerequisites
- C++20 compiler (GCC, Clang, or MSVC)
- CMake ≥ 3.16 and Ninja (recommended)
- `zlib` and `libjpeg` / `libjpeg-turbo`
- Qt 6 (`Qt6Widgets`, `Qt6Network`)

### Linux

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_STATIC_LIBS=OFF -DBUILD_GUI=ON
cmake --build build --target qpdf-squeeze qpdf-squeeze-test qpdf-squeeze-gui-test -j$(nproc)
./build/qpdf-squeeze/qpdf-squeeze-test
./build/qpdf-squeeze/qpdf-squeeze-gui-test
./build/qpdf-squeeze/qpdf-squeeze
```

### Windows (MSVC + vcpkg + Qt 6)

```powershell
vcpkg install zlib:x64-windows libjpeg-turbo:x64-windows
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release `
  -DBUILD_STATIC_LIBS=OFF -DBUILD_GUI=ON `
  -DCMAKE_TOOLCHAIN_FILE="$env:VCPKG_INSTALLATION_ROOT/scripts/buildsystems/vcpkg.cmake" `
  -DCMAKE_PREFIX_PATH="C:\Qt\6.8.0\msvc2022_64"
cmake --build build --target qpdf-squeeze qpdf-squeeze-test
.\build\qpdf-squeeze\qpdf-squeeze-test.exe
```

---

## Automatic Versioning & Releases

Every push to `main` automatically builds and tests both **Linux** and **Windows**, calculates the next [Semantic Version](https://semver.org/) tag from commit messages using [Conventional Commits](https://www.conventionalcommits.org/), pushes the new tag, and publishes a GitHub Release with binary archives:

| Commit Prefix | Version Bump | Example |
|---|---|---|
| `fix:`, `perf:`, `refactor:`, `chore:`, `docs:` | **Patch** (`+0.0.1`) | `v1.0.0` → `v1.0.1` |
| `feat:` | **Minor** (`+0.1.0`) | `v1.0.1` → `v1.1.0` |
| `feat!:`, `fix!:`, or `BREAKING CHANGE:` in commit body | **Major** (`+1.0.0`) | `v1.1.0` → `v2.0.0` |

Manual version tags (e.g. `git tag v1.0.0 && git push origin v1.0.0`) are also supported directly.

---

## Open-Source Licenses & Attribution

- **QPDF Squeeze** (`qpdf-squeeze/`) is licensed under the **Apache License, Version 2.0** (see [LICENSE.txt](LICENSE.txt)).
- Based on **[qpdf](https://github.com/qpdf/qpdf)** — Copyright © 2005-2021 Jay Berkenbilt, 2022-2026 Jay Berkenbilt and Manfred Holger, licensed under the **Apache License, Version 2.0** (or Artistic License 2.0). Full notices are preserved in [NOTICE.md](NOTICE.md).
- **Qt 6** is dynamically linked under the **GNU Lesser General Public License v3 (LGPLv3)**. Users may replace the dynamically linked Qt 6 shared libraries (`.dll` / `.so`) in binary distributions in accordance with LGPLv3.
- **libjpeg / libjpeg-turbo** (IJG / BSD-3-Clause) and **zlib** (zlib license).
