cmake_minimum_required(VERSION 3.22)

project(OmfExplorer
    VERSION 0.1.0
    DESCRIPTION "16-bit and 32-bit OMF (.obj / .lib) Explorer and Editor"
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_AUTOMOC ON)

find_package(Qt6 REQUIRED COMPONENTS Core Widgets Test)

#=============================================================================
# Static library: libomf (from external/libomf submodule)
#=============================================================================

add_library(libomf STATIC
    external/libomf/src/OmfCodePage.cpp
    external/libomf/src/OmfDemangle.cpp
    external/libomf/src/OmfFile.cpp
)
set_target_properties(libomf PROPERTIES
    OUTPUT_NAME omf
)
target_include_directories(libomf PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/external/libomf/include"
)

if (MSVC)
    target_compile_options(libomf PRIVATE /W4 /permissive- /utf-8 /Zc:__cplusplus)
    target_compile_definitions(libomf PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
else()
    target_compile_options(libomf PRIVATE -Wall -Wextra)
endif()

#=============================================================================
# Static library: OmfExplorerCore (Qt6::Core + libomf, headless/testable)
#=============================================================================

add_library(OmfExplorerCore STATIC
    src/core/IndexRenumberer.cpp
    src/core/IndexRenumberer.h
    src/core/IntegrityValidator.cpp
    src/core/IntegrityValidator.h
    src/core/LibArchiveOps.cpp
    src/core/LibArchiveOps.h
    src/core/OmfDocument.cpp
    src/core/OmfDocument.h
    src/core/OmfTypes.cpp
    src/core/OmfTypes.h
    src/core/OmfWorkspace.cpp
    src/core/OmfWorkspace.h
    src/core/RecordFactory.cpp
    src/core/RecordFactory.h
    src/core/RecordSchema.cpp
    src/core/RecordSchema.h
    src/core/ReportExporter.cpp
    src/core/ReportExporter.h
    src/core/SymbolRenamer.cpp
    src/core/SymbolRenamer.h
    src/core/UndoCommands.cpp
    src/core/UndoCommands.h
    src/core/WorkspaceSymbolIndex.cpp
    src/core/WorkspaceSymbolIndex.h
    src/core/WorkspaceTreeModel.cpp
    src/core/WorkspaceTreeModel.h
)
target_include_directories(OmfExplorerCore PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
)
target_link_libraries(OmfExplorerCore PUBLIC
    libomf
    Qt6::Core
)

if (MSVC)
    target_compile_options(OmfExplorerCore PRIVATE /W4 /permissive- /utf-8 /Zc:__cplusplus)
    target_compile_definitions(OmfExplorerCore PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
else()
    target_compile_options(OmfExplorerCore PRIVATE -Wall -Wextra)
endif()

#=============================================================================
# Executable: OmfExplorer (Qt6::Widgets GUI application)
#=============================================================================

add_executable(OmfExplorer WIN32
    src/main.cpp
    src/ui/AddRecordDialog.cpp
    src/ui/AddRecordDialog.h
    src/ui/DiagnosticsWidget.cpp
    src/ui/DiagnosticsWidget.h
    src/ui/ExportDialogs.cpp
    src/ui/ExportDialogs.h
    src/ui/HexViewWidget.cpp
    src/ui/HexViewWidget.h
    src/ui/MainWindow.cpp
    src/ui/MainWindow.h
    src/ui/NewLibDialog.cpp
    src/ui/NewLibDialog.h
    src/ui/RecordInspectorWidget.cpp
    src/ui/RecordInspectorWidget.h
    src/ui/SpecializedEditors.cpp
    src/ui/SpecializedEditors.h
    src/ui/SymbolCatalogWidget.cpp
    src/ui/SymbolCatalogWidget.h
    src/ui/SymbolRenameDialog.cpp
    src/ui/SymbolRenameDialog.h
)
target_link_libraries(OmfExplorer PRIVATE
    OmfExplorerCore
    Qt6::Widgets
)

if (MSVC)
    target_compile_options(OmfExplorer PRIVATE /W4 /permissive- /utf-8 /Zc:__cplusplus)
    target_compile_definitions(OmfExplorer PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
else()
    target_compile_options(OmfExplorer PRIVATE -Wall -Wextra)
endif()

#=============================================================================
# Automated Tests: QTest / CTest
#=============================================================================

enable_testing()

add_executable(OmfExplorerTests
    tests/TestOmfExplorerCore.cpp
    tests/TestOmfExplorerCore.h
)
target_link_libraries(OmfExplorerTests PRIVATE
    OmfExplorerCore
    Qt6::Test
)

if (MSVC)
    target_compile_options(OmfExplorerTests PRIVATE /W4 /permissive- /utf-8 /Zc:__cplusplus)
    target_compile_definitions(OmfExplorerTests PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
else()
    target_compile_options(OmfExplorerTests PRIVATE -Wall -Wextra)
endif()

add_test(NAME OmfExplorerCoreTests COMMAND OmfExplorerTests)

