#pragma once

#include "core/OmfDocument.h"
#include "core/OmfTypes.h"
#include "core/OmfWorkspace.h"
#include "core/WorkspaceSymbolIndex.h"

#include <cstdint>

#include <QString>

namespace OmfExplorer {

    //=========================================================================
    // ReportExporter - Record dump (omfdump) & Symbol Catalog (omfcatalog)
    //=========================================================================

    struct DumpExportOptions {
        bool            verbose            { true  };
        bool            includeRawHex      { false };
        bool            expandIterated     { false };
        bool            includeFileOffsets { true  };
        DisplaySettings displaySettings    {       };
    };

    enum class CatalogExportFormat:
        std::uint8_t
    {
        PlainText,
        Csv,
        Markdown
    };

    struct CatalogExportOptions {
        CatalogExportFormat format            { CatalogExportFormat::PlainText };
        bool                includeDefined    { true                           };
        bool                includeUnresolved { true                           };
        SymbolIndexOptions  indexOptions      {                                };
    };

    class ReportExporter final {

    public:

        static QString ExportDocumentDump(
            OmfDocument const&       document,
            int const                docIndex,
            DumpExportOptions const& options
        );

        static QString ExportSymbolCatalog(
            OmfWorkspace const&         workspace,
            CatalogExportOptions const& options
        );

        static bool WriteTextToFile(
            QString const& filePath,
            QString const& content,
            QString* const outError = nullptr
        );

    };

} // namespace OmfExplorer

