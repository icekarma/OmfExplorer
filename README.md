# OMF Explorer

**OMF Explorer** is a native C++20 Qt 6 Widgets inspector and low-level editor for 16-bit and 32-bit OMF (`.obj` and `.lib`) files, built on [`libomf`](https://github.com/icekarma/OmfEdit).

---

## Features (Milestone 1 MVP)

- **Multi-File Workspace:** Open multiple `.obj` and `.lib` files simultaneously (File → Open, Recent Files, drag-and-drop, or command-line arguments).
- **Dockable Inspector Layout (`QMainWindow` + `QSettings`):**
  - **Workspace Explorer:** Toggle between exact **Flat Record Order** and **Grouped by Category**, with live recursive filtering and bad-checksum / dirty badges.
  - **Decoded Record & Overview Inspector:** Structured field decoding for all 41 `libomf` record classes, module overviews, document overviews, and MS-DOS `.LIB` 512-byte hashed dictionaries—with double-click cross-reference jumps to `LNAMES`, `SEGDEF`, `GRPDEF`, and `EXTDEF`/`CEXTDEF` records.
  - **Synchronized Hex View:** Virtualized 16-byte/row monospace hex + DOS code-page text viewer with **Payload**, **Framed Record** (highlighting header and checksum bytes), and **Expanded `LIDATA`** modes.
  - **Workspace Symbol Catalog & XRefs:** Live cross-file Defined Symbols and Unresolved Externals tables (`omfcatalog` semantics with stateful `FIXUPP` thread tracking) and double-click navigation.
- **DOS Code Pages & C++ Demangling:** Live switching across CP437, CP850, CP852, CP858, CP866, CP1252, and UTF-8/Raw, plus Microsoft, Borland, and OpenWatcom C++ symbol demangling with granular `DemangleOptions`.

---

## Cloning

```sh
git clone --recursive <repo-url>
```

---

## Building on Windows (Visual Studio 2026 + Qt VS Tools v3.5)

1. Install Qt 6 (`msvc2022_64` component) and the **Qt Visual Studio Tools** extension in Visual Studio 2026, and register your Qt 6 installation under *Extensions → Qt VS Tools → Qt Versions* as the default version.
2. Open `OmfExplorer.slnx` in Visual Studio 2026 (`x64` `Debug` or `Release`) and build, or run MSBuild from a Developer Command Prompt:

```cmd
msbuild OmfExplorer.slnx /m /p:Configuration=Release /p:Platform=x64
```

Outputs are written to `bin\x64\<Configuration>\OmfExplorer.exe` and `bin\x64\<Configuration>\OmfExplorerTests.exe`.

---

## Building on Linux (CMake + Qt 6)

```sh
sudo apt install qt6-base-dev cmake ninja-build
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

---

## License

BSD 2-Clause License — Copyright © Zive Technology Research 2026. Qt 6 is linked dynamically under LGPLv3.

