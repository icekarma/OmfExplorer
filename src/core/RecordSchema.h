#pragma once

#include "core/OmfDocument.h"
#include "core/OmfTypes.h"

#include <cstddef>
#include <cstdint>

#include <optional>
#include <vector>

#include <QString>

namespace OmfExplorer {

    //=========================================================================
    // DecodedField / DecodedRecord - Structured representation for all 41
    // libomf record classes, module overviews, and MS-DOS .LIB dictionaries
    //=========================================================================

    struct DecodedField {
        QString                       name;
        QString                       value;
        QString                       detail;
        std::optional<RecordLocation> linkTarget;
        std::vector<DecodedField>     children;
    };

    struct DecodedRecord {
        QString                   title;
        QString                   subtitle;
        std::size_t               fileOffset       {       };
        std::size_t               payloadSize      {       };
        std::size_t               totalSize        {       };
        std::uint8_t              opcode           {       };
        std::uint8_t              originalChecksum {       };
        std::uint8_t              computedChecksum {       };
        bool                      isMsLibRecord    { false };
        bool                      checksumValid    { true  };
        bool                      isDirty          { false };
        std::vector<DecodedField> fields;
    };

    class RecordSchema final {

    public:

        static DecodedRecord DecodeRecord(
            OmfDocument const&     document,
            RecordLocation const&  location,
            DisplaySettings const& settings
        );

        static DecodedRecord DecodeModuleOverview(
            OmfDocument const&     document,
            int const              docIndex,
            int const              moduleIndex,
            DisplaySettings const& settings
        );

        static DecodedRecord DecodeDocumentOverview(
            OmfDocument const&     document,
            DisplaySettings const& settings
        );

        static DecodedRecord DecodeMsLibDictionary(
            OmfDocument const&     document,
            int const              docIndex,
            DisplaySettings const& settings
        );

    };

} // namespace OmfExplorer

