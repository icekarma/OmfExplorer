#pragma once

#include "core/OmfDocument.h"
#include "core/OmfTypes.h"
#include "core/RecordSchema.h"

#include <cstddef>
#include <cstdint>

#include <vector>

#include <QString>

namespace OmfExplorer {

    //=========================================================================
    // OmfDiffEngine - Structural, decoded-field & byte-level OMF diff engine
    //=========================================================================

    enum class DiffKind:
        std::uint8_t
    {
        Unchanged,
        Modified,
        Added,
        Removed
    };

    struct FieldDiffRow {
        DiffKind kind       { DiffKind::Unchanged };
        QString  fieldPath;
        QString  leftValue;
        QString  rightValue;
    };

    struct RecordDiffRow {
        DiffKind               kind               { DiffKind::Unchanged };
        QString                section;
        int                    leftRecordIndex    { -1                  };
        int                    rightRecordIndex   { -1                  };
        QString                leftLabel;
        QString                rightLabel;
        QString                leftSummary;
        QString                rightSummary;
        std::vector<std::byte> leftPayload;
        std::vector<std::byte> rightPayload;
        DecodedRecord          leftDecoded;
        DecodedRecord          rightDecoded;
        std::size_t            differingByteCount { 0u                  };
    };

    struct OmfDiffResult {
        QString                    leftTitle;
        QString                    rightTitle;
        QString                    errorMessage;
        int                        addedCount     { };
        int                        removedCount   { };
        int                        modifiedCount  { };
        int                        unchangedCount { };
        std::vector<RecordDiffRow> rows;

        bool HasError( ) const noexcept       { return !errorMessage.isEmpty( ); }
        bool HasDifferences( ) const noexcept { return ( addedCount > 0 ) || ( removedCount > 0 ) || ( modifiedCount > 0 ); }
    };

    class OmfDiffEngine final {

    public:

        static OmfDiffResult DiffAgainstOriginal(
            OmfDocument const&     document,
            DisplaySettings const& settings
        );

        static OmfDiffResult DiffDocuments(
            OmfDocument const&     leftDoc,
            OmfDocument const&     rightDoc,
            DisplaySettings const& settings
        );

        static OmfDiffResult DiffModules(
            OmfDocument const&     leftDoc,
            int const              leftModuleIndex,
            OmfDocument const&     rightDoc,
            int const              rightModuleIndex,
            DisplaySettings const& settings
        );

        static std::vector<FieldDiffRow> BuildFieldDiff(
            DecodedRecord const& leftDecoded,
            DecodedRecord const& rightDecoded
        );

    };

} // namespace OmfExplorer

