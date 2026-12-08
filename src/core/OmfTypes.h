#pragma once

#include <omf/Omf.h>

#include <cstddef>
#include <cstdint>

#include <string_view>
#include <vector>

#include <QMetaType>
#include <QString>

namespace OmfExplorer {

    //=========================================================================
    // Core enums, locations & display settings
    //=========================================================================

    enum class TreeViewMode:
        std::uint8_t
    {
        Flat,
        Categorized
    };

    enum class RecordCategory:
        std::uint8_t
    {
        Header,
        Names,
        Segments,
        Groups,
        Publics,
        Externals,
        Data,
        Fixups,
        DebugAndComments,
        Library,
        Other
    };

    enum class WorkspaceNodeKind:
        std::uint8_t
    {
        Invalid,
        Document,
        Module,
        CategoryGroup,
        Record,
        MsLibDictionary
    };

    struct RecordLocation {
        int  documentIndex { -1    };
        int  moduleIndex   { -1    }; // >= 0 for module records; -1 for leading/trailing wrapper records
        int  recordIndex   { -1    };
        bool isLeading     { false };
        bool isTrailing    { false };

        constexpr bool IsValid( ) const noexcept {
            return ( documentIndex >= 0 ) && ( recordIndex >= 0 ) &&
                   ( ( moduleIndex >= 0 ) || isLeading || isTrailing );
        }

        constexpr bool operator==( RecordLocation const& ) const noexcept = default;
    };

    struct DisplaySettings {
        Omf::CodePage           codePage           { };
        Omf::DemangleOptions    demangleOptions    { };
        Omf::ChecksumValidation checksumLoadPolicy { Omf::ChecksumValidation::WarnCallback };
        bool                    showHexOffsets     { true };

        bool operator==( DisplaySettings const& other ) const noexcept {
            return ( codePage == other.codePage ) &&
                   ( demangleOptions.style == other.demangleOptions.style ) &&
                   ( demangleOptions.includeReturnType == other.demangleOptions.includeReturnType ) &&
                   ( demangleOptions.includeCallingConv == other.demangleOptions.includeCallingConv ) &&
                   ( demangleOptions.includeAccessSpec == other.demangleOptions.includeAccessSpec ) &&
                   ( demangleOptions.includeMemoryModel == other.demangleOptions.includeMemoryModel ) &&
                   ( checksumLoadPolicy == other.checksumLoadPolicy ) &&
                   ( showHexOffsets == other.showHexOffsets );
        }
    };

    //=========================================================================
    // Record & formatting helpers
    //=========================================================================

    std::string_view GetRecordTypeName( Omf::RecordType const type ) noexcept;
    std::string_view GetRecordTypeExpandedName( Omf::RecordType const type ) noexcept;
    RecordCategory   GetRecordCategory( Omf::RecordType const type ) noexcept;
    QString          GetRecordCategoryName( RecordCategory const category );

    QString DecodeToQString( std::string_view const rawBytes, Omf::CodePage const cp );
    QString FormatSymbolForDisplay( std::string_view const rawSymbol, DisplaySettings const& settings );
    QString ResolveModuleDisplayName( Omf::OmfModule const& module, std::size_t const moduleIndex, Omf::CodePage const cp );

    // Hexadecimal formatting with lowercase "0x" prefix and uppercase hex digits (e.g., "0xFEDCBA98")
    QString FormatHex( std::uint64_t const value, int const minDigits = 0 );
    QString FormatHex8( std::uint8_t const value );
    QString FormatHex16( std::uint16_t const value );
    QString FormatHex32( std::uint32_t const value );

    // Qt-localized byte count ("1 byte", "0 bytes", "7 bytes", etc.)
    QString FormatByteCount( std::size_t const count );

    // Installs the lowest-priority Qt QTranslator fallback that resolves English "(s)"
    // plural forms when no locale .qm translation catalog handles the string.
    void InstallEnglishPluralFallback( );

    // Safely expands nested LIDATA / RIDATA / PIDATA blocks up to maxBytes (default 1 MiB).
    struct ExpandedIteratedData {
        std::vector<std::byte> bytes;
        bool                   truncated { false };
    };

    ExpandedIteratedData ExpandIteratedBlocks(
        std::vector<Omf::OmfLidataRecord::IteratedDataBlock> const& blocks,
        std::size_t const                                           maxBytes = 1024u * 1024u
    );

} // namespace OmfExplorer

Q_DECLARE_METATYPE( OmfExplorer::RecordLocation )
Q_DECLARE_METATYPE( OmfExplorer::WorkspaceNodeKind )

