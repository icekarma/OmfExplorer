# OMF Explorer

**OMF Explorer** is a native C++20 Qt 6 Widgets inspector and full low-level editor for 16-bit and 32-bit OMF (`.obj` and `.lib`) files, built on [`libomf`](https://github.com/icekarma/OmfEdit) and [Zydis](https://github.com/zyantific/zydis).

---

## Features

### Multi-File Workspace & Dockable IDE
- **Multi-File Workspace:** Open multiple `.obj` and `.lib` files simultaneously via *File → Open*, Recent Files, drag-and-drop, or command-line arguments, or create new files from scratch (*File → New .OBJ Module* / *New .LIB Archive*).
- **Dockable Layout (`QMainWindow` + `QSettings`):** Persisted window geometry and dock layout with **Workspace Explorer**, **Properties & Specialized Editors**, **Hex Editor**, **Diagnostics**, and **Symbol Catalog & XRefs** panels.
- **Workspace Explorer:** Toggle between exact **Flat Record Order** and **Grouped by Category**, with live recursive filtering, modified (`*`) markers, and bad-checksum indicators.

### Full Low-Level OMF Editing
- **All 41 `libomf` Record Classes:** Typed property-grid editing with 1-based resolved index pickers (`LNAMES`, `SEGDEF`, `GRPDEF`, `EXTDEF`/`CEXTDEF`), enum selectors, hex/decimal numeric inputs, code-page-validated string editors (255-byte OMF limit), and inline list entry management (*Add Entry*, *Remove Entry*, *Move Entry Up/Down*) with keyboard shortcuts.
- **Specialized Record Editors:**
  - **SEGDEF Designer:** Interactive ACBP bitfield designer with live byte/binary preview and `LNAMES` pickers.
  - **FIXUPP Builder:** Thread (`0..3`) and relocation subrecord editor.
  - **COMENT Editor:** Comment flags, standard comment class presets, and code-page text editing.
  - **Attached Fixups Overlay:** Table of `FIXUPP` relocations targeting `LEDATA`, `LIDATA`, or `COMDAT` records with double-click navigation.
- **Live-Reparsed Hex Editor:** Virtualized 16-byte/row monospace hex + DOS code-page gutter supporting **Payload**, **Framed Record**, and **Expanded `LIDATA`** views, `FIXUPP` byte-range overlays with hover tooltips, nibble-level overwrite/insert/delete editing, and live re-parsing through `libomf` (with an option to store malformed payloads as `OmfUnknownRecord`).
- **Record Structure & Per-File Undo/Redo:** Add any of the 41 record types (16-bit or 32-bit variants), duplicate, delete, or reorder records with full per-document Undo/Redo stacks, unsaved-changes confirmation prompts, and *Save* / *Save As* / *Save All*.

### Integrity Diagnostics & Smart Index Renumbering
- **Live Diagnostics Dock:** Continuously checks all open files for invalid checksums (`CHK001`), missing `THEADR`/`MODEND` (`MOD001`/`MOD002`), orphaned `FIXUPP` relocations (`FIX001`), out-of-range 1-based indices (`IDX001`–`IDX004`), 15-bit index overflow (`IDX005`), and forward references (`ORD001`), with click-to-jump navigation.
- **Opt-In Smart 1-Based Index Renumbering:** Inserting, deleting, or reordering `LNAMES`, `SEGDEF`, `GRPDEF`, or `EXTDEF`/`COMDEF`/`CEXTDEF` records automatically analyzes all references in the module and offers atomic, undoable 1-based index renumbering.
- **Checksum Control:** Per-file Save Checksum Policy (*Preserve Original*, *Always Compute*, *Repair All on Save*, *Always Write Zero*) plus one-click *Tools → Repair All Checksums*.

### `.LIB` Archive Management
- **Module Operations (Undoable):** Import `.obj` module(s), replace, remove, and reorder modules inside `.lib` archives via the *Library* menu or tree context menus.
- **Extract & Explode:** Extract individual modules to `.obj` or explode an entire archive to a directory with DOS/Unix path stripping, Windows reserved device-name guarding (`CON`, `NUL`, `LPT1`, etc.), and collision disambiguation.
- **Automatic MS-DOS `.LIB` Layout & Dictionary Rebuild:** Automatically recalculates inter-module page alignment, `MsLibEnd` padding, and the 512-byte hashed symbol dictionary.

### Cross-File Symbol Catalog, XRefs & Scoped Rename
- **Symbol Catalog & XRefs Dock:** Live cross-file Defined Symbols and Unresolved Externals tables (`omfcatalog` semantics with stateful `FIXUPP` thread tracking), local/unreferenced filtering, and double-click navigation.
- **Interactive Symbol Rename (*Tools → Rename Symbol* / `Ctrl+R`):** Rename symbols scoped to the current module, current file, or **all open workspace files** with a live file/record preview tree, code-page & 255-byte validation, atomic per-file Undo, and automatic MS `.LIB` dictionary rebuilding.

### 16-Bit & 32-Bit x86 Disassembly
- **Zydis-Powered Disassembly Tab:** Appears automatically for `LEDATA`, `LIDATA`, `COMDAT`, and `SEGDEF` records, auto-detecting 16-bit (`USE16`) vs. 32-bit (`USE32`) mode with manual override, **Intel** and **MASM** syntax, and single-record vs. **Whole Segment** views.
- **Rich OMF Annotations & Hex Sync:** Displays inline `PUBDEF`/`LPUBDEF`/`LOCSYM` labels, `LINNUM`/`LINSYM` source line numbers, and `FIXUPP` relocation targets; synchronizes selection bidirectionally with the Hex Editor and jumps to `FIXUPP` records on double-click.

### Side-by-Side Diff & Report Export
- **Side-by-Side Diff (*Tools → Diff Active File Against Original* / *Compare Open Files / Modules*):** Weighted-LCS structural record diff, aligned decoded-field diff, and synchronized side-by-side hex diff panes with *Differences Only* filtering.
- **Export Reports (*File → Export*):** Export `omfdump`-style record dumps (verbose fields, optional raw hex, `LIDATA`/`PIDATA` expansion, file offsets) and `omfcatalog`-style symbol catalogs in **Plain Text**, **CSV**, or **Markdown**, with live preview and clipboard copy.
- **DOS Code Pages, C++ Demangling & Localization:** Live switching across CP437, CP850, CP852, CP858, CP866, CP1252, and UTF-8/Raw; Microsoft, Borland, and OpenWatcom C++ symbol demangling; Qt pluralization and optional `.qm` translation catalog support.

---

## Architecture

- **`OmfExplorerCore`** (`src/core/`, `src/disasm/`, `src/diff/`): Headless static library depending only on `Qt6::Core`, `libomf`, and `zydis`—holds the workspace/document model, undo engine, record schema, diagnostics validator, index renumberer, `.lib` archive ops, symbol renamer, report exporter, Zydis disassembler, and diff engine.
- **`OmfExplorer`** (`src/main.cpp`, `src/ui/`): Pure C++20 Qt 6 Widgets desktop GUI application (no `.ui` XML files).
- **`OmfExplorerTests`** (`tests/`): Automated `QTest` suite exercising `OmfExplorerCore`.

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

(If building via CLI with a non-default Qt installation path, pass `/p:QtInstall=C:\Qt\6.x.y\msvc2022_64`.)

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

## Third-Party Components & License

- **OMF Explorer:** BSD 2-Clause License — Copyright © Zive Technology Research 2026 ([LICENSE.txt](LICENSE.txt)).
- **`libomf` (`external/libomf`):** BSD 2-Clause License, linked statically.
- **Zydis (`external/zydis`):** MIT License ([external/zydis/LICENSE](external/zydis/LICENSE)), linked statically.
- **Qt 6:** Linked dynamically under LGPLv3.
