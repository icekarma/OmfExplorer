#pragma once

#include "core/OmfDocument.h"
#include "core/OmfTypes.h"

#include <cstddef>
#include <cstdint>

#include <optional>
#include <utility>
#include <vector>

#include <QString>
#include <QVariant>

namespace OmfExplorer {

    //=========================================================================
    // FieldEditSpec - Typed edit metadata attached to decoded record fields
    //=========================================================================

    enum class FieldEditKind:
        std::uint8_t
    {
        None,
        Bool,
        UInt8,
        UInt16,
        UInt32,
        String,
        Enum,
        NameIndexRef,
        SegmentIndexRef,
        GroupIndexRef,
        ExternalIndexRef
    };

    struct FieldEditSpec {
        FieldEditKind                                  kind         { FieldEditKind::None };
        QString                                        fieldKey;
        int                                            itemIndex    { -1    };
        QVariant                                       currentValue;
        std::vector<std::pair<std::uint32_t, QString>> enumOptions;
        bool                                           isListRoot   { false };
        bool                                           isListItem   { false };
        QString                                        listKey;

        bool IsEditable( ) const noexcept { return kind != FieldEditKind::None; }
    };

    struct DecodedField {
        QString                       name;
        QString                       value;
        QString                       detail;
        std::optional<RecordLocation> linkTarget;
        std::vector<DecodedField>     children;
        FieldEditSpec                 edit;
    };

    struct DecodedRecord {
        QString                   title;
        QString                   expandedTypeName;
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

    //=========================================================================
    // AttachedFixupSpan - Byte range patched by a following FIXUPP record
    //=========================================================================

    struct AttachedFixupSpan {
        std::size_t    byteOffset     { };
        std::size_t    byteLength     { };
        QString        locationLabel;
        QString        targetSummary;
        bool           isSegmentRel   { true };
        RecordLocation fixuppLocation { };
        int            subrecordIndex { };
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

        // Structured field & repeating-list mutation helpers (applied to a cloned OmfRecord)
        static bool ApplyFieldEdit(
            Omf::OmfRecord&     record,
            FieldEditSpec const& spec,
            QVariant const&     newValue,
            Omf::CodePage const codePage,
            QString* const      outError = nullptr
        );

        static bool AddListEntry(
            Omf::OmfRecord& record,
            QString const&  listKey,
            QString* const  outError = nullptr
        );

        static bool RemoveListEntry(
            Omf::OmfRecord& record,
            QString const&  listKey,
            int const       itemIndex,
            QString* const  outError = nullptr
        );

        static bool MoveListEntry(
            Omf::OmfRecord& record,
            QString const&  listKey,
            int const       fromIndex,
            int const       toIndex,
            QString* const  outError = nullptr
        );

        // Collects all FIXUPP byte spans attached to a LEDATA / LIDATA / COMDAT record
        static std::vector<AttachedFixupSpan> CollectAttachedFixups(
            OmfDocument const&     document,
            RecordLocation const&  dataLocation,
            DisplaySettings const& settings
        );

    };

} // namespace OmfExplorer

Q_DECLARE_METATYPE( OmfExplorer::FieldEditSpec )
