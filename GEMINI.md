# Coding Conventions & Agent Guidelines

This document defines the C++20 and Qt 6 coding style, formatting conventions, build practices, and editing rules for **OMF Explorer**, matching `libomf` (`external/libomf`) with a Qt 6 addendum.

---

## 1. Agent Behavior & Editing Rules

* **Minimal, surgical diffs:** Do not reformat or restyle untouched code outside the scope of the requested change.
* **Preserve existing style:**
  * Never strip `const` from value parameters in function definitions (`.cpp` files).
  * Never replace `{ ... }` uniform initializations with `=` assignments unless there is a technical reason (e.g., `std::initializer_list` ambiguity).
  * Preserve column alignment in declarations, member initializer lists, and `switch` tables.
* **Verify builds:** Ensure zero warnings at MSVC `/W4` (`/permissive-`) and GCC/Clang `-Wall -Wextra`, and keep automated `QTest` suites passing.

---

## 2. Language Standard & Modern C++20 Idioms

* **Target standard:** ISO C++20 (`/std:c++20` on MSVC, `-std=gnu++20` or `-std=c++20` on Unix).
* **Header guards:** Use `#pragma once`.
* **Formatting:** Prefer `std::format( ... )` or `QStringLiteral` / `QString::asprintf` over `<sstream>` / `<iomanip>`.
* **Modern vocabulary types:**
  * Use `std::span<std::byte const>` / `std::vector<std::byte>` for raw binary data.
  * Pass `std::string_view` by value (`std::string_view const name`), not by `const&`.
  * Use `std::filesystem::path` for filesystem paths at the `libomf` boundary, and `QString` at the Qt UI boundary.
  * Mark concrete leaf classes `final` when they are not designed for further inheritance.

---

## 3. Naming Conventions

Do **not** use `snake_case` for project identifiers (only when interfacing with the C/C++ standard library or OS APIs).

| Entity | Convention | Examples |
| :--- | :--- | :--- |
| Namespaces | `UpperPascalCase` | `namespace OmfExplorer` |
| Classes, structs, enums, type aliases | `UpperPascalCase` | `OmfWorkspace`, `WorkspaceTreeModel`, `RecordCategory` |
| Enumerator values (`enum class`) | `UpperPascalCase` | `TreeViewMode::Flat`, `RecordCategory::Segments` |
| Public & protected methods / free functions | `UpperPascalCase` | `OpenFile( )`, `GetDocument( )` |
| Private methods | `_UpperPascalCase` | `_RebuildTree( )`, `_UpdateTitle( )` |
| Public struct fields, locals, parameters | `lowerCamelCase` | `filePath`, `moduleIndex`, `recordIndex` |
| Private & protected member variables | `_lowerCamelCase` | `_workspace`, `_hexEditor`, `_codePage` |
| Compile-time / local constants | `kUpperPascalCase` | `kBytesPerRow`, `kMaxRecentFiles` |

* Always specify an explicit underlying type on `enum class` declarations (e.g., `std::uint8_t`).

---

## 4. Qt 6 Addendum

* **Pure C++20 UI construction:** Author Qt Widgets and dialogs in C++ (no `.ui` XML files) for clean Git diffs and parity across MSBuild and CMake.
* **Qt virtual overrides:** Qt base-class virtual overrides (`rowCount`, `columnCount`, `index`, `parent`, `data`, `headerData`, `flags`, `paintEvent`, `resizeEvent`, `closeEvent`, etc.) necessarily keep Qt's exact lowercase names.
* **Signals & slots:** Project-defined signals and slots use `UpperPascalCase` (`DocumentOpened`, `SelectionChanged`, `_OnRecordSelected`). Connect using modern functor / pointer-to-member `QObject::connect( sender, &Sender::Signal, receiver, &Receiver::Slot )` syntax (never string-based `SIGNAL(...)`/`SLOT(...)`).
* **Qt ownership & RAII:** Use Qt parent-child ownership (`new QWidget( parent )`) for `QObject`/`QWidget` hierarchies and `std::unique_ptr` for non-`QObject` domain models (`Omf::OmfFile`, etc.).
* **Separation of concerns:** Keep `OmfExplorerCore` free of `Qt6::Widgets` and `Qt6::Gui` dependencies (only `Qt6::Core` + `libomf`) so models, undo commands, symbol indexing, and diagnostics remain fast and headlessly testable with `QTest`.

---

## 5. `const` Placement, Formatting & `#include` Ordering

* **East-`const`:** Place `const` to the **right** of the type it modifies (`QString const& path`, `Omf::OmfRecord const* const rec`).
* **Attach `*` and `&` to the type:** `T* ptr`, `T const* ptr`, `T const& ref`.
* **Value parameters are `const`:** Mark unmodified value parameters `const` in both headers and `.cpp` files.
* **Indentation:** 4 spaces, namespace bodies indented 4 spaces with closing comment (`} // namespace OmfExplorer`).
* **Spaces inside parentheses:** Put a single space after `(` and before `)`, and a single space inside empty parentheses `( )`. Angle brackets `<T>` have no interior spaces.
* **Brace placement:** `enum class` with underlying type and `class` with base classes place the colon directly after the name, base list indented on the next line, and opening `{` on its own line. Surround `public:`, `protected:`, `private:`, `signals:` with blank lines. Mark intentionally empty bodies with `/*empty*/`.
* **`#include` grouping and order:**
  1. Corresponding header for the `.cpp` file
  2. Local project headers (`"core/..."`, `"ui/..."`, `<omf/Omf.h>`)
  3. Blank line
  4. C standard library headers in C++ form (`<cstddef>`, `<cstdint>`, ...), sorted alphabetically
  5. Blank line
  6. C++ standard library headers (`<algorithm>`, `<filesystem>`, `<format>`, ...), sorted alphabetically
  7. Blank line
  8. Qt headers (`<QAbstractItemModel>`, `<QMainWindow>`, ...), sorted alphabetically
  9. Blank line
  10. Platform / OS headers (`<Windows.h>`), guarded with `#if defined _WIN32`, sorted alphabetically

---

## 6. Build Layout

* **Windows:** `OmfExplorer.slnx` (VS 2026 `v145`, `x64`, MSBuild + Qt VS Tools v3.5). Outputs in `bin/<Platform>/<Configuration>/`, libraries in `lib/<Platform>/<Configuration>/`, intermediates in `obj/<ProjectName>/<Platform>/<Configuration>/`.
* **Linux / Cross-platform:** `CMakeLists.txt` (`Qt6::Core`, `Qt6::Widgets`, `Qt6::Test`, `CTest`).
* **License:** BSD 2-Clause (`LICENSE.txt`); link Qt 6 dynamically (LGPLv3 compatible) and `libomf` statically.

