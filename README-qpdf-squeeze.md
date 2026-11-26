# QPDF Squeeze

**QPDF Squeeze** is an open-source, cross-platform desktop PDF compressor for **Windows** and **Linux**, built as a fork of [qpdf](https://github.com/qpdf/qpdf) with a native **Qt 6** GUI.

## Features

- **Lossless Compression** — Uses `libqpdf` (Flate level 9 recompression, object streams, unreferenced object cleanup) without altering image resolution or quality.
- **Resolution Downsampling (75% / 50% / 25% / Custom)** — Downsamples embedded RGB, Grayscale, and CMYK image streams using area-averaging filtering and re-encodes them with `libjpeg` (`optimize_coding` enabled). Streams are only replaced if the re-encoded size is strictly smaller than the original.
- **Batch & Drag-and-Drop** — Drop individual PDF files or entire folders onto the window and compress them in the background with live progress and cancellation support.
- **Before / After Size Comparison** — Displays original size, compressed size, and percentage saved per file and across the entire batch, with quick **Open PDF** and **Open Folder** actions.
- **Automatic `_compressed` Output Naming** — Optionally saves outputs next to each input file (e.g. `document.pdf` → `document_compressed.pdf`), or to a custom output file/folder.
- **Right-Click Context Menu (Windows Explorer & Linux File Managers)** — One-click install/uninstall directly from the app's **Context Menu** button (or via `--install-context-menu` / `--uninstall-context-menu`) without admin/sudo privileges. Right-click 1 or multiple PDFs for a cascading submenu:
  - *Lossless (Original Resolution)*
  - *75% Resolution (High)*
  - *50% Resolution (Balanced)*
  - *25% Resolution (Smallest)*
  - *Custom Options...*
  - Multi-file right-clicks on Windows Explorer are automatically coalesced into a single batch window via single-instance IPC.

## Building from Source

### Prerequisites

- C++20 compiler (GCC, Clang, or MSVC)
- CMake ≥ 3.16 and Ninja (recommended)
- `zlib` and `libjpeg` / `libjpeg-turbo`
- Qt 6 (`Qt6Widgets`)

### Linux

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_STATIC_LIBS=OFF -DBUILD_GUI=ON
cmake --build build --target qpdf-squeeze qpdf-squeeze-test -j$(nproc)
./build/qpdf-squeeze/qpdf-squeeze-test
./build/qpdf-squeeze/qpdf-squeeze
```

### Windows (MSVC + vcpkg + Qt 6)

```powershell
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release `
  -DBUILD_STATIC_LIBS=OFF -DBUILD_GUI=ON `
  -DCMAKE_PREFIX_PATH="C:\Qt\6.8.0\msvc2022_64"
cmake --build build --target qpdf-squeeze qpdf-squeeze-test
.\build\qpdf-squeeze\qpdf-squeeze-test.exe
```

Pass `-DBUILD_GUI=ON` to build **QPDF Squeeze** alongside `libqpdf` (default is `OFF` so upstream `qpdf` CLI/library builds without Qt 6 stay unaffected).

## Automated Releases (Windows & Linux)

The GitHub Actions workflow in [.github/workflows/qpdf-squeeze-release.yml](.github/workflows/qpdf-squeeze-release.yml) builds and tests **QPDF Squeeze** on both **Windows (`x64`)** and **Linux (`x86_64`)** on pushes/PRs, and publishes release archives when pushing a tag matching `v*`.

## Open-Source Licenses & Attribution

- **QPDF Squeeze** (`qpdf-squeeze/`) is licensed under the **Apache License, Version 2.0** (see [LICENSE.txt](LICENSE.txt)).
- **qpdf** is Copyright © 2005-2021 Jay Berkenbilt, 2022-2026 Jay Berkenbilt and Manfred Holger, licensed under the **Apache License, Version 2.0** (or Artistic License 2.0). See [NOTICE.md](NOTICE.md).
- **Qt 6** is dynamically linked under the **GNU Lesser General Public License v3 (LGPLv3)**. Users may replace the dynamically linked Qt 6 shared libraries (`.dll` / `.so`) in binary distributions in accordance with LGPLv3.
- **libjpeg / libjpeg-turbo** (IJG / BSD-3-Clause) and **zlib** (zlib license).
