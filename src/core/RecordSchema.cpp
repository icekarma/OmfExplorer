#include "core/RecordSchema.h"

#include <cstddef>
#include <cstdint>

#include <algorithm>
#include <array>
#include <exception>
#include <map>
#include <string>
#include <utility>
#include <variant>

namespace OmfExplorer {

    namespace {

        QString Hex8( std::uint8_t const v ) {
            return QStringLiteral( "0x%1" ).arg( v, 2, 16, QLatin1Char( '0' ) ).toUpper( );
        }

        QString Hex16( std::uint16_t const v ) {
            return QStringLiteral( "0x%1" ).arg( v, 4, 16, QLatin1Char( '0' ) ).toUpper( );
        }

        QString Hex32( std::uint32_t const v ) {
            return QStringLiteral( "0x%1" ).arg( v, 8, 16, QLatin1Char( '0' ) ).toUpper( );
        }

        QString BoolStr( bool const v ) {
            return v ? QStringLiteral( "Yes" ) : QStringLiteral( "No" );
        }

        std::vector<std::pair<std::uint32_t, QString>> const& AlignmentOptions( ) {
            static std::vector<std::pair<std::uint32_t, QString>> const kOpts {
                { 0u, QStringLiteral( "Absolute (0)" ) },
                { 1u, QStringLiteral( "Byte (1)" ) },
                { 2u, QStringLiteral( "Word (2)" ) },
                { 3u, QStringLiteral( "Paragraph / 16B (3)" ) },
                { 4u, QStringLiteral( "Page / 256B (4)" ) },
                { 5u, QStringLiteral( "Dword / 4B (5)" ) },
                { 6u, QStringLiteral( "LTL Paragraph (6)" ) }
            };
            return kOpts;
        }

        std::vector<std::pair<std::uint32_t, QString>> const& CombinationOptions( ) {
            static std::vector<std::pair<std::uint32_t, QString>> const kOpts {
                { 0u, QStringLiteral( "Private (0)" ) },
                { 2u, QStringLiteral( "Public (2)" ) },
                { 4u, QStringLiteral( "Public (4)" ) },
                { 5u, QStringLiteral( "Stack (5)" ) },
                { 6u, QStringLiteral( "Common (6)" ) },
                { 7u, QStringLiteral( "Public (7)" ) }
            };
            return kOpts;
        }

        std::vector<std::pair<std::uint32_t, QString>> const& FixupLocationOptions( ) {
            static std::vector<std::pair<std::uint32_t, QString>> const kOpts {
                {  0u, QStringLiteral( "LowByte (0)" ) },
                {  1u, QStringLiteral( "Offset16 (1)" ) },
                {  2u, QStringLiteral( "Base / Segment (2)" ) },
                {  3u, QStringLiteral( "FarPtr 16:16 (3)" ) },
                {  4u, QStringLiteral( "HighByte (4)" ) },
                {  5u, QStringLiteral( "LoaderResolved16 (5)" ) },
                {  9u, QStringLiteral( "Offset32 (9)" ) },
                { 11u, QStringLiteral( "FarPtr 16:32 (11)" ) },
                { 13u, QStringLiteral( "LoaderResolved32 (13)" ) }
            };
            return kOpts;
        }

        std::vector<std::pair<std::uint32_t, QString>> const& SelectionCriteriaOptions( ) {
            static std::vector<std::pair<std::uint32_t, QString>> const kOpts {
                { 0u, QStringLiteral( "NoMatch (0)" ) },
                { 1u, QStringLiteral( "PickAny (1)" ) },
                { 2u, QStringLiteral( "SameSize (2)" ) },
                { 3u, QStringLiteral( "ExactMatch (3)" ) }
            };
            return kOpts;
        }

        std::vector<std::pair<std::uint32_t, QString>> const& AllocationTypeOptions( ) {
            static std::vector<std::pair<std::uint32_t, QString>> const kOpts {
                { 0u, QStringLiteral( "Explicit (0)" ) },
                { 1u, QStringLiteral( "FarCode (1)" ) },
                { 2u, QStringLiteral( "FarData (2)" ) },
                { 3u, QStringLiteral( "Code32 (3)" ) },
                { 4u, QStringLiteral( "Data32 (4)" ) }
            };
            return kOpts;
        }

        QString AlignmentName( Omf::OmfSegdefRecord::Alignment const a ) {
            for ( auto const& [val, label] : AlignmentOptions( ) ) {
                if ( val == static_cast<std::uint32_t>( a ) ) { return label; }
            }
            return QStringLiteral( "Unknown (%1)" ).arg( static_cast<unsigned>( a ) );
        }

        QString CombinationName( Omf::OmfSegdefRecord::Combination const c ) {
            for ( auto const& [val, label] : CombinationOptions( ) ) {
                if ( val == static_cast<std::uint32_t>( c ) ) { return label; }
            }
            return QStringLiteral( "Unknown (%1)" ).arg( static_cast<unsigned>( c ) );
        }

        QString FixupLocationName( Omf::FixupLocationType const loc ) {
            for ( auto const& [val, label] : FixupLocationOptions( ) ) {
                if ( val == static_cast<std::uint32_t>( loc ) ) { return label; }
            }
            return QStringLiteral( "Loc (%1)" ).arg( static_cast<unsigned>( loc ) );
        }

        std::size_t FixupLocationByteWidth( Omf::FixupLocationType const loc ) noexcept {
            switch ( loc ) {
                case Omf::FixupLocationType::LowByte:
                case Omf::FixupLocationType::HighByte:
                    return 1u;
                case Omf::FixupLocationType::Offset16:
                case Omf::FixupLocationType::SegmentBase:
                case Omf::FixupLocationType::LoaderResolved16:
                    return 2u;
                case Omf::FixupLocationType::FarPointer16_16:
                case Omf::FixupLocationType::Offset32:
                case Omf::FixupLocationType::LoaderResolved32:
                    return 4u;
                case Omf::FixupLocationType::FarPointer16_32:
                    return 6u;
            }
            return 2u;
        }

        QString CommentClassName( std::uint8_t const cc ) {
            switch ( cc ) {
                case 0x00u: return QStringLiteral( "Translator" );
                case 0x81u: return QStringLiteral( "Library Specifier (Obs.)" );
                case 0x9Du: return QStringLiteral( "Memory Model / Compiler Flags" );
                case 0x9Eu: return QStringLiteral( "DOSSEG Segment Order" );
                case 0x9Fu: return QStringLiteral( "Default Library Search Name" );
                case 0xA0u: return QStringLiteral( "OMF Extensions" );
                case 0xA1u: return QStringLiteral( "New OMF Extension (CodeView)" );
                case 0xA2u: return QStringLiteral( "Link Pass Separator" );
                case 0xA3u: return QStringLiteral( "LIBMOD (Library Module Name)" );
                case 0xA4u: return QStringLiteral( "EXESTR (Executable String)" );
                case 0xA6u: return QStringLiteral( "INCERR (Incremental Compilation Error)" );
                case 0xA7u: return QStringLiteral( "NOPAD (No Segment Padding)" );
                case 0xA8u: return QStringLiteral( "WKEXT (Weak Externals)" );
                case 0xA9u: return QStringLiteral( "LZEXT (Lazy Externals)" );
                case 0xAAu: return QStringLiteral( "Phar Lap Format" );
                case 0xE9u: return QStringLiteral( "Borland Dependency File" );
                case 0xFFu: return QStringLiteral( "Microsoft QuickC Command Line" );
                default:    return QStringLiteral( "Vendor / Custom" );
            }
        }

        FieldEditSpec MakeBoolEdit( QString const& key, bool const cur, int const itemIdx = -1 ) {
            FieldEditSpec s;
            s.kind         = FieldEditKind::Bool;
            s.fieldKey     = key;
            s.itemIndex    = itemIdx;
            s.currentValue = cur;
            return s;
        }

        FieldEditSpec MakeUIntEdit( FieldEditKind const kind, QString const& key, std::uint32_t const cur, int const itemIdx = -1 ) {
            FieldEditSpec s;
            s.kind         = kind;
            s.fieldKey     = key;
            s.itemIndex    = itemIdx;
            s.currentValue = cur;
            return s;
        }

        FieldEditSpec MakeStringEdit( QString const& key, QString const& cur, int const itemIdx = -1 ) {
            FieldEditSpec s;
            s.kind         = FieldEditKind::String;
            s.fieldKey     = key;
            s.itemIndex    = itemIdx;
            s.currentValue = cur;
            return s;
        }

        FieldEditSpec MakeEnumEdit( QString const& key, std::uint32_t const cur, std::vector<std::pair<std::uint32_t, QString>> opts, int const itemIdx = -1 ) {
            FieldEditSpec s;
            s.kind         = FieldEditKind::Enum;
            s.fieldKey     = key;
            s.itemIndex    = itemIdx;
            s.currentValue = cur;
            s.enumOptions  = std::move( opts );
            return s;
        }

        FieldEditSpec MakeListRootSpec( QString const& listKey ) {
            FieldEditSpec s;
            s.isListRoot = true;
            s.listKey    = listKey;
            return s;
        }

        FieldEditSpec MakeListItemSpec( QString const& listKey, int const idx ) {
            FieldEditSpec s;
            s.isListItem = true;
            s.listKey    = listKey;
            s.itemIndex  = idx;
            return s;
        }

        DecodedField MakeNameRefField(
            QString const&         fieldName,
            OmfDocument const&     doc,
            int const              docIndex,
            int const              moduleIndex,
            Omf::NameIndex const   idx,
            DisplaySettings const& settings,
            QString const&         editKey   = { },
            int const              itemIndex = -1
        ) {
            DecodedField f;
            f.name = fieldName;
            if ( !editKey.isEmpty( ) ) {
                f.edit.kind         = FieldEditKind::NameIndexRef;
                f.edit.fieldKey     = editKey;
                f.edit.itemIndex    = itemIndex;
                f.edit.currentValue = static_cast<unsigned int>( idx.value );
            }
            if ( !idx.IsValid( ) ) {
                f.value = QStringLiteral( "#0 (none)" );
                return f;
            }
            f.linkTarget = doc.FindLnamesRecordForIndex( docIndex, moduleIndex, idx );
            if ( ( moduleIndex >= 0 ) && ( static_cast<std::size_t>( moduleIndex ) < doc.GetFile( ).GetModules( ).size( ) ) ) {
                if ( auto const resolved { doc.GetFile( ).GetModules( )[static_cast<std::size_t>( moduleIndex )].ResolveName( idx ) }; resolved.has_value( ) ) {
                    f.value  = QStringLiteral( "#%1 \"%2\"" ).arg( idx.value ).arg( DecodeToQString( *resolved, settings.codePage ) );
                    f.detail = QStringLiteral( "Jump -> LNAMES" );
                    return f;
                }
            }
            f.value  = QStringLiteral( "#%1 <unresolved>" ).arg( idx.value );
            f.detail = QStringLiteral( "Out-of-range LNAMES index" );
            return f;
        }

        DecodedField MakeSegmentRefField(
            QString const&          fieldName,
            OmfDocument const&      doc,
            int const               docIndex,
            int const               moduleIndex,
            Omf::SegmentIndex const idx,
            DisplaySettings const&  settings,
            QString const&          editKey   = { },
            int const               itemIndex = -1
        ) {
            DecodedField f;
            f.name = fieldName;
            if ( !editKey.isEmpty( ) ) {
                f.edit.kind         = FieldEditKind::SegmentIndexRef;
                f.edit.fieldKey     = editKey;
                f.edit.itemIndex    = itemIndex;
                f.edit.currentValue = static_cast<unsigned int>( idx.value );
            }
            if ( !idx.IsValid( ) ) {
                f.value = QStringLiteral( "#0 (none)" );
                return f;
            }
            f.linkTarget = doc.FindSegdefRecordForIndex( docIndex, moduleIndex, idx );
            if ( auto const resolved { doc.ResolveSegmentName( moduleIndex, idx ) }; resolved.has_value( ) ) {
                f.value  = QStringLiteral( "#%1 \"%2\"" ).arg( idx.value ).arg( DecodeToQString( *resolved, settings.codePage ) );
                f.detail = QStringLiteral( "Jump -> SEGDEF" );
                return f;
            }
            f.value  = QStringLiteral( "#%1 <unresolved>" ).arg( idx.value );
            f.detail = QStringLiteral( "Out-of-range SEGDEF index" );
            return f;
        }

        DecodedField MakeGroupRefField(
            QString const&         fieldName,
            OmfDocument const&     doc,
            int const              docIndex,
            int const              moduleIndex,
            Omf::GroupIndex const  idx,
            DisplaySettings const& settings,
            QString const&         editKey   = { },
            int const              itemIndex = -1
        ) {
            DecodedField f;
            f.name = fieldName;
            if ( !editKey.isEmpty( ) ) {
                f.edit.kind         = FieldEditKind::GroupIndexRef;
                f.edit.fieldKey     = editKey;
                f.edit.itemIndex    = itemIndex;
                f.edit.currentValue = static_cast<unsigned int>( idx.value );
            }
            if ( !idx.IsValid( ) ) {
                f.value = QStringLiteral( "#0 (none)" );
                return f;
            }
            f.linkTarget = doc.FindGrpdefRecordForIndex( docIndex, moduleIndex, idx );
            if ( auto const resolved { doc.ResolveGroupName( moduleIndex, idx ) }; resolved.has_value( ) ) {
                f.value  = QStringLiteral( "#%1 \"%2\"" ).arg( idx.value ).arg( DecodeToQString( *resolved, settings.codePage ) );
                f.detail = QStringLiteral( "Jump -> GRPDEF" );
                return f;
            }
            f.value  = QStringLiteral( "#%1 <unresolved>" ).arg( idx.value );
            f.detail = QStringLiteral( "Out-of-range GRPDEF index" );
            return f;
        }

        DecodedField MakeExternalRefField(
            QString const&           fieldName,
            OmfDocument const&       doc,
            int const                docIndex,
            int const                moduleIndex,
            Omf::ExternalIndex const idx,
            DisplaySettings const&   settings
        ) {
            DecodedField f;
            f.name = fieldName;
            if ( !idx.IsValid( ) ) {
                f.value = QStringLiteral( "#0 (none)" );
                return f;
            }
            f.linkTarget = doc.FindExtdefRecordForIndex( docIndex, moduleIndex, idx );
            if ( auto const resolved { doc.ResolveExternalName( moduleIndex, idx ) }; resolved.has_value( ) ) {
                f.value  = QStringLiteral( "#%1 %2" ).arg( idx.value ).arg( FormatSymbolForDisplay( *resolved, settings ) );
                f.detail = QStringLiteral( "Jump -> EXTDEF/COMDEF/CEXTDEF" );
                return f;
            }
            f.value  = QStringLiteral( "#%1 <unresolved>" ).arg( idx.value );
            f.detail = QStringLiteral( "Out-of-range external index" );
            return f;
        }

        DecodedField DecodeFixupTargetSpec(
            QString const&              label,
            Omf::FixupTargetSpec const& spec,
            OmfDocument const&          doc,
            int const                   docIndex,
            int const                   moduleIndex,
            DisplaySettings const&      settings
        ) {
            DecodedField root;
            root.name = label;

            DecodedField frameField;
            frameField.name = QStringLiteral( "Frame" );
            if ( spec.frameUsesThread ) {
                frameField.value = QStringLiteral( "Thread #%1" ).arg( spec.frameMethodOrThread & 0x03u );
            } else {
                switch ( spec.frameMethodOrThread ) {
                    case 0u:
                        frameField = MakeSegmentRefField( QStringLiteral( "Frame (F0 Segment)" ), doc, docIndex, moduleIndex, Omf::SegmentIndex { spec.frameDatum.value_or( 0u ) }, settings );
                        break;
                    case 1u:
                        frameField = MakeGroupRefField( QStringLiteral( "Frame (F1 Group)" ), doc, docIndex, moduleIndex, Omf::GroupIndex { spec.frameDatum.value_or( 0u ) }, settings );
                        break;
                    case 2u:
                        frameField = MakeExternalRefField( QStringLiteral( "Frame (F2 External)" ), doc, docIndex, moduleIndex, Omf::ExternalIndex { spec.frameDatum.value_or( 0u ) }, settings );
                        break;
                    case 3u:
                        frameField.value = QStringLiteral( "F3 Explicit Frame %1" ).arg( Hex16( spec.frameDatum.value_or( 0u ) ) );
                        break;
                    case 4u:
                        frameField.value = QStringLiteral( "F4 Location Segment" );
                        break;
                    case 5u:
                        frameField.value = QStringLiteral( "F5 Target Segment" );
                        break;
                    default:
                        frameField.value = QStringLiteral( "F%1" ).arg( spec.frameMethodOrThread );
                        break;
                }
            }
            root.children.push_back( std::move( frameField ) );

            DecodedField targetField;
            targetField.name = QStringLiteral( "Target" );
            if ( spec.targetUsesThread ) {
                targetField.value = QStringLiteral( "Thread #%1 (P=%2)" )
                    .arg( spec.targetMethodOrThread & 0x03u )
                    .arg( spec.targetDisplacement.has_value( ) ? 0 : 1 );
            } else {
                std::uint8_t const  baseMethod { static_cast<std::uint8_t>( spec.targetMethodOrThread & 0x03u ) };
                std::uint16_t const datum      { spec.targetDatum.value_or( 0u ) };
                switch ( baseMethod ) {
                    case 0u:
                        targetField = MakeSegmentRefField( QStringLiteral( "Target (Segment)" ), doc, docIndex, moduleIndex, Omf::SegmentIndex { datum }, settings );
                        break;
                    case 1u:
                        targetField = MakeGroupRefField( QStringLiteral( "Target (Group)" ), doc, docIndex, moduleIndex, Omf::GroupIndex { datum }, settings );
                        break;
                    case 2u:
                        targetField = MakeExternalRefField( QStringLiteral( "Target (External)" ), doc, docIndex, moduleIndex, Omf::ExternalIndex { datum }, settings );
                        break;
                    default:
                        targetField.value = QStringLiteral( "Explicit Frame %1" ).arg( Hex16( datum ) );
                        break;
                }
            }
            root.children.push_back( std::move( targetField ) );

            if ( spec.targetDisplacement.has_value( ) ) {
                root.children.push_back( DecodedField { QStringLiteral( "Target Displacement" ), Hex32( *spec.targetDisplacement ), QString::number( *spec.targetDisplacement ), std::nullopt, { }, { } } );
            }

            root.value = QStringLiteral( "%1 -> %2%3" )
                .arg( root.children[0].value, root.children[1].value )
                .arg( spec.targetDisplacement.has_value( ) ? QStringLiteral( " + %1" ).arg( Hex32( *spec.targetDisplacement ) ) : QString { } );
            return root;
        }

        DecodedField DecodeIteratedBlockField( Omf::OmfLidataRecord::IteratedDataBlock const& block, int const index ) {
            DecodedField f;
            f.name = QStringLiteral( "Block[%1]" ).arg( index );
            f.edit = MakeListItemSpec( QStringLiteral( "blocks" ), index );
            if ( std::holds_alternative<std::vector<std::byte>>( block.content ) ) {
                auto const& raw { std::get<std::vector<std::byte>>( block.content ) };
                f.value  = QStringLiteral( "Repeat %1 x %2 byte(s)" ).arg( block.repeatCount ).arg( raw.size( ) );
                QString preview;
                std::size_t const shown { std::min<std::size_t>( raw.size( ), 16u ) };
                for ( std::size_t i { }; i < shown; ++i ) {
                    if ( i > 0u ) { preview.append( QLatin1Char( ' ' ) ); }
                    preview.append( QStringLiteral( "%1" ).arg( static_cast<unsigned>( raw[i] ), 2, 16, QLatin1Char( '0' ) ).toUpper( ) );
                }
                if ( raw.size( ) > shown ) { preview.append( QStringLiteral( " ..." ) ); }
                f.detail = preview;
            } else {
                auto const& nested { std::get<std::vector<Omf::OmfLidataRecord::IteratedDataBlock>>( block.content ) };
                f.value = QStringLiteral( "Repeat %1 x %2 nested block(s)" ).arg( block.repeatCount ).arg( nested.size( ) );
                for ( std::size_t i { }, limit { nested.size( ) }; i < limit; ++i ) {
                    f.children.push_back( DecodeIteratedBlockField( nested[i], static_cast<int>( i ) ) );
                }
            }
            return f;
        }

        QString PrintablePreview( std::span<std::byte const> const data, Omf::CodePage const cp ) {
            std::size_t const len { std::min<std::size_t>( data.size( ), 128u ) };
            std::string       raw;
            raw.reserve( len );
            for ( std::size_t i { }; i < len; ++i ) {
                unsigned char const b { static_cast<unsigned char>( data[i] ) };
                raw.push_back( ( ( b >= 0x20u ) && ( b != 0x7Fu ) ) ? static_cast<char>( b ) : '.' );
            }
            QString text { DecodeToQString( raw, cp ) };
            if ( data.size( ) > len ) { text.append( QStringLiteral( "..." ) ); }
            return text;
        }

        std::optional<std::string> EncodeValidatedOmfString(
            QString const&      text,
            Omf::CodePage const cp,
            bool const          enforce255Limit,
            QString* const      outError
        ) {
            QByteArray const utf8 { text.toUtf8( ) };
            auto encoded { Omf::EncodeOmfStringUtf8( std::string_view( utf8.constData( ), static_cast<std::size_t>( utf8.size( ) ) ), cp ) };
            if ( !encoded.has_value( ) ) {
                if ( outError != nullptr ) {
                    *outError = QStringLiteral( "Text contains characters that cannot be represented in code page %1." )
                        .arg( QString::fromStdString( Omf::ToString( cp ) ) );
                }
                return std::nullopt;
            }
            if ( enforce255Limit && ( encoded->size( ) > 255u ) ) {
                if ( outError != nullptr ) {
                    *outError = QStringLiteral( "OMF string length (%1 bytes) exceeds the 255-byte maximum." ).arg( encoded->size( ) );
                }
                return std::nullopt;
            }
            return encoded;
        }

        template <typename T>
        bool MoveVectorItem( std::vector<T>& vec, int const fromIdx, int const toIdx ) {
            if ( ( fromIdx < 0 ) || ( toIdx < 0 ) ||
                 ( static_cast<std::size_t>( fromIdx ) >= vec.size( ) ) ||
                 ( static_cast<std::size_t>( toIdx ) >= vec.size( ) ) ||
                 ( fromIdx == toIdx ) )
            {
                return false;
            }
            if ( fromIdx < toIdx ) {
                std::rotate( vec.begin( ) + fromIdx, vec.begin( ) + fromIdx + 1, vec.begin( ) + toIdx + 1 );
            } else {
                std::rotate( vec.begin( ) + toIdx, vec.begin( ) + fromIdx, vec.begin( ) + fromIdx + 1 );
            }
            return true;
        }

    } // anonymous namespace

    //=========================================================================
    // RecordSchema::DecodeRecord (all 41 record classes + typed FieldEditSpecs)
    //=========================================================================

    DecodedRecord RecordSchema::DecodeRecord(
        OmfDocument const&     document,
        RecordLocation const&  location,
        DisplaySettings const& settings
    ) {
        DecodedRecord out;
        Omf::OmfRecord const* const rec { document.GetRecordAt( location ) };
        if ( rec == nullptr ) {
            out.title = QStringLiteral( "No Record Selected" );
            return out;
        }

        Omf::RecordType const  type    { rec->GetRecordType( ) };
        std::string_view const nameSv  { GetRecordTypeName( type ) };
        QString const          typeStr { QString::fromLatin1( nameSv.data( ), static_cast<qsizetype>( nameSv.size( ) ) ) };

        out.opcode           = static_cast<std::uint8_t>( type );
        out.fileOffset       = document.ComputeRecordOffset( location );
        out.payloadSize      = rec->GetRawPayload( ).size( );
        out.totalSize        = out.payloadSize + 4u;
        out.originalChecksum = rec->GetOriginalChecksum( );
        out.computedChecksum = rec->ComputeChecksum( );
        out.isMsLibRecord    = ( type == Omf::RecordType::MsLibHeader ) || ( type == Omf::RecordType::MsLibEnd );
        out.checksumValid    = out.isMsLibRecord || rec->HasValidChecksum( );
        out.isDirty          = rec->IsDirty( );
        out.title            = QStringLiteral( "%1 (%2)%3" )
            .arg( typeStr, Hex8( out.opcode ), rec->Is32Bit( ) ? QStringLiteral( " [32-bit]" ) : QString { } );
        out.subtitle         = QStringLiteral( "Offset %1 | Payload %2 B | Total %3 B | Chksum %4%5" )
            .arg( Hex32( static_cast<std::uint32_t>( out.fileOffset ) ) )
            .arg( out.payloadSize )
            .arg( out.totalSize )
            .arg( Hex8( out.originalChecksum ) )
            .arg( out.isMsLibRecord
                ? QStringLiteral( " (pad)" )
                : ( out.originalChecksum == 0u
                    ? QStringLiteral( " (unchecked)" )
                    : ( out.checksumValid
                        ? QStringLiteral( " (OK)" )
                        : QStringLiteral( " (BAD, expected %1)" ).arg( Hex8( out.computedChecksum ) ) ) ) );

        int const d { location.documentIndex };
        int const m { location.moduleIndex   };

        if ( auto const* r { rec->As<Omf::OmfHeaderRecord>( ) }; r ) {
            QString const modName { DecodeToQString( r->GetModuleName( ), settings.codePage ) };
            out.fields.push_back( DecodedField { QStringLiteral( "Library Header (LHEADR)" ), BoolStr( r->IsLibraryHeader( ) ), { }, std::nullopt, { }, MakeBoolEdit( QStringLiteral( "isLibraryHeader" ), r->IsLibraryHeader( ) ) } );
            out.fields.push_back( DecodedField { QStringLiteral( "Module Name" ), modName, QStringLiteral( "%1 byte(s)" ).arg( r->GetModuleName( ).size( ) ), std::nullopt, { }, MakeStringEdit( QStringLiteral( "moduleName" ), modName ) } );
            return out;
        }
        if ( auto const* r { rec->As<Omf::OmfComentRecord>( ) }; r ) {
            out.fields.push_back( DecodedField { QStringLiteral( "No Purge (NP)" ), BoolStr( r->IsNoPurge( ) ), { }, std::nullopt, { }, MakeBoolEdit( QStringLiteral( "noPurge" ), r->IsNoPurge( ) ) } );
            out.fields.push_back( DecodedField { QStringLiteral( "No List (NL)" ),  BoolStr( r->IsNoList( ) ),  { }, std::nullopt, { }, MakeBoolEdit( QStringLiteral( "noList" ),  r->IsNoList( )  ) } );
            out.fields.push_back( DecodedField { QStringLiteral( "Comment Class" ), QStringLiteral( "%1 — %2" ).arg( Hex8( r->GetCommentClass( ) ), CommentClassName( r->GetCommentClass( ) ) ), { }, std::nullopt, { }, MakeUIntEdit( FieldEditKind::UInt8, QStringLiteral( "commentClass" ), r->GetCommentClass( ) ) } );
            out.fields.push_back( DecodedField { QStringLiteral( "Comment Data" ),  PrintablePreview( r->GetCommentData( ), settings.codePage ), QStringLiteral( "%1 byte(s)" ).arg( r->GetCommentData( ).size( ) ), std::nullopt, { }, { } } );
            return out;
        }
        if ( auto const* r { rec->As<Omf::OmfModendRecord>( ) }; r ) {
            out.fields.push_back( DecodedField { QStringLiteral( "32-Bit Record" ), BoolStr( r->Is32Bit( ) ),      { }, std::nullopt, { }, MakeBoolEdit( QStringLiteral( "is32Bit" ),      r->Is32Bit( )      ) } );
            out.fields.push_back( DecodedField { QStringLiteral( "Main Module" ),   BoolStr( r->IsMainModule( ) ), { }, std::nullopt, { }, MakeBoolEdit( QStringLiteral( "isMainModule" ), r->IsMainModule( ) ) } );
            out.fields.push_back( DecodedField { QStringLiteral( "Has Start Address" ), BoolStr( r->HasStartAddress( ) ), { }, std::nullopt, { }, { } } );
            if ( std::holds_alternative<Omf::FixupTargetSpec>( r->GetStartAddress( ) ) ) {
                out.fields.push_back( DecodeFixupTargetSpec( QStringLiteral( "Start Address (Relocatable)" ), std::get<Omf::FixupTargetSpec>( r->GetStartAddress( ) ), document, d, m, settings ) );
            } else if ( std::holds_alternative<Omf::OmfModendRecord::AbsoluteStartAddress>( r->GetStartAddress( ) ) ) {
                auto const& abs { std::get<Omf::OmfModendRecord::AbsoluteStartAddress>( r->GetStartAddress( ) ) };
                out.fields.push_back( DecodedField { QStringLiteral( "Start Frame" ),  Hex16( abs.frameNumber ), { }, std::nullopt, { }, MakeUIntEdit( FieldEditKind::UInt16, QStringLiteral( "startFrame" ),  abs.frameNumber ) } );
                out.fields.push_back( DecodedField { QStringLiteral( "Start Offset" ), Hex32( abs.offset ),      { }, std::nullopt, { }, MakeUIntEdit( FieldEditKind::UInt32, QStringLiteral( "startOffset" ), abs.offset      ) } );
            }
            return out;
        }
        if ( auto const* r { rec->As<Omf::OmfLnamesRecord>( ) }; r ) {
            out.fields.push_back( DecodedField { QStringLiteral( "Local Names (LLNAMES)" ), BoolStr( r->IsLocal( ) ), { }, std::nullopt, { }, MakeBoolEdit( QStringLiteral( "isLocal" ), r->IsLocal( ) ) } );
            std::size_t baseIdx { 1u };
            if ( ( m >= 0 ) && ( static_cast<std::size_t>( m ) < document.GetFile( ).GetModules( ).size( ) ) ) {
                auto const recs { document.GetFile( ).GetModules( )[static_cast<std::size_t>( m )].GetRecords( ) };
                for ( int idx { }; idx < location.recordIndex; ++idx ) {
                    if ( auto const* prev { recs[static_cast<std::size_t>( idx )]->As<Omf::OmfLnamesRecord>( ) }; prev ) {
                        baseIdx += prev->GetNames( ).size( );
                    }
                }
            }
            DecodedField listField { QStringLiteral( "Logical Names" ), QStringLiteral( "%1 name(s)" ).arg( r->GetNames( ).size( ) ), { }, std::nullopt, { }, MakeListRootSpec( QStringLiteral( "names" ) ) };
            auto const& names { r->GetNames( ) };
            for ( std::size_t i { }, limit { names.size( ) }; i < limit; ++i ) {
                QString const dec { DecodeToQString( names[i], settings.codePage ) };
                FieldEditSpec edit { MakeStringEdit( QStringLiteral( "name" ), dec, static_cast<int>( i ) ) };
                edit.isListItem = true;
                edit.listKey    = QStringLiteral( "names" );
                listField.children.push_back( DecodedField {
                    QStringLiteral( "#%1" ).arg( baseIdx + i ),
                    dec,
                    QStringLiteral( "%1 B" ).arg( names[i].size( ) ),
                    std::nullopt,
                    { },
                    std::move( edit )
                } );
            }
            out.fields.push_back( std::move( listField ) );
            return out;
        }
        if ( auto const* r { rec->As<Omf::OmfSegdefRecord>( ) }; r ) {
            out.fields.push_back( DecodedField { QStringLiteral( "32-Bit Record" ),    BoolStr( r->Is32Bit( ) ),                   { }, std::nullopt, { }, MakeBoolEdit( QStringLiteral( "is32Bit" ),     r->Is32Bit( )     ) } );
            out.fields.push_back( DecodedField { QStringLiteral( "Alignment (A)" ),    AlignmentName( r->GetAlignment( ) ),        { }, std::nullopt, { }, MakeEnumEdit( QStringLiteral( "alignment" ),   static_cast<std::uint32_t>( r->GetAlignment( ) ),   AlignmentOptions( )   ) } );
            out.fields.push_back( DecodedField { QStringLiteral( "Combination (C)" ),  CombinationName( r->GetCombination( ) ),    { }, std::nullopt, { }, MakeEnumEdit( QStringLiteral( "combination" ), static_cast<std::uint32_t>( r->GetCombination( ) ), CombinationOptions( ) ) } );
            out.fields.push_back( DecodedField { QStringLiteral( "Big / MaxLen (B)" ), BoolStr( r->IsMaxLength( ) ),               { }, std::nullopt, { }, MakeBoolEdit( QStringLiteral( "isBig" ),       r->IsMaxLength( ) ) } );
            out.fields.push_back( DecodedField { QStringLiteral( "Use32 (P)" ),        BoolStr( r->IsUse32( ) ),                   { }, std::nullopt, { }, MakeBoolEdit( QStringLiteral( "isUse32" ),     r->IsUse32( )     ) } );
            if ( r->GetAlignment( ) == Omf::OmfSegdefRecord::Alignment::Absolute ) {
                std::uint16_t const frame { r->GetAbsoluteFrame( ).value_or( 0u ) };
                std::uint8_t const  off   { r->GetAbsoluteOffset( ).value_or( 0u ) };
                out.fields.push_back( DecodedField { QStringLiteral( "Absolute Frame" ),  Hex16( frame ), { }, std::nullopt, { }, MakeUIntEdit( FieldEditKind::UInt16, QStringLiteral( "absFrame" ),  frame ) } );
                out.fields.push_back( DecodedField { QStringLiteral( "Absolute Offset" ), Hex8( off ),    { }, std::nullopt, { }, MakeUIntEdit( FieldEditKind::UInt8,  QStringLiteral( "absOffset" ), off   ) } );
            }
            out.fields.push_back( DecodedField { QStringLiteral( "Segment Length" ), QStringLiteral( "%1 (%2 bytes)" ).arg( Hex32( r->GetSegmentLength( ) ) ).arg( r->GetSegmentLength( ) ), { }, std::nullopt, { }, MakeUIntEdit( FieldEditKind::UInt32, QStringLiteral( "segmentLength" ), r->GetSegmentLength( ) ) } );
            out.fields.push_back( MakeNameRefField( QStringLiteral( "Segment Name" ), document, d, m, r->GetSegmentNameIndex( ), settings, QStringLiteral( "segmentNameIndex" ) ) );
            out.fields.push_back( MakeNameRefField( QStringLiteral( "Class Name" ),   document, d, m, r->GetClassNameIndex( ),   settings, QStringLiteral( "classNameIndex" )   ) );
            out.fields.push_back( MakeNameRefField( QStringLiteral( "Overlay Name" ), document, d, m, r->GetOverlayNameIndex( ), settings, QStringLiteral( "overlayNameIndex" ) ) );
            return out;
        }
        if ( auto const* r { rec->As<Omf::OmfGrpdefRecord>( ) }; r ) {
            out.fields.push_back( MakeNameRefField( QStringLiteral( "Group Name" ), document, d, m, r->GetGroupNameIndex( ), settings, QStringLiteral( "groupNameIndex" ) ) );
            DecodedField comps { QStringLiteral( "Components" ), QStringLiteral( "%1 item(s)" ).arg( r->GetComponents( ).size( ) ), { }, std::nullopt, { }, MakeListRootSpec( QStringLiteral( "components" ) ) };
            auto const& items { r->GetComponents( ) };
            for ( std::size_t i { }, limit { items.size( ) }; i < limit; ++i ) {
                DecodedField item {
                    ( items[i].descriptor == 0xFFu )
                        ? MakeSegmentRefField( QStringLiteral( "[%1] Segment" ).arg( i ), document, d, m, items[i].segmentIndex, settings, QStringLiteral( "componentSegment" ), static_cast<int>( i ) )
                        : DecodedField { QStringLiteral( "[%1] Descriptor %2" ).arg( i ).arg( Hex8( items[i].descriptor ) ), QStringLiteral( "Index #%1" ).arg( items[i].segmentIndex.value ), { }, std::nullopt, { }, MakeUIntEdit( FieldEditKind::UInt16, QStringLiteral( "componentSegment" ), items[i].segmentIndex.value, static_cast<int>( i ) ) }
                };
                item.edit.isListItem = true;
                item.edit.listKey    = QStringLiteral( "components" );
                comps.children.push_back( std::move( item ) );
            }
            out.fields.push_back( std::move( comps ) );
            return out;
        }
        if ( auto const* r { rec->As<Omf::OmfPubdefRecord>( ) }; r ) {
            out.fields.push_back( DecodedField { QStringLiteral( "Local (LPUBDEF)" ), BoolStr( r->IsLocal( ) ), { }, std::nullopt, { }, MakeBoolEdit( QStringLiteral( "isLocal" ), r->IsLocal( ) ) } );
            out.fields.push_back( DecodedField { QStringLiteral( "32-Bit Record" ),   BoolStr( r->Is32Bit( ) ), { }, std::nullopt, { }, MakeBoolEdit( QStringLiteral( "is32Bit" ), r->Is32Bit( ) ) } );
            out.fields.push_back( MakeGroupRefField(   QStringLiteral( "Base Group" ),   document, d, m, r->GetBaseGroup( ),   settings, QStringLiteral( "baseGroup" )   ) );
            out.fields.push_back( MakeSegmentRefField( QStringLiteral( "Base Segment" ), document, d, m, r->GetBaseSegment( ), settings, QStringLiteral( "baseSegment" ) ) );
            if ( r->GetBaseFrame( ).has_value( ) || ( !r->GetBaseGroup( ).IsValid( ) && !r->GetBaseSegment( ).IsValid( ) ) ) {
                std::uint16_t const frame { r->GetBaseFrame( ).value_or( 0u ) };
                out.fields.push_back( DecodedField { QStringLiteral( "Base Frame" ), Hex16( frame ), { }, std::nullopt, { }, MakeUIntEdit( FieldEditKind::UInt16, QStringLiteral( "baseFrame" ), frame ) } );
            }
            DecodedField listField { QStringLiteral( "Symbols" ), QStringLiteral( "%1 symbol(s)" ).arg( r->GetSymbols( ).size( ) ), { }, std::nullopt, { }, MakeListRootSpec( QStringLiteral( "symbols" ) ) };
            for ( std::size_t i { }, limit { r->GetSymbols( ).size( ) }; i < limit; ++i ) {
                auto const&   sym  { r->GetSymbols( )[i] };
                QString const disp { FormatSymbolForDisplay( sym.name, settings ) };
                QString const raw  { DecodeToQString( sym.name, settings.codePage ) };
                DecodedField  symNode {
                    QStringLiteral( "[%1] %2" ).arg( i ).arg( disp ),
                    QStringLiteral( "Offset %1 | Type #%2" ).arg( Hex32( sym.offset ) ).arg( sym.typeIndex.value ),
                    ( disp != raw ) ? QStringLiteral( "Raw: %1" ).arg( raw ) : QString { },
                    std::nullopt,
                    { },
                    MakeListItemSpec( QStringLiteral( "symbols" ), static_cast<int>( i ) )
                };
                symNode.children.push_back( DecodedField { QStringLiteral( "Name" ),       raw,                     { }, std::nullopt, { }, MakeStringEdit( QStringLiteral( "symName" ),   raw, static_cast<int>( i ) ) } );
                symNode.children.push_back( DecodedField { QStringLiteral( "Offset" ),     Hex32( sym.offset ),     QString::number( sym.offset ), std::nullopt, { }, MakeUIntEdit( FieldEditKind::UInt32, QStringLiteral( "symOffset" ), sym.offset, static_cast<int>( i ) ) } );
                symNode.children.push_back( DecodedField { QStringLiteral( "Type Index" ), QString::number( sym.typeIndex.value ), { }, std::nullopt, { }, MakeUIntEdit( FieldEditKind::UInt16, QStringLiteral( "symType" ), sym.typeIndex.value, static_cast<int>( i ) ) } );
                listField.children.push_back( std::move( symNode ) );
            }
            out.fields.push_back( std::move( listField ) );
            return out;
        }
        if ( auto const* r { rec->As<Omf::OmfExtdefRecord>( ) }; r ) {
            out.fields.push_back( DecodedField { QStringLiteral( "Local (LEXTDEF)" ), BoolStr( r->IsLocal( ) ), { }, std::nullopt, { }, MakeBoolEdit( QStringLiteral( "isLocal" ), r->IsLocal( ) ) } );
            DecodedField listField { QStringLiteral( "Externals" ), QStringLiteral( "%1 symbol(s)" ).arg( r->GetSymbols( ).size( ) ), { }, std::nullopt, { }, MakeListRootSpec( QStringLiteral( "symbols" ) ) };
            for ( std::size_t i { }, limit { r->GetSymbols( ).size( ) }; i < limit; ++i ) {
                auto const&   sym  { r->GetSymbols( )[i] };
                QString const disp { FormatSymbolForDisplay( sym.name, settings ) };
                QString const raw  { DecodeToQString( sym.name, settings.codePage ) };
                DecodedField  symNode {
                    QStringLiteral( "[%1] %2" ).arg( i ).arg( disp ),
                    QStringLiteral( "Type #%1" ).arg( sym.typeIndex.value ),
                    ( disp != raw ) ? QStringLiteral( "Raw: %1" ).arg( raw ) : QString { },
                    std::nullopt,
                    { },
                    MakeListItemSpec( QStringLiteral( "symbols" ), static_cast<int>( i ) )
                };
                symNode.children.push_back( DecodedField { QStringLiteral( "Name" ),       raw, { }, std::nullopt, { }, MakeStringEdit( QStringLiteral( "symName" ), raw, static_cast<int>( i ) ) } );
                symNode.children.push_back( DecodedField { QStringLiteral( "Type Index" ), QString::number( sym.typeIndex.value ), { }, std::nullopt, { }, MakeUIntEdit( FieldEditKind::UInt16, QStringLiteral( "symType" ), sym.typeIndex.value, static_cast<int>( i ) ) } );
                listField.children.push_back( std::move( symNode ) );
            }
            out.fields.push_back( std::move( listField ) );
            return out;
        }
        if ( auto const* r { rec->As<Omf::OmfCextdefRecord>( ) }; r ) {
            DecodedField listField { QStringLiteral( "COMDAT Externals" ), QStringLiteral( "%1 symbol(s)" ).arg( r->GetExternals( ).size( ) ), { }, std::nullopt, { }, MakeListRootSpec( QStringLiteral( "externals" ) ) };
            for ( std::size_t i { }, limit { r->GetExternals( ).size( ) }; i < limit; ++i ) {
                auto const& ext { r->GetExternals( )[i] };
                DecodedField item { MakeNameRefField( QStringLiteral( "[%1] Logical Name" ).arg( i ), document, d, m, ext.logicalNameIndex, settings, QStringLiteral( "extNameIndex" ), static_cast<int>( i ) ) };
                item.edit.isListItem = true;
                item.edit.listKey    = QStringLiteral( "externals" );
                item.detail = QStringLiteral( "Type #%1" ).arg( ext.typeIndex.value );
                item.children.push_back( DecodedField { QStringLiteral( "Type Index" ), QString::number( ext.typeIndex.value ), { }, std::nullopt, { }, MakeUIntEdit( FieldEditKind::UInt16, QStringLiteral( "extType" ), ext.typeIndex.value, static_cast<int>( i ) ) } );
                listField.children.push_back( std::move( item ) );
            }
            out.fields.push_back( std::move( listField ) );
            return out;
        }
        if ( auto const* r { rec->As<Omf::OmfComdefRecord>( ) }; r ) {
            out.fields.push_back( DecodedField { QStringLiteral( "Local (LCOMDEF)" ), BoolStr( r->IsLocal( ) ), { }, std::nullopt, { }, MakeBoolEdit( QStringLiteral( "isLocal" ), r->IsLocal( ) ) } );
            DecodedField listField { QStringLiteral( "Communal Symbols" ), QStringLiteral( "%1 symbol(s)" ).arg( r->GetSymbols( ).size( ) ), { }, std::nullopt, { }, MakeListRootSpec( QStringLiteral( "symbols" ) ) };
            for ( std::size_t i { }, limit { r->GetSymbols( ).size( ) }; i < limit; ++i ) {
                auto const&   sym { r->GetSymbols( )[i] };
                QString const raw { DecodeToQString( sym.name, settings.codePage ) };
                QString const kind {
                    ( sym.dataSegmentType == 0x61u ) ? QStringLiteral( "FAR (%1 x %2 B)" ).arg( sym.elementCount ).arg( sym.elementSize )
                    : ( ( sym.dataSegmentType == 0x62u ) ? QStringLiteral( "NEAR (%1 B)" ).arg( sym.elementCount )
                        : QStringLiteral( "Type %1 (%2 B)" ).arg( Hex8( sym.dataSegmentType ) ).arg( sym.elementCount ) )
                };
                DecodedField symNode {
                    QStringLiteral( "[%1] %2" ).arg( i ).arg( FormatSymbolForDisplay( sym.name, settings ) ),
                    kind,
                    QStringLiteral( "Type #%1" ).arg( sym.typeIndex.value ),
                    std::nullopt,
                    { },
                    MakeListItemSpec( QStringLiteral( "symbols" ), static_cast<int>( i ) )
                };
                symNode.children.push_back( DecodedField { QStringLiteral( "Name" ),          raw, { }, std::nullopt, { }, MakeStringEdit( QStringLiteral( "symName" ), raw, static_cast<int>( i ) ) } );
                symNode.children.push_back( DecodedField { QStringLiteral( "Data Seg Type" ), Hex8( sym.dataSegmentType ), QStringLiteral( "0x61=FAR, 0x62=NEAR" ), std::nullopt, { }, MakeUIntEdit( FieldEditKind::UInt8, QStringLiteral( "symDataType" ), sym.dataSegmentType, static_cast<int>( i ) ) } );
                symNode.children.push_back( DecodedField { QStringLiteral( "Count / Size" ),  QString::number( sym.elementCount ), { }, std::nullopt, { }, MakeUIntEdit( FieldEditKind::UInt32, QStringLiteral( "symElemCount" ), sym.elementCount, static_cast<int>( i ) ) } );
                symNode.children.push_back( DecodedField { QStringLiteral( "Element Size" ),  QString::number( sym.elementSize ),  { }, std::nullopt, { }, MakeUIntEdit( FieldEditKind::UInt32, QStringLiteral( "symElemSize" ),  sym.elementSize,  static_cast<int>( i ) ) } );
                symNode.children.push_back( DecodedField { QStringLiteral( "Type Index" ),    QString::number( sym.typeIndex.value ), { }, std::nullopt, { }, MakeUIntEdit( FieldEditKind::UInt16, QStringLiteral( "symType" ), sym.typeIndex.value, static_cast<int>( i ) ) } );
                listField.children.push_back( std::move( symNode ) );
            }
            out.fields.push_back( std::move( listField ) );
            return out;
        }
        if ( auto const* r { rec->As<Omf::OmfLedataRecord>( ) }; r ) {
            out.fields.push_back( DecodedField { QStringLiteral( "32-Bit Record" ), BoolStr( r->Is32Bit( ) ), { }, std::nullopt, { }, MakeBoolEdit( QStringLiteral( "is32Bit" ), r->Is32Bit( ) ) } );
            out.fields.push_back( MakeSegmentRefField( QStringLiteral( "Segment" ), document, d, m, r->GetSegmentIndex( ), settings, QStringLiteral( "segmentIndex" ) ) );
            out.fields.push_back( DecodedField { QStringLiteral( "Enumerated Data Offset" ), Hex32( r->GetDataOffset( ) ), QString::number( r->GetDataOffset( ) ), std::nullopt, { }, MakeUIntEdit( FieldEditKind::UInt32, QStringLiteral( "dataOffset" ), r->GetDataOffset( ) ) } );
            out.fields.push_back( DecodedField { QStringLiteral( "Data Length" ), QStringLiteral( "%1 byte(s)" ).arg( r->GetData( ).size( ) ), QStringLiteral( "Edit bytes in Hex View dock" ), std::nullopt, { }, { } } );
            return out;
        }
        if ( auto const* r { rec->As<Omf::OmfLidataRecord>( ) }; r ) {
            out.fields.push_back( DecodedField { QStringLiteral( "32-Bit Record" ), BoolStr( r->Is32Bit( ) ), { }, std::nullopt, { }, MakeBoolEdit( QStringLiteral( "is32Bit" ), r->Is32Bit( ) ) } );
            out.fields.push_back( MakeSegmentRefField( QStringLiteral( "Segment" ), document, d, m, r->GetSegmentIndex( ), settings, QStringLiteral( "segmentIndex" ) ) );
            out.fields.push_back( DecodedField { QStringLiteral( "Iterated Data Offset" ), Hex32( r->GetDataOffset( ) ), QString::number( r->GetDataOffset( ) ), std::nullopt, { }, MakeUIntEdit( FieldEditKind::UInt32, QStringLiteral( "dataOffset" ), r->GetDataOffset( ) ) } );
            DecodedField blocksField { QStringLiteral( "Iterated Data Blocks" ), QStringLiteral( "%1 root block(s)" ).arg( r->GetBlocks( ).size( ) ), { }, std::nullopt, { }, MakeListRootSpec( QStringLiteral( "blocks" ) ) };
            for ( std::size_t i { }, limit { r->GetBlocks( ).size( ) }; i < limit; ++i ) {
                blocksField.children.push_back( DecodeIteratedBlockField( r->GetBlocks( )[i], static_cast<int>( i ) ) );
            }
            out.fields.push_back( std::move( blocksField ) );
            return out;
        }
        if ( auto const* r { rec->As<Omf::OmfFixuppRecord>( ) }; r ) {
            out.fields.push_back( DecodedField { QStringLiteral( "32-Bit Record" ), BoolStr( r->Is32Bit( ) ), { }, std::nullopt, { }, MakeBoolEdit( QStringLiteral( "is32Bit" ), r->Is32Bit( ) ) } );
            DecodedField listField { QStringLiteral( "Subrecords" ), QStringLiteral( "%1 item(s)" ).arg( r->GetSubrecords( ).size( ) ), { }, std::nullopt, { }, MakeListRootSpec( QStringLiteral( "subrecords" ) ) };
            auto const& subs { r->GetSubrecords( ) };
            for ( std::size_t i { }, limit { subs.size( ) }; i < limit; ++i ) {
                if ( std::holds_alternative<Omf::OmfFixuppRecord::ThreadSubrecord>( subs[i] ) ) {
                    auto const& ts { std::get<Omf::OmfFixuppRecord::ThreadSubrecord>( subs[i] ) };
                    DecodedField tf {
                        QStringLiteral( "[%1] THREAD (%2 #%3)" ).arg( i ).arg( ts.isFrameThread ? QStringLiteral( "Frame" ) : QStringLiteral( "Target" ) ).arg( ts.threadNumber ),
                        QStringLiteral( "Method %1%2 | Index #%3" ).arg( ts.isFrameThread ? QLatin1Char( 'F' ) : QLatin1Char( 'T' ) ).arg( ts.method ).arg( ts.index ),
                        { },
                        std::nullopt,
                        { },
                        MakeListItemSpec( QStringLiteral( "subrecords" ), static_cast<int>( i ) )
                    };
                    tf.children.push_back( DecodedField { QStringLiteral( "Is Frame Thread" ), BoolStr( ts.isFrameThread ), { }, std::nullopt, { }, MakeBoolEdit( QStringLiteral( "subIsFrame" ), ts.isFrameThread, static_cast<int>( i ) ) } );
                    tf.children.push_back( DecodedField { QStringLiteral( "Thread Number" ),   QString::number( ts.threadNumber ), QStringLiteral( "0..3" ), std::nullopt, { }, MakeUIntEdit( FieldEditKind::UInt8, QStringLiteral( "subThreadNum" ), ts.threadNumber, static_cast<int>( i ) ) } );
                    tf.children.push_back( DecodedField { QStringLiteral( "Method" ),          QString::number( ts.method ), { }, std::nullopt, { }, MakeUIntEdit( FieldEditKind::UInt8, QStringLiteral( "subMethod" ), ts.method, static_cast<int>( i ) ) } );
                    tf.children.push_back( DecodedField { QStringLiteral( "Index" ),           QString::number( ts.index ),  { }, std::nullopt, { }, MakeUIntEdit( FieldEditKind::UInt16, QStringLiteral( "subIndex" ), ts.index, static_cast<int>( i ) ) } );
                    listField.children.push_back( std::move( tf ) );
                } else {
                    auto const& fs { std::get<Omf::OmfFixuppRecord::FixupSubrecord>( subs[i] ) };
                    DecodedField ff { DecodeFixupTargetSpec(
                        QStringLiteral( "[%1] FIXUP @+0x%2" ).arg( i ).arg( fs.dataRecordOffset, 3, 16, QLatin1Char( '0' ) ).toUpper( ),
                        fs.target, document, d, m, settings
                    ) };
                    ff.edit   = MakeListItemSpec( QStringLiteral( "subrecords" ), static_cast<int>( i ) );
                    ff.detail = QStringLiteral( "%1 | %2" ).arg( fs.isSegmentRelative ? QStringLiteral( "Seg-Rel" ) : QStringLiteral( "Self-Rel" ), FixupLocationName( fs.location ) );
                    ff.children.insert( ff.children.begin( ), DecodedField { QStringLiteral( "Data Offset" ), Hex16( fs.dataRecordOffset ), QStringLiteral( "0..1023" ), std::nullopt, { }, MakeUIntEdit( FieldEditKind::UInt16, QStringLiteral( "fixOffset" ), fs.dataRecordOffset, static_cast<int>( i ) ) } );
                    ff.children.insert( ff.children.begin( ), DecodedField { QStringLiteral( "Location" ), FixupLocationName( fs.location ), { }, std::nullopt, { }, MakeEnumEdit( QStringLiteral( "fixLocation" ), static_cast<std::uint32_t>( fs.location ), FixupLocationOptions( ), static_cast<int>( i ) ) } );
                    ff.children.insert( ff.children.begin( ), DecodedField { QStringLiteral( "Segment-Relative" ), BoolStr( fs.isSegmentRelative ), { }, std::nullopt, { }, MakeBoolEdit( QStringLiteral( "fixSegRel" ), fs.isSegmentRelative, static_cast<int>( i ) ) } );
                    listField.children.push_back( std::move( ff ) );
                }
            }
            out.fields.push_back( std::move( listField ) );
            return out;
        }
        if ( auto const* r { rec->As<Omf::OmfComdatRecord>( ) }; r ) {
            out.fields.push_back( DecodedField { QStringLiteral( "32-Bit Record" ), BoolStr( r->Is32Bit( ) ), { }, std::nullopt, { }, MakeBoolEdit( QStringLiteral( "is32Bit" ), r->Is32Bit( ) ) } );
            out.fields.push_back( MakeNameRefField( QStringLiteral( "Public Name" ), document, d, m, r->GetPublicNameIndex( ), settings, QStringLiteral( "publicNameIndex" ) ) );
            out.fields.push_back( DecodedField {
                QStringLiteral( "Flags" ),
                Hex8( r->GetFlags( ) ),
                QStringLiteral( "Cont=%1, Iter=%2, Local=%3, Code=%4" )
                    .arg( BoolStr( r->IsContinuation( ) ), BoolStr( r->IsIteratedData( ) ), BoolStr( r->IsLocalSymbol( ) ), BoolStr( r->IsCodeSegmentData( ) ) ),
                std::nullopt,
                { },
                MakeUIntEdit( FieldEditKind::UInt8, QStringLiteral( "flags" ), r->GetFlags( ) )
            } );
            out.fields.push_back( DecodedField { QStringLiteral( "Selection Criteria" ), QString::number( static_cast<unsigned>( r->GetSelectionCriteria( ) ) ), { }, std::nullopt, { }, MakeEnumEdit( QStringLiteral( "selectionCriteria" ), static_cast<std::uint32_t>( r->GetSelectionCriteria( ) ), SelectionCriteriaOptions( ) ) } );
            out.fields.push_back( DecodedField { QStringLiteral( "Allocation Type" ),    QString::number( static_cast<unsigned>( r->GetAllocationType( ) ) ),    { }, std::nullopt, { }, MakeEnumEdit( QStringLiteral( "allocationType" ),    static_cast<std::uint32_t>( r->GetAllocationType( ) ),    AllocationTypeOptions( )    ) } );
            out.fields.push_back( DecodedField { QStringLiteral( "Alignment" ),          AlignmentName( r->GetAlignment( ) ), { }, std::nullopt, { }, MakeEnumEdit( QStringLiteral( "alignment" ), static_cast<std::uint32_t>( r->GetAlignment( ) ), AlignmentOptions( ) ) } );
            out.fields.push_back( DecodedField { QStringLiteral( "Data Offset" ),        Hex32( r->GetDataOffset( ) ),        { }, std::nullopt, { }, MakeUIntEdit( FieldEditKind::UInt32, QStringLiteral( "dataOffset" ), r->GetDataOffset( ) ) } );
            out.fields.push_back( DecodedField { QStringLiteral( "Type Index" ),         QStringLiteral( "#%1" ).arg( r->GetTypeIndex( ).value ), { }, std::nullopt, { }, MakeUIntEdit( FieldEditKind::UInt16, QStringLiteral( "typeIndex" ), r->GetTypeIndex( ).value ) } );
            out.fields.push_back( MakeGroupRefField(   QStringLiteral( "Base Group" ),   document, d, m, r->GetPublicBaseGroup( ),   settings, QStringLiteral( "baseGroup" )   ) );
            out.fields.push_back( MakeSegmentRefField( QStringLiteral( "Base Segment" ), document, d, m, r->GetPublicBaseSegment( ), settings, QStringLiteral( "baseSegment" ) ) );
            if ( std::holds_alternative<std::vector<std::byte>>( r->GetDataPayload( ) ) ) {
                out.fields.push_back( DecodedField { QStringLiteral( "Raw Data" ), QStringLiteral( "%1 byte(s)" ).arg( std::get<std::vector<std::byte>>( r->GetDataPayload( ) ).size( ) ), QStringLiteral( "Edit bytes in Hex View dock" ), std::nullopt, { }, { } } );
            } else {
                auto const& blocks { std::get<std::vector<Omf::OmfLidataRecord::IteratedDataBlock>>( r->GetDataPayload( ) ) };
                DecodedField bf { QStringLiteral( "Iterated Blocks" ), QStringLiteral( "%1 block(s)" ).arg( blocks.size( ) ), { }, std::nullopt, { }, { } };
                for ( std::size_t i { }, limit { blocks.size( ) }; i < limit; ++i ) {
                    bf.children.push_back( DecodeIteratedBlockField( blocks[i], static_cast<int>( i ) ) );
                }
                out.fields.push_back( std::move( bf ) );
            }
            return out;
        }
        if ( auto const* r { rec->As<Omf::OmfAliasRecord>( ) }; r ) {
            DecodedField listField { QStringLiteral( "Aliases" ), QStringLiteral( "%1 entry(ies)" ).arg( r->GetAliases( ).size( ) ), { }, std::nullopt, { }, MakeListRootSpec( QStringLiteral( "aliases" ) ) };
            for ( std::size_t i { }, limit { r->GetAliases( ).size( ) }; i < limit; ++i ) {
                auto const& ae { r->GetAliases( )[i] };
                QString const aRaw { DecodeToQString( ae.aliasName,      settings.codePage ) };
                QString const sRaw { DecodeToQString( ae.substituteName, settings.codePage ) };
                DecodedField node {
                    QStringLiteral( "[%1] %2" ).arg( i ).arg( FormatSymbolForDisplay( ae.aliasName, settings ) ),
                    QStringLiteral( "-> %1" ).arg( FormatSymbolForDisplay( ae.substituteName, settings ) ),
                    { },
                    std::nullopt,
                    { },
                    MakeListItemSpec( QStringLiteral( "aliases" ), static_cast<int>( i ) )
                };
                node.children.push_back( DecodedField { QStringLiteral( "Alias Name" ),      aRaw, { }, std::nullopt, { }, MakeStringEdit( QStringLiteral( "aliasName" ),      aRaw, static_cast<int>( i ) ) } );
                node.children.push_back( DecodedField { QStringLiteral( "Substitute Name" ), sRaw, { }, std::nullopt, { }, MakeStringEdit( QStringLiteral( "substituteName" ), sRaw, static_cast<int>( i ) ) } );
                listField.children.push_back( std::move( node ) );
            }
            out.fields.push_back( std::move( listField ) );
            return out;
        }
        if ( auto const* r { rec->As<Omf::OmfLinnumRecord>( ) }; r ) {
            out.fields.push_back( DecodedField { QStringLiteral( "32-Bit Record" ), BoolStr( r->Is32Bit( ) ), { }, std::nullopt, { }, MakeBoolEdit( QStringLiteral( "is32Bit" ), r->Is32Bit( ) ) } );
            out.fields.push_back( MakeGroupRefField(   QStringLiteral( "Base Group" ),   document, d, m, r->GetBaseGroup( ),   settings, QStringLiteral( "baseGroup" )   ) );
            out.fields.push_back( MakeSegmentRefField( QStringLiteral( "Base Segment" ), document, d, m, r->GetBaseSegment( ), settings, QStringLiteral( "baseSegment" ) ) );
            DecodedField entries { QStringLiteral( "Line Numbers" ), QStringLiteral( "%1 entry(ies)" ).arg( r->GetEntries( ).size( ) ), { }, std::nullopt, { }, MakeListRootSpec( QStringLiteral( "entries" ) ) };
            for ( std::size_t i { }, limit { r->GetEntries( ).size( ) }; i < limit; ++i ) {
                auto const& e { r->GetEntries( )[i] };
                DecodedField node { QStringLiteral( "[%1] Line %2" ).arg( i ).arg( e.lineNumber ), Hex32( e.offset ), { }, std::nullopt, { }, MakeListItemSpec( QStringLiteral( "entries" ), static_cast<int>( i ) ) };
                node.children.push_back( DecodedField { QStringLiteral( "Line Number" ), QString::number( e.lineNumber ), { }, std::nullopt, { }, MakeUIntEdit( FieldEditKind::UInt16, QStringLiteral( "lineNum" ), e.lineNumber, static_cast<int>( i ) ) } );
                node.children.push_back( DecodedField { QStringLiteral( "Offset" ),      Hex32( e.offset ),               { }, std::nullopt, { }, MakeUIntEdit( FieldEditKind::UInt32, QStringLiteral( "lineOff" ), e.offset,     static_cast<int>( i ) ) } );
                entries.children.push_back( std::move( node ) );
            }
            out.fields.push_back( std::move( entries ) );
            return out;
        }
        if ( auto const* r { rec->As<Omf::OmfLinsymRecord>( ) }; r ) {
            out.fields.push_back( DecodedField { QStringLiteral( "32-Bit Record" ), BoolStr( r->Is32Bit( ) ), { }, std::nullopt, { }, MakeBoolEdit( QStringLiteral( "is32Bit" ), r->Is32Bit( ) ) } );
            out.fields.push_back( DecodedField { QStringLiteral( "Flags" ), QStringLiteral( "%1 (Continuation=%2)" ).arg( Hex8( r->GetFlags( ) ), BoolStr( r->IsContinuation( ) ) ), { }, std::nullopt, { }, MakeUIntEdit( FieldEditKind::UInt8, QStringLiteral( "flags" ), r->GetFlags( ) ) } );
            out.fields.push_back( MakeNameRefField( QStringLiteral( "COMDAT Symbol" ), document, d, m, r->GetSymbolNameIndex( ), settings, QStringLiteral( "symbolNameIndex" ) ) );
            DecodedField entries { QStringLiteral( "Line Numbers" ), QStringLiteral( "%1 entry(ies)" ).arg( r->GetEntries( ).size( ) ), { }, std::nullopt, { }, MakeListRootSpec( QStringLiteral( "entries" ) ) };
            for ( std::size_t i { }, limit { r->GetEntries( ).size( ) }; i < limit; ++i ) {
                auto const& e { r->GetEntries( )[i] };
                DecodedField node { QStringLiteral( "[%1] Line %2" ).arg( i ).arg( e.lineNumber ), Hex32( e.offset ), { }, std::nullopt, { }, MakeListItemSpec( QStringLiteral( "entries" ), static_cast<int>( i ) ) };
                node.children.push_back( DecodedField { QStringLiteral( "Line Number" ), QString::number( e.lineNumber ), { }, std::nullopt, { }, MakeUIntEdit( FieldEditKind::UInt16, QStringLiteral( "lineNum" ), e.lineNumber, static_cast<int>( i ) ) } );
                node.children.push_back( DecodedField { QStringLiteral( "Offset" ),      Hex32( e.offset ),               { }, std::nullopt, { }, MakeUIntEdit( FieldEditKind::UInt32, QStringLiteral( "lineOff" ), e.offset,     static_cast<int>( i ) ) } );
                entries.children.push_back( std::move( node ) );
            }
            out.fields.push_back( std::move( entries ) );
            return out;
        }
        if ( auto const* r { rec->As<Omf::OmfLocsymRecord>( ) }; r ) {
            out.fields.push_back( DecodedField { QStringLiteral( "32-Bit Record" ), BoolStr( r->Is32Bit( ) ), { }, std::nullopt, { }, MakeBoolEdit( QStringLiteral( "is32Bit" ), r->Is32Bit( ) ) } );
            out.fields.push_back( MakeGroupRefField(   QStringLiteral( "Base Group" ),   document, d, m, r->GetBaseGroup( ),   settings, QStringLiteral( "baseGroup" )   ) );
            out.fields.push_back( MakeSegmentRefField( QStringLiteral( "Base Segment" ), document, d, m, r->GetBaseSegment( ), settings, QStringLiteral( "baseSegment" ) ) );
            DecodedField listField { QStringLiteral( "Local Symbols" ), QStringLiteral( "%1 symbol(s)" ).arg( r->GetSymbols( ).size( ) ), { }, std::nullopt, { }, MakeListRootSpec( QStringLiteral( "symbols" ) ) };
            for ( std::size_t i { }, limit { r->GetSymbols( ).size( ) }; i < limit; ++i ) {
                auto const&   sym { r->GetSymbols( )[i] };
                QString const raw { DecodeToQString( sym.name, settings.codePage ) };
                DecodedField  node { QStringLiteral( "[%1] %2" ).arg( i ).arg( FormatSymbolForDisplay( sym.name, settings ) ), QStringLiteral( "Offset %1 | Type #%2" ).arg( Hex32( sym.offset ) ).arg( sym.typeIndex.value ), { }, std::nullopt, { }, MakeListItemSpec( QStringLiteral( "symbols" ), static_cast<int>( i ) ) };
                node.children.push_back( DecodedField { QStringLiteral( "Name" ),       raw,                                    { }, std::nullopt, { }, MakeStringEdit( QStringLiteral( "symName" ),   raw, static_cast<int>( i ) ) } );
                node.children.push_back( DecodedField { QStringLiteral( "Offset" ),     Hex32( sym.offset ),                    { }, std::nullopt, { }, MakeUIntEdit( FieldEditKind::UInt32, QStringLiteral( "symOffset" ), sym.offset, static_cast<int>( i ) ) } );
                node.children.push_back( DecodedField { QStringLiteral( "Type Index" ), QString::number( sym.typeIndex.value ), { }, std::nullopt, { }, MakeUIntEdit( FieldEditKind::UInt16, QStringLiteral( "symType" ), sym.typeIndex.value, static_cast<int>( i ) ) } );
                listField.children.push_back( std::move( node ) );
            }
            out.fields.push_back( std::move( listField ) );
            return out;
        }
        if ( auto const* r { rec->As<Omf::OmfTypdefRecord>( ) }; r ) {
            QString const tName { DecodeToQString( r->GetTypeName( ), settings.codePage ) };
            out.fields.push_back( DecodedField { QStringLiteral( "Type Name" ), tName, { }, std::nullopt, { }, MakeStringEdit( QStringLiteral( "typeName" ), tName ) } );
            out.fields.push_back( DecodedField { QStringLiteral( "Descriptor Bytes" ), QStringLiteral( "%1 byte(s)" ).arg( r->GetRawTypeDescriptor( ).size( ) ), { }, std::nullopt, { }, { } } );
            return out;
        }
        if ( auto const* r { rec->As<Omf::OmfBakpatRecord>( ) }; r ) {
            out.fields.push_back( DecodedField { QStringLiteral( "32-Bit Record" ), BoolStr( r->Is32Bit( ) ), { }, std::nullopt, { }, MakeBoolEdit( QStringLiteral( "is32Bit" ), r->Is32Bit( ) ) } );
            out.fields.push_back( MakeSegmentRefField( QStringLiteral( "Segment" ), document, d, m, r->GetSegmentIndex( ), settings, QStringLiteral( "segmentIndex" ) ) );
            out.fields.push_back( DecodedField { QStringLiteral( "Location Type" ), FixupLocationName( r->GetLocationType( ) ), { }, std::nullopt, { }, MakeEnumEdit( QStringLiteral( "locationType" ), static_cast<std::uint32_t>( r->GetLocationType( ) ), FixupLocationOptions( ) ) } );
            DecodedField listField { QStringLiteral( "Backpatches" ), QStringLiteral( "%1 entry(ies)" ).arg( r->GetEntries( ).size( ) ), { }, std::nullopt, { }, MakeListRootSpec( QStringLiteral( "entries" ) ) };
            for ( std::size_t i { }, limit { r->GetEntries( ).size( ) }; i < limit; ++i ) {
                auto const& bp { r->GetEntries( )[i] };
                DecodedField node { QStringLiteral( "[%1] Offset %2" ).arg( i ).arg( Hex32( bp.offset ) ), QStringLiteral( "Value %1" ).arg( Hex32( bp.value ) ), { }, std::nullopt, { }, MakeListItemSpec( QStringLiteral( "entries" ), static_cast<int>( i ) ) };
                node.children.push_back( DecodedField { QStringLiteral( "Offset" ), Hex32( bp.offset ), { }, std::nullopt, { }, MakeUIntEdit( FieldEditKind::UInt32, QStringLiteral( "bpOffset" ), bp.offset, static_cast<int>( i ) ) } );
                node.children.push_back( DecodedField { QStringLiteral( "Value" ),  Hex32( bp.value ),  { }, std::nullopt, { }, MakeUIntEdit( FieldEditKind::UInt32, QStringLiteral( "bpValue" ),  bp.value,  static_cast<int>( i ) ) } );
                listField.children.push_back( std::move( node ) );
            }
            out.fields.push_back( std::move( listField ) );
            return out;
        }
        if ( auto const* r { rec->As<Omf::OmfNbkpatRecord>( ) }; r ) {
            out.fields.push_back( DecodedField { QStringLiteral( "32-Bit Record" ), BoolStr( r->Is32Bit( ) ), { }, std::nullopt, { }, MakeBoolEdit( QStringLiteral( "is32Bit" ), r->Is32Bit( ) ) } );
            out.fields.push_back( DecodedField { QStringLiteral( "Location Type" ), FixupLocationName( r->GetLocationType( ) ), { }, std::nullopt, { }, MakeEnumEdit( QStringLiteral( "locationType" ), static_cast<std::uint32_t>( r->GetLocationType( ) ), FixupLocationOptions( ) ) } );
            out.fields.push_back( MakeNameRefField( QStringLiteral( "COMDAT Symbol" ), document, d, m, r->GetPublicNameIndex( ), settings, QStringLiteral( "publicNameIndex" ) ) );
            DecodedField listField { QStringLiteral( "Named Backpatches" ), QStringLiteral( "%1 entry(ies)" ).arg( r->GetEntries( ).size( ) ), { }, std::nullopt, { }, MakeListRootSpec( QStringLiteral( "entries" ) ) };
            for ( std::size_t i { }, limit { r->GetEntries( ).size( ) }; i < limit; ++i ) {
                auto const& bp { r->GetEntries( )[i] };
                DecodedField node { QStringLiteral( "[%1] Offset %2" ).arg( i ).arg( Hex32( bp.offset ) ), QStringLiteral( "Value %1" ).arg( Hex32( bp.value ) ), { }, std::nullopt, { }, MakeListItemSpec( QStringLiteral( "entries" ), static_cast<int>( i ) ) };
                node.children.push_back( DecodedField { QStringLiteral( "Offset" ), Hex32( bp.offset ), { }, std::nullopt, { }, MakeUIntEdit( FieldEditKind::UInt32, QStringLiteral( "bpOffset" ), bp.offset, static_cast<int>( i ) ) } );
                node.children.push_back( DecodedField { QStringLiteral( "Value" ),  Hex32( bp.value ),  { }, std::nullopt, { }, MakeUIntEdit( FieldEditKind::UInt32, QStringLiteral( "bpValue" ),  bp.value,  static_cast<int>( i ) ) } );
                listField.children.push_back( std::move( node ) );
            }
            out.fields.push_back( std::move( listField ) );
            return out;
        }
        if ( auto const* r { rec->As<Omf::OmfVernumRecord>( ) }; r ) {
            QString const ver { DecodeToQString( r->GetVersion( ), settings.codePage ) };
            out.fields.push_back( DecodedField { QStringLiteral( "OMF Version" ), ver, { }, std::nullopt, { }, MakeStringEdit( QStringLiteral( "version" ), ver ) } );
            return out;
        }
        if ( auto const* r { rec->As<Omf::OmfVendextRecord>( ) }; r ) {
            out.fields.push_back( DecodedField { QStringLiteral( "Vendor Subtype" ), Hex16( r->GetSubtype( ) ), { }, std::nullopt, { }, MakeUIntEdit( FieldEditKind::UInt16, QStringLiteral( "subtype" ), r->GetSubtype( ) ) } );
            out.fields.push_back( DecodedField { QStringLiteral( "Extension Data" ), QStringLiteral( "%1 byte(s)" ).arg( r->GetExtensionData( ).size( ) ), PrintablePreview( r->GetExtensionData( ), settings.codePage ), std::nullopt, { }, { } } );
            return out;
        }
        if ( auto const* r { rec->As<Omf::OmfRheadrRecord>( ) }; r ) {
            QString const mn { DecodeToQString( r->GetModuleName( ), settings.codePage ) };
            out.fields.push_back( DecodedField { QStringLiteral( "Module Name" ), mn, { }, std::nullopt, { }, MakeStringEdit( QStringLiteral( "moduleName" ), mn ) } );
            out.fields.push_back( DecodedField { QStringLiteral( "Module Type" ), Hex8( r->GetModuleType( ) ), { }, std::nullopt, { }, MakeUIntEdit( FieldEditKind::UInt8, QStringLiteral( "moduleType" ), r->GetModuleType( ) ) } );
            out.fields.push_back( DecodedField { QStringLiteral( "Trailing Attributes" ), QStringLiteral( "%1 byte(s)" ).arg( r->GetTrailingAttributes( ).size( ) ), { }, std::nullopt, { }, { } } );
            return out;
        }
        if ( auto const* r { rec->As<Omf::OmfRegintRecord>( ) }; r ) {
            DecodedField listField { QStringLiteral( "Register Initializers" ), QStringLiteral( "%1 entry(ies)" ).arg( r->GetEntries( ).size( ) ), { }, std::nullopt, { }, MakeListRootSpec( QStringLiteral( "entries" ) ) };
            for ( std::size_t i { }, limit { r->GetEntries( ).size( ) }; i < limit; ++i ) {
                auto const& e { r->GetEntries( )[i] };
                QString regName { QString::number( static_cast<unsigned>( e.registerId ) ) };
                switch ( e.registerId ) {
                    case Omf::OmfRegintRecord::RegisterId::CsAndIp: regName = QStringLiteral( "CS:IP" ); break;
                    case Omf::OmfRegintRecord::RegisterId::SsAndSp: regName = QStringLiteral( "SS:SP" ); break;
                    case Omf::OmfRegintRecord::RegisterId::Ds:      regName = QStringLiteral( "DS"    ); break;
                    case Omf::OmfRegintRecord::RegisterId::Es:      regName = QStringLiteral( "ES"    ); break;
                }
                if ( e.isRelocatable ) {
                    DecodedField node { DecodeFixupTargetSpec( QStringLiteral( "[%1] %2" ).arg( i ).arg( regName ), e.relocTarget, document, d, m, settings ) };
                    node.edit = MakeListItemSpec( QStringLiteral( "entries" ), static_cast<int>( i ) );
                    listField.children.push_back( std::move( node ) );
                } else {
                    listField.children.push_back( DecodedField { QStringLiteral( "[%1] %2" ).arg( i ).arg( regName ), QStringLiteral( "Frame %1" ).arg( Hex16( e.explicitFrame ) ), { }, std::nullopt, { }, MakeListItemSpec( QStringLiteral( "entries" ), static_cast<int>( i ) ) } );
                }
            }
            out.fields.push_back( std::move( listField ) );
            return out;
        }
        if ( auto const* r { rec->As<Omf::OmfRedataRecord>( ) }; r ) {
            out.fields.push_back( DecodeFixupTargetSpec( QStringLiteral( "Base Location" ), r->GetBaseSpec( ), document, d, m, settings ) );
            out.fields.push_back( DecodedField { QStringLiteral( "Data Length" ), QStringLiteral( "%1 byte(s)" ).arg( r->GetData( ).size( ) ), { }, std::nullopt, { }, { } } );
            return out;
        }
        if ( auto const* r { rec->As<Omf::OmfRidataRecord>( ) }; r ) {
            out.fields.push_back( DecodeFixupTargetSpec( QStringLiteral( "Base Location" ), r->GetBaseSpec( ), document, d, m, settings ) );
            DecodedField bf { QStringLiteral( "Iterated Blocks" ), QStringLiteral( "%1 block(s)" ).arg( r->GetBlocks( ).size( ) ), { }, std::nullopt, { }, MakeListRootSpec( QStringLiteral( "blocks" ) ) };
            for ( std::size_t i { }, limit { r->GetBlocks( ).size( ) }; i < limit; ++i ) {
                bf.children.push_back( DecodeIteratedBlockField( r->GetBlocks( )[i], static_cast<int>( i ) ) );
            }
            out.fields.push_back( std::move( bf ) );
            return out;
        }
        if ( auto const* r { rec->As<Omf::OmfOvldefRecord>( ) }; r ) {
            QString const ovlName { DecodeToQString( r->GetOverlayName( ), settings.codePage ) };
            out.fields.push_back( DecodedField { QStringLiteral( "Overlay Name" ), ovlName, { }, std::nullopt, { }, MakeStringEdit( QStringLiteral( "overlayName" ), ovlName ) } );
            out.fields.push_back( DecodedField { QStringLiteral( "Location Block" ),  QString::number( r->GetLocationBlock( ) ),      { }, std::nullopt, { }, MakeUIntEdit( FieldEditKind::UInt16, QStringLiteral( "locBlock" ),  r->GetLocationBlock( )      ) } );
            out.fields.push_back( DecodedField { QStringLiteral( "Location Offset" ), QString::number( r->GetLocationByteOffset( ) ), { }, std::nullopt, { }, MakeUIntEdit( FieldEditKind::UInt16, QStringLiteral( "locOffset" ), r->GetLocationByteOffset( ) ) } );
            out.fields.push_back( DecodedField { QStringLiteral( "Attributes" ),      Hex8( r->GetOverlayAttributes( ) ),             { }, std::nullopt, { }, { } } );
            return out;
        }
        if ( auto const* r { rec->As<Omf::OmfEndrecRecord>( ) }; r ) {
            static std::vector<std::pair<std::uint32_t, QString>> const kEndOpts {
                { 0u, QStringLiteral( "Overlay (0)" ) },
                { 1u, QStringLiteral( "Block (1)"   ) }
            };
            out.fields.push_back( DecodedField { QStringLiteral( "End Type" ), ( r->GetEndType( ) == Omf::OmfEndrecRecord::EndType::Overlay ) ? QStringLiteral( "Overlay (0)" ) : QStringLiteral( "Block (1)" ), { }, std::nullopt, { }, MakeEnumEdit( QStringLiteral( "endType" ), static_cast<std::uint32_t>( r->GetEndType( ) ), kEndOpts ) } );
            return out;
        }
        if ( auto const* r { rec->As<Omf::OmfBlkdefRecord>( ) }; r ) {
            QString const bn { DecodeToQString( r->GetBlockName( ), settings.codePage ) };
            out.fields.push_back( DecodedField { QStringLiteral( "32-Bit Record" ), BoolStr( r->Is32Bit( ) ), { }, std::nullopt, { }, MakeBoolEdit( QStringLiteral( "is32Bit" ), r->Is32Bit( ) ) } );
            out.fields.push_back( DecodedField { QStringLiteral( "Block Name" ), bn, { }, std::nullopt, { }, MakeStringEdit( QStringLiteral( "blockName" ), bn ) } );
            out.fields.push_back( MakeGroupRefField(   QStringLiteral( "Base Group" ),   document, d, m, r->GetBaseGroup( ),   settings, QStringLiteral( "baseGroup" )   ) );
            out.fields.push_back( MakeSegmentRefField( QStringLiteral( "Base Segment" ), document, d, m, r->GetBaseSegment( ), settings, QStringLiteral( "baseSegment" ) ) );
            out.fields.push_back( DecodedField { QStringLiteral( "Offset" ),          Hex32( r->GetBlockOffset( ) ),    { }, std::nullopt, { }, MakeUIntEdit( FieldEditKind::UInt32, QStringLiteral( "blockOffset" ), r->GetBlockOffset( )    ) } );
            out.fields.push_back( DecodedField { QStringLiteral( "Length" ),          Hex32( r->GetBlockLength( ) ),    { }, std::nullopt, { }, MakeUIntEdit( FieldEditKind::UInt32, QStringLiteral( "blockLength" ), r->GetBlockLength( )    ) } );
            out.fields.push_back( DecodedField { QStringLiteral( "Procedure Flags" ), Hex8( r->GetProcedureFlags( ) ),  { }, std::nullopt, { }, MakeUIntEdit( FieldEditKind::UInt8,  QStringLiteral( "procFlags" ),   r->GetProcedureFlags( ) ) } );
            out.fields.push_back( DecodedField { QStringLiteral( "Type Index" ),      QString::number( r->GetTypeIndex( ).value ), { }, std::nullopt, { }, MakeUIntEdit( FieldEditKind::UInt16, QStringLiteral( "typeIndex" ), r->GetTypeIndex( ).value ) } );
            return out;
        }
        if ( auto const* r { rec->As<Omf::OmfBlkendRecord>( ) }; r ) {
            out.fields.push_back( DecodedField { QStringLiteral( "32-Bit Record" ), BoolStr( r->Is32Bit( ) ), { }, std::nullopt, { }, MakeBoolEdit( QStringLiteral( "is32Bit" ), r->Is32Bit( ) ) } );
            out.fields.push_back( DecodedField { QStringLiteral( "Block End" ), QStringLiteral( "Closes innermost BLKDEF scope" ), { }, std::nullopt, { }, { } } );
            return out;
        }
        if ( auto const* r { rec->As<Omf::OmfDebsymRecord>( ) }; r ) {
            out.fields.push_back( DecodedField { QStringLiteral( "Frame Method" ), Hex8( r->GetFrameMethod( ) ), { }, std::nullopt, { }, MakeUIntEdit( FieldEditKind::UInt8, QStringLiteral( "frameMethod" ), r->GetFrameMethod( ) ) } );
            out.fields.push_back( DecodeFixupTargetSpec( QStringLiteral( "Base Spec" ), r->GetBaseSpec( ), document, d, m, settings ) );
            DecodedField listField { QStringLiteral( "Debug Symbols" ), QStringLiteral( "%1 symbol(s)" ).arg( r->GetSymbols( ).size( ) ), { }, std::nullopt, { }, MakeListRootSpec( QStringLiteral( "symbols" ) ) };
            for ( std::size_t i { }, limit { r->GetSymbols( ).size( ) }; i < limit; ++i ) {
                auto const&   sym { r->GetSymbols( )[i] };
                QString const raw { DecodeToQString( sym.name, settings.codePage ) };
                DecodedField  node { QStringLiteral( "[%1] %2" ).arg( i ).arg( FormatSymbolForDisplay( sym.name, settings ) ), Hex32( sym.offset ), { }, std::nullopt, { }, MakeListItemSpec( QStringLiteral( "symbols" ), static_cast<int>( i ) ) };
                node.children.push_back( DecodedField { QStringLiteral( "Name" ),   raw,                 { }, std::nullopt, { }, MakeStringEdit( QStringLiteral( "symName" ),   raw,        static_cast<int>( i ) ) } );
                node.children.push_back( DecodedField { QStringLiteral( "Offset" ), Hex32( sym.offset ), { }, std::nullopt, { }, MakeUIntEdit( FieldEditKind::UInt32, QStringLiteral( "symOffset" ), sym.offset, static_cast<int>( i ) ) } );
                listField.children.push_back( std::move( node ) );
            }
            out.fields.push_back( std::move( listField ) );
            return out;
        }
        if ( auto const* r { rec->As<Omf::OmfPedataRecord>( ) }; r ) {
            out.fields.push_back( DecodedField { QStringLiteral( "Frame Number" ), Hex16( r->GetFrameNumber( ) ), { }, std::nullopt, { }, MakeUIntEdit( FieldEditKind::UInt16, QStringLiteral( "frameNumber" ), r->GetFrameNumber( ) ) } );
            out.fields.push_back( DecodedField { QStringLiteral( "Offset" ),       Hex8( r->GetOffset( ) ),       { }, std::nullopt, { }, MakeUIntEdit( FieldEditKind::UInt8,  QStringLiteral( "offset" ),      r->GetOffset( )      ) } );
            out.fields.push_back( DecodedField { QStringLiteral( "Data Length" ),  QStringLiteral( "%1 byte(s)" ).arg( r->GetData( ).size( ) ), { }, std::nullopt, { }, { } } );
            return out;
        }
        if ( auto const* r { rec->As<Omf::OmfPidataRecord>( ) }; r ) {
            out.fields.push_back( DecodedField { QStringLiteral( "Frame Number" ), Hex16( r->GetFrameNumber( ) ), { }, std::nullopt, { }, MakeUIntEdit( FieldEditKind::UInt16, QStringLiteral( "frameNumber" ), r->GetFrameNumber( ) ) } );
            out.fields.push_back( DecodedField { QStringLiteral( "Offset" ),       Hex8( r->GetOffset( ) ),       { }, std::nullopt, { }, MakeUIntEdit( FieldEditKind::UInt8,  QStringLiteral( "offset" ),      r->GetOffset( )      ) } );
            DecodedField bf { QStringLiteral( "Iterated Blocks" ), QStringLiteral( "%1 block(s)" ).arg( r->GetBlocks( ).size( ) ), { }, std::nullopt, { }, MakeListRootSpec( QStringLiteral( "blocks" ) ) };
            for ( std::size_t i { }, limit { r->GetBlocks( ).size( ) }; i < limit; ++i ) {
                bf.children.push_back( DecodeIteratedBlockField( r->GetBlocks( )[i], static_cast<int>( i ) ) );
            }
            out.fields.push_back( std::move( bf ) );
            return out;
        }
        if ( auto const* r { rec->As<Omf::OmfLibhedRecord>( ) }; r ) {
            out.fields.push_back( DecodedField { QStringLiteral( "Module Count" ),      QString::number( r->GetModuleCount( ) ),           { }, std::nullopt, { }, MakeUIntEdit( FieldEditKind::UInt32, QStringLiteral( "moduleCount" ), r->GetModuleCount( )           ) } );
            out.fields.push_back( DecodedField { QStringLiteral( "Dictionary Block" ),  QString::number( r->GetDictionaryBlockNumber( ) ), { }, std::nullopt, { }, MakeUIntEdit( FieldEditKind::UInt16, QStringLiteral( "dictBlock" ),   r->GetDictionaryBlockNumber( ) ) } );
            out.fields.push_back( DecodedField { QStringLiteral( "Dictionary Offset" ), QString::number( r->GetDictionaryByteOffset( ) ),  { }, std::nullopt, { }, MakeUIntEdit( FieldEditKind::UInt16, QStringLiteral( "dictOffset" ),  r->GetDictionaryByteOffset( )  ) } );
            out.fields.push_back( DecodedField { QStringLiteral( "Flags" ),             Hex8( r->GetFlags( ) ),                            { }, std::nullopt, { }, MakeUIntEdit( FieldEditKind::UInt8,  QStringLiteral( "flags" ),       r->GetFlags( )                 ) } );
            return out;
        }
        if ( auto const* r { rec->As<Omf::OmfLibnamRecord>( ) }; r ) {
            DecodedField listField { QStringLiteral( "Module Names" ), QStringLiteral( "%1 module(s)" ).arg( r->GetModuleNames( ).size( ) ), { }, std::nullopt, { }, MakeListRootSpec( QStringLiteral( "moduleNames" ) ) };
            for ( std::size_t i { }, limit { r->GetModuleNames( ).size( ) }; i < limit; ++i ) {
                QString const dec { DecodeToQString( r->GetModuleNames( )[i], settings.codePage ) };
                FieldEditSpec edit { MakeStringEdit( QStringLiteral( "modName" ), dec, static_cast<int>( i ) ) };
                edit.isListItem = true;
                edit.listKey    = QStringLiteral( "moduleNames" );
                listField.children.push_back( DecodedField { QStringLiteral( "[%1]" ).arg( i ), dec, { }, std::nullopt, { }, std::move( edit ) } );
            }
            out.fields.push_back( std::move( listField ) );
            return out;
        }
        if ( auto const* r { rec->As<Omf::OmfLiblocRecord>( ) }; r ) {
            DecodedField listField { QStringLiteral( "Module Locations" ), QStringLiteral( "%1 entry(ies)" ).arg( r->GetLocations( ).size( ) ), { }, std::nullopt, { }, MakeListRootSpec( QStringLiteral( "locations" ) ) };
            for ( std::size_t i { }, limit { r->GetLocations( ).size( ) }; i < limit; ++i ) {
                auto const& loc { r->GetLocations( )[i] };
                DecodedField node { QStringLiteral( "[%1]" ).arg( i ), QStringLiteral( "Block %1 + %2" ).arg( loc.blockNumber ).arg( loc.byteOffset ), { }, std::nullopt, { }, MakeListItemSpec( QStringLiteral( "locations" ), static_cast<int>( i ) ) };
                node.children.push_back( DecodedField { QStringLiteral( "Block Number" ), QString::number( loc.blockNumber ), { }, std::nullopt, { }, MakeUIntEdit( FieldEditKind::UInt16, QStringLiteral( "locBlock" ),  loc.blockNumber, static_cast<int>( i ) ) } );
                node.children.push_back( DecodedField { QStringLiteral( "Byte Offset" ),  QString::number( loc.byteOffset ),  { }, std::nullopt, { }, MakeUIntEdit( FieldEditKind::UInt16, QStringLiteral( "locOffset" ), loc.byteOffset,  static_cast<int>( i ) ) } );
                listField.children.push_back( std::move( node ) );
            }
            out.fields.push_back( std::move( listField ) );
            return out;
        }
        if ( auto const* r { rec->As<Omf::OmfLibdicRecord>( ) }; r ) {
            DecodedField groupsField { QStringLiteral( "Public Groups" ), QStringLiteral( "%1 module group(s)" ).arg( r->GetModulePublicGroups( ).size( ) ), { }, std::nullopt, { }, MakeListRootSpec( QStringLiteral( "groups" ) ) };
            for ( std::size_t i { }, limit { r->GetModulePublicGroups( ).size( ) }; i < limit; ++i ) {
                auto const& grp { r->GetModulePublicGroups( )[i] };
                DecodedField gf { QStringLiteral( "Module #%1" ).arg( i + 1u ), QStringLiteral( "%1 symbol(s)" ).arg( grp.size( ) ), { }, std::nullopt, { }, MakeListItemSpec( QStringLiteral( "groups" ), static_cast<int>( i ) ) };
                for ( auto const& sym : grp ) {
                    gf.children.push_back( DecodedField { FormatSymbolForDisplay( sym, settings ), { }, { }, std::nullopt, { }, { } } );
                }
                groupsField.children.push_back( std::move( gf ) );
            }
            out.fields.push_back( std::move( groupsField ) );
            return out;
        }
        if ( auto const* r { rec->As<Omf::OmfMsLibHeaderRecord>( ) }; r ) {
            static std::vector<std::pair<std::uint32_t, QString>> const kPageOpts {
                {   16u, QStringLiteral( "16 bytes"    ) },
                {   32u, QStringLiteral( "32 bytes"    ) },
                {   64u, QStringLiteral( "64 bytes"    ) },
                {  128u, QStringLiteral( "128 bytes"   ) },
                {  256u, QStringLiteral( "256 bytes"   ) },
                {  512u, QStringLiteral( "512 bytes"   ) },
                { 1024u, QStringLiteral( "1024 bytes"  ) },
                { 2048u, QStringLiteral( "2048 bytes"  ) },
                { 4096u, QStringLiteral( "4096 bytes"  ) }
            };
            out.fields.push_back( DecodedField { QStringLiteral( "Page Size" ),              QStringLiteral( "%1 bytes" ).arg( r->GetPageSize( ) ), { }, std::nullopt, { }, MakeEnumEdit( QStringLiteral( "pageSize" ), r->GetPageSize( ), kPageOpts ) } );
            out.fields.push_back( DecodedField { QStringLiteral( "Dictionary File Offset" ), Hex32( r->GetDictionaryFileOffset( ) ), QString::number( r->GetDictionaryFileOffset( ) ), std::nullopt, { }, { } } );
            out.fields.push_back( DecodedField { QStringLiteral( "Dictionary Block Count" ), QStringLiteral( "%1 (512-byte blocks)" ).arg( r->GetDictionaryBlockCount( ) ), { }, std::nullopt, { }, { } } );
            out.fields.push_back( DecodedField { QStringLiteral( "Case-Sensitive Dict" ),    BoolStr( r->IsCaseSensitive( ) ), QStringLiteral( "Flags %1" ).arg( Hex8( r->GetFlags( ) ) ), std::nullopt, { }, MakeBoolEdit( QStringLiteral( "caseSensitive" ), r->IsCaseSensitive( ) ) } );
            out.fields.push_back( DecodedField { QStringLiteral( "Header Padding" ),         QStringLiteral( "%1 byte(s)" ).arg( r->GetPaddingBytes( ).size( ) ), { }, std::nullopt, { }, { } } );
            return out;
        }
        if ( auto const* r { rec->As<Omf::OmfMsLibEndRecord>( ) }; r ) {
            out.fields.push_back( DecodedField { QStringLiteral( "Alignment Padding" ), QStringLiteral( "%1 byte(s) (+ 1 trailer byte)" ).arg( r->GetPaddingBytes( ).size( ) ), { }, std::nullopt, { }, { } } );
            return out;
        }
        if ( auto const* r { rec->As<Omf::OmfUnknownRecord>( ) }; r ) {
            out.fields.push_back( DecodedField { QStringLiteral( "Record Opcode" ), Hex8( static_cast<std::uint8_t>( r->GetRecordType( ) ) ), { }, std::nullopt, { }, MakeUIntEdit( FieldEditKind::UInt8, QStringLiteral( "opcode" ), static_cast<std::uint8_t>( r->GetRecordType( ) ) ) } );
            out.fields.push_back( DecodedField { QStringLiteral( "Raw Payload" ), QStringLiteral( "%1 byte(s)" ).arg( out.payloadSize ), PrintablePreview( r->GetRawPayload( ), settings.codePage ), std::nullopt, { }, { } } );
            return out;
        }

        out.fields.push_back( DecodedField { QStringLiteral( "Raw Unknown Record" ), QStringLiteral( "%1 payload byte(s)" ).arg( out.payloadSize ), PrintablePreview( rec->GetRawPayload( ), settings.codePage ), std::nullopt, { }, { } } );
        return out;
    }

    //=========================================================================
    // Overviews & MS-DOS .LIB dictionary decoding
    //=========================================================================

    DecodedRecord RecordSchema::DecodeModuleOverview(
        OmfDocument const&     document,
        int const              docIndex,
        int const              moduleIndex,
        DisplaySettings const& settings
    ) {
        DecodedRecord out;
        auto const& modules { document.GetFile( ).GetModules( ) };
        if ( ( moduleIndex < 0 ) || ( static_cast<std::size_t>( moduleIndex ) >= modules.size( ) ) ) {
            out.title = QStringLiteral( "Invalid Module" );
            return out;
        }

        Omf::OmfModule const& module { modules[static_cast<std::size_t>( moduleIndex )] };
        out.title    = QStringLiteral( "Module: %1" ).arg( ResolveModuleDisplayName( module, static_cast<std::size_t>( moduleIndex ), settings.codePage ) );
        out.subtitle = QStringLiteral( "%1 record(s) | Library trailing padding: %2 byte(s)" )
            .arg( module.GetRecords( ).size( ) )
            .arg( module.GetTrailingLibraryPadding( ).size( ) );

        DecodedField segsField { QStringLiteral( "Segments" ), { }, { }, std::nullopt, { }, { } };
        DecodedField pubsField { QStringLiteral( "Public & Communal Definitions" ), { }, { }, std::nullopt, { }, { } };
        DecodedField extsField { QStringLiteral( "External Declarations" ), { }, { }, std::nullopt, { }, { } };

        auto const  recs   { module.GetRecords( ) };
        std::size_t segNum { 1u };
        for ( std::size_t r { }, limit { recs.size( ) }; r < limit; ++r ) {
            RecordLocation const loc { docIndex, moduleIndex, static_cast<int>( r ), false, false };
            if ( auto const* seg { recs[r]->As<Omf::OmfSegdefRecord>( ) }; seg ) {
                QString const segName { DecodeToQString( module.ResolveName( seg->GetSegmentNameIndex( ) ).value_or( "" ), settings.codePage ) };
                QString const clsName { DecodeToQString( module.ResolveName( seg->GetClassNameIndex( ) ).value_or( "" ), settings.codePage ) };
                segsField.children.push_back( DecodedField {
                    QStringLiteral( "#%1 %2" ).arg( segNum ).arg( segName.isEmpty( ) ? QStringLiteral( "<unnamed>" ) : segName ),
                    QStringLiteral( "Class \"%1\" | Len %2 | %3" ).arg( clsName, Hex32( seg->GetSegmentLength( ) ), seg->IsUse32( ) ? QStringLiteral( "USE32" ) : QStringLiteral( "USE16" ) ),
                    QStringLiteral( "Jump -> SEGDEF" ),
                    loc,
                    { },
                    { }
                } );
                ++segNum;
            } else if ( auto const* pub { recs[r]->As<Omf::OmfPubdefRecord>( ) }; pub ) {
                for ( auto const& sym : pub->GetSymbols( ) ) {
                    pubsField.children.push_back( DecodedField {
                        FormatSymbolForDisplay( sym.name, settings ),
                        QStringLiteral( "%1 | Seg#%2 + %3" ).arg( pub->IsLocal( ) ? QStringLiteral( "LPUBDEF" ) : QStringLiteral( "PUBDEF" ) ).arg( pub->GetBaseSegment( ).value ).arg( Hex32( sym.offset ) ),
                        QStringLiteral( "Jump -> record" ),
                        loc,
                        { },
                        { }
                    } );
                }
            } else if ( auto const* ext { recs[r]->As<Omf::OmfExtdefRecord>( ) }; ext ) {
                for ( auto const& sym : ext->GetSymbols( ) ) {
                    extsField.children.push_back( DecodedField {
                        FormatSymbolForDisplay( sym.name, settings ),
                        ext->IsLocal( ) ? QStringLiteral( "LEXTDEF" ) : QStringLiteral( "EXTDEF" ),
                        QStringLiteral( "Jump -> record" ),
                        loc,
                        { },
                        { }
                    } );
                }
            }
        }

        segsField.value = QStringLiteral( "%1 segment(s)" ).arg( segsField.children.size( ) );
        pubsField.value = QStringLiteral( "%1 symbol(s)" ).arg( pubsField.children.size( ) );
        extsField.value = QStringLiteral( "%1 external(s)" ).arg( extsField.children.size( ) );

        out.fields.push_back( std::move( segsField ) );
        out.fields.push_back( std::move( pubsField ) );
        out.fields.push_back( std::move( extsField ) );
        return out;
    }

    DecodedRecord RecordSchema::DecodeDocumentOverview(
        OmfDocument const&     document,
        DisplaySettings const& /*settings*/
    ) {
        DecodedRecord out;
        Omf::OmfFile const& f { document.GetFile( ) };
        out.title    = document.GetDisplayName( );
        out.subtitle = document.GetFilePath( ).isEmpty( ) ? QStringLiteral( "Unsaved in-memory document" ) : document.GetFilePath( );
        out.isDirty  = document.IsDirty( );

        out.fields.push_back( DecodedField {
            QStringLiteral( "Format" ),
            f.IsMsLibrary( ) ? QStringLiteral( "Microsoft / DOS .LIB Archive" )
                : ( f.IsIntelLibrary( ) ? QStringLiteral( "Intel OMF-86 Library" ) : QStringLiteral( "OMF Object File (.OBJ)" ) ),
            { },
            std::nullopt,
            { },
            { }
        } );
        out.fields.push_back( DecodedField { QStringLiteral( "Modules" ),                  QString::number( f.GetModules( ).size( ) ),                 { }, std::nullopt, { }, { } } );
        out.fields.push_back( DecodedField { QStringLiteral( "Total Records" ),            QString::number( f.GetRecords( ).size( ) ),                 { }, std::nullopt, { }, { } } );
        out.fields.push_back( DecodedField { QStringLiteral( "Original Size" ),            QStringLiteral( "%1 byte(s)" ).arg( document.GetOriginalBytes( ).size( ) ), { }, std::nullopt, { }, { } } );
        out.fields.push_back( DecodedField { QStringLiteral( "Checksum Warnings on Load" ), QString::number( document.GetLoadChecksumWarnings( ).size( ) ), { }, std::nullopt, { }, { } } );

        if ( auto const* hdr { f.GetMsLibHeader( ) }; hdr != nullptr ) {
            out.fields.push_back( DecodedField { QStringLiteral( "MS .LIB Page Size" ),   QStringLiteral( "%1 bytes" ).arg( hdr->GetPageSize( ) ), { }, std::nullopt, { }, { } } );
            out.fields.push_back( DecodedField { QStringLiteral( "MS .LIB Dict Offset" ), Hex32( hdr->GetDictionaryFileOffset( ) ), { }, std::nullopt, { }, { } } );
            out.fields.push_back( DecodedField { QStringLiteral( "MS .LIB Dict Blocks" ), QString::number( hdr->GetDictionaryBlockCount( ) ), { }, std::nullopt, { }, { } } );
            out.fields.push_back( DecodedField { QStringLiteral( "Case-Sensitive Dict" ), BoolStr( hdr->IsCaseSensitive( ) ), { }, std::nullopt, { }, { } } );
        }
        return out;
    }

    DecodedRecord RecordSchema::DecodeMsLibDictionary(
        OmfDocument const&     document,
        int const              docIndex,
        DisplaySettings const& settings
    ) {
        DecodedRecord out;
        auto const dictBytes { document.GetFile( ).GetTrailingLibraryDictionary( ) };
        out.title       = QStringLiteral( "MS-DOS .LIB Hashed Dictionary" );
        out.fileOffset  = document.ComputeMsLibDictionaryOffset( );
        out.payloadSize = dictBytes.size( );
        out.totalSize   = dictBytes.size( );
        out.subtitle    = QStringLiteral( "Offset %1 | %2 byte(s) | %3 block(s)" )
            .arg( Hex32( static_cast<std::uint32_t>( out.fileOffset ) ) )
            .arg( dictBytes.size( ) )
            .arg( dictBytes.size( ) / 512u );

        std::map<std::uint16_t, int> pageToModule;
        if ( auto const* hdr { document.GetFile( ).GetMsLibHeader( ) }; ( hdr != nullptr ) && ( hdr->GetPageSize( ) > 0u ) ) {
            std::uint16_t const pageSize { hdr->GetPageSize( ) };
            std::size_t         offset   { pageSize };
            auto const&         modules  { document.GetFile( ).GetModules( ) };
            for ( std::size_t m { }, limit { modules.size( ) }; m < limit; ++m ) {
                pageToModule[static_cast<std::uint16_t>( offset / pageSize )] = static_cast<int>( m );
                for ( auto const& rec : modules[m].GetRecords( ) ) {
                    offset += 4u + rec->GetRawPayload( ).size( );
                }
                offset += modules[m].GetTrailingLibraryPadding( ).size( );
            }
        }

        auto entries { Omf::OmfFile::ParseMsLibDictionary( dictBytes ) };
        std::ranges::sort( entries, []( auto const& a, auto const& b ) { return a.symbol < b.symbol; } );

        DecodedField tableField { QStringLiteral( "Indexed Public Symbols" ), QStringLiteral( "%1 symbol(s)" ).arg( entries.size( ) ), { }, std::nullopt, { }, { } };
        for ( auto const& e : entries ) {
            std::optional<RecordLocation> target;
            QString                       modDetail;
            if ( auto const it { pageToModule.find( e.modulePageNumber ) }; it != pageToModule.end( ) ) {
                int const modIdx { it->second };
                target    = RecordLocation { docIndex, modIdx, 0, false, false };
                modDetail = ResolveModuleDisplayName( document.GetFile( ).GetModules( )[static_cast<std::size_t>( modIdx )], static_cast<std::size_t>( modIdx ), settings.codePage );
            }
            tableField.children.push_back( DecodedField {
                FormatSymbolForDisplay( e.symbol, settings ),
                QStringLiteral( "Page %1 (%2)" ).arg( e.modulePageNumber ).arg( Hex16( e.modulePageNumber ) ),
                modDetail,
                target,
                { },
                { }
            } );
        }
        out.fields.push_back( std::move( tableField ) );
        return out;
    }

    //=========================================================================
    // Structured Field Editing (all 41 record classes)
    //=========================================================================

    bool RecordSchema::ApplyFieldEdit(
        Omf::OmfRecord&      record,
        FieldEditSpec const& spec,
        QVariant const&      newValue,
        Omf::CodePage const  codePage,
        QString* const       outError
    ) {
        if ( !spec.IsEditable( ) ) {
            return false;
        }

        auto const& k    { spec.fieldKey };
        int const   idx  { spec.itemIndex };
        auto        u32  { static_cast<std::uint32_t>( newValue.toUInt( ) ) };
        auto        u16  { static_cast<std::uint16_t>( u32 & 0xFFFFu ) };
        auto        u8   { static_cast<std::uint8_t>(  u32 & 0xFFu   ) };
        bool const  bVal { newValue.toBool( ) };

        try {
            if ( auto* r { record.As<Omf::OmfHeaderRecord>( ) }; r ) {
                if ( k == QStringLiteral( "isLibraryHeader" ) ) { r->SetIsLibraryHeader( bVal ); return true; }
                if ( k == QStringLiteral( "moduleName" ) ) {
                    auto enc { EncodeValidatedOmfString( newValue.toString( ), codePage, true, outError ) };
                    if ( !enc.has_value( ) ) { return false; }
                    r->SetModuleName( std::move( *enc ) );
                    return true;
                }
                return false;
            }
            if ( auto* r { record.As<Omf::OmfComentRecord>( ) }; r ) {
                if ( k == QStringLiteral( "noPurge" ) )      { r->SetNoPurge( bVal );     return true; }
                if ( k == QStringLiteral( "noList" ) )       { r->SetNoList( bVal );      return true; }
                if ( k == QStringLiteral( "commentClass" ) ) { r->SetCommentClass( u8 );  return true; }
                return false;
            }
            if ( auto* r { record.As<Omf::OmfModendRecord>( ) }; r ) {
                if ( k == QStringLiteral( "is32Bit" ) )      { r->SetIs32Bit( bVal );      return true; }
                if ( k == QStringLiteral( "isMainModule" ) ) { r->SetIsMainModule( bVal ); return true; }
                if ( std::holds_alternative<Omf::OmfModendRecord::AbsoluteStartAddress>( r->GetStartAddress( ) ) ) {
                    auto abs { std::get<Omf::OmfModendRecord::AbsoluteStartAddress>( r->GetStartAddress( ) ) };
                    if ( k == QStringLiteral( "startFrame" ) )  { abs.frameNumber = u16; r->SetStartAddress( abs ); return true; }
                    if ( k == QStringLiteral( "startOffset" ) ) { abs.offset      = u32; r->SetStartAddress( abs ); return true; }
                }
                return false;
            }
            if ( auto* r { record.As<Omf::OmfLnamesRecord>( ) }; r ) {
                if ( k == QStringLiteral( "isLocal" ) ) { r->SetIsLocal( bVal ); return true; }
                if ( ( k == QStringLiteral( "name" ) ) && ( idx >= 0 ) && ( static_cast<std::size_t>( idx ) < r->GetNames( ).size( ) ) ) {
                    auto enc { EncodeValidatedOmfString( newValue.toString( ), codePage, true, outError ) };
                    if ( !enc.has_value( ) ) { return false; }
                    r->SetName( static_cast<std::size_t>( idx ), std::move( *enc ) );
                    return true;
                }
                return false;
            }
            if ( auto* r { record.As<Omf::OmfSegdefRecord>( ) }; r ) {
                if ( k == QStringLiteral( "is32Bit" ) )          { r->SetIs32Bit( bVal ); return true; }
                if ( k == QStringLiteral( "alignment" ) )        { r->SetAlignment( static_cast<Omf::OmfSegdefRecord::Alignment>( u8 ) ); return true; }
                if ( k == QStringLiteral( "combination" ) )      { r->SetCombination( static_cast<Omf::OmfSegdefRecord::Combination>( u8 ) ); return true; }
                if ( k == QStringLiteral( "isBig" ) )            { r->SetMaxLength( bVal ); return true; }
                if ( k == QStringLiteral( "isUse32" ) )          { r->SetUse32( bVal ); return true; }
                if ( k == QStringLiteral( "absFrame" ) )         { r->SetAbsoluteAddress( u16, r->GetAbsoluteOffset( ).value_or( 0u ) ); return true; }
                if ( k == QStringLiteral( "absOffset" ) )        { r->SetAbsoluteAddress( r->GetAbsoluteFrame( ).value_or( 0u ), u8 ); return true; }
                if ( k == QStringLiteral( "segmentLength" ) )    { r->SetSegmentLength( u32 ); return true; }
                if ( k == QStringLiteral( "segmentNameIndex" ) ) { r->SetSegmentNameIndex( Omf::NameIndex { u16 } ); return true; }
                if ( k == QStringLiteral( "classNameIndex" ) )   { r->SetClassNameIndex(   Omf::NameIndex { u16 } ); return true; }
                if ( k == QStringLiteral( "overlayNameIndex" ) ) { r->SetOverlayNameIndex( Omf::NameIndex { u16 } ); return true; }
                return false;
            }
            if ( auto* r { record.As<Omf::OmfGrpdefRecord>( ) }; r ) {
                if ( k == QStringLiteral( "groupNameIndex" ) ) { r->SetGroupNameIndex( Omf::NameIndex { u16 } ); return true; }
                if ( ( k == QStringLiteral( "componentSegment" ) ) && ( idx >= 0 ) && ( static_cast<std::size_t>( idx ) < r->GetComponents( ).size( ) ) ) {
                    auto comps { r->GetComponents( ) };
                    comps[static_cast<std::size_t>( idx )].segmentIndex = Omf::SegmentIndex { u16 };
                    r->SetComponents( std::move( comps ) );
                    return true;
                }
                return false;
            }
            if ( auto* r { record.As<Omf::OmfPubdefRecord>( ) }; r ) {
                if ( k == QStringLiteral( "isLocal" ) )     { r->SetFormat( bVal, r->Is32Bit( ) ); return true; }
                if ( k == QStringLiteral( "is32Bit" ) )     { r->SetFormat( r->IsLocal( ), bVal ); return true; }
                if ( k == QStringLiteral( "baseGroup" ) )   { r->SetBaseGroup( Omf::GroupIndex { u16 } ); return true; }
                if ( k == QStringLiteral( "baseSegment" ) ) { r->SetBaseSegment( Omf::SegmentIndex { u16 } ); return true; }
                if ( k == QStringLiteral( "baseFrame" ) )   { r->SetBaseFrame( u16 ); return true; }
                if ( ( idx >= 0 ) && ( static_cast<std::size_t>( idx ) < r->GetSymbols( ).size( ) ) ) {
                    auto syms { r->GetSymbols( ) };
                    auto& sym { syms[static_cast<std::size_t>( idx )] };
                    if ( k == QStringLiteral( "symName" ) ) {
                        auto enc { EncodeValidatedOmfString( newValue.toString( ), codePage, true, outError ) };
                        if ( !enc.has_value( ) ) { return false; }
                        sym.name = std::move( *enc );
                        r->SetSymbols( std::move( syms ) );
                        return true;
                    }
                    if ( k == QStringLiteral( "symOffset" ) ) { sym.offset = u32; r->SetSymbols( std::move( syms ) ); return true; }
                    if ( k == QStringLiteral( "symType" ) )   { sym.typeIndex = Omf::TypeIndex { u16 }; r->SetSymbols( std::move( syms ) ); return true; }
                }
                return false;
            }
            if ( auto* r { record.As<Omf::OmfExtdefRecord>( ) }; r ) {
                if ( k == QStringLiteral( "isLocal" ) ) { r->SetIsLocal( bVal, r->Is32Bit( ) ); return true; }
                if ( ( idx >= 0 ) && ( static_cast<std::size_t>( idx ) < r->GetSymbols( ).size( ) ) ) {
                    auto syms { r->GetSymbols( ) };
                    auto& sym { syms[static_cast<std::size_t>( idx )] };
                    if ( k == QStringLiteral( "symName" ) ) {
                        auto enc { EncodeValidatedOmfString( newValue.toString( ), codePage, true, outError ) };
                        if ( !enc.has_value( ) ) { return false; }
                        sym.name = std::move( *enc );
                        r->SetSymbols( std::move( syms ) );
                        return true;
                    }
                    if ( k == QStringLiteral( "symType" ) ) { sym.typeIndex = Omf::TypeIndex { u16 }; r->SetSymbols( std::move( syms ) ); return true; }
                }
                return false;
            }
            if ( auto* r { record.As<Omf::OmfCextdefRecord>( ) }; r ) {
                if ( ( idx >= 0 ) && ( static_cast<std::size_t>( idx ) < r->GetExternals( ).size( ) ) ) {
                    auto exts { r->GetExternals( ) };
                    if ( k == QStringLiteral( "extNameIndex" ) ) { exts[static_cast<std::size_t>( idx )].logicalNameIndex = Omf::NameIndex { u16 }; r->SetExternals( std::move( exts ) ); return true; }
                    if ( k == QStringLiteral( "extType" ) )      { exts[static_cast<std::size_t>( idx )].typeIndex        = Omf::TypeIndex { u16 }; r->SetExternals( std::move( exts ) ); return true; }
                }
                return false;
            }
            if ( auto* r { record.As<Omf::OmfComdefRecord>( ) }; r ) {
                if ( k == QStringLiteral( "isLocal" ) ) { r->SetIsLocal( bVal ); return true; }
                if ( ( idx >= 0 ) && ( static_cast<std::size_t>( idx ) < r->GetSymbols( ).size( ) ) ) {
                    auto syms { r->GetSymbols( ) };
                    auto& sym { syms[static_cast<std::size_t>( idx )] };
                    if ( k == QStringLiteral( "symName" ) ) {
                        auto enc { EncodeValidatedOmfString( newValue.toString( ), codePage, true, outError ) };
                        if ( !enc.has_value( ) ) { return false; }
                        sym.name = std::move( *enc );
                        r->SetSymbols( std::move( syms ) );
                        return true;
                    }
                    if ( k == QStringLiteral( "symDataType" ) )  { sym.dataSegmentType = u8;  r->SetSymbols( std::move( syms ) ); return true; }
                    if ( k == QStringLiteral( "symElemCount" ) ) { sym.elementCount    = u32; r->SetSymbols( std::move( syms ) ); return true; }
                    if ( k == QStringLiteral( "symElemSize" ) )  { sym.elementSize     = u32; r->SetSymbols( std::move( syms ) ); return true; }
                    if ( k == QStringLiteral( "symType" ) )      { sym.typeIndex       = Omf::TypeIndex { u16 }; r->SetSymbols( std::move( syms ) ); return true; }
                }
                return false;
            }
            if ( auto* r { record.As<Omf::OmfLedataRecord>( ) }; r ) {
                if ( k == QStringLiteral( "is32Bit" ) )      { r->SetIs32Bit( bVal ); return true; }
                if ( k == QStringLiteral( "segmentIndex" ) ) { r->SetSegmentIndex( Omf::SegmentIndex { u16 } ); return true; }
                if ( k == QStringLiteral( "dataOffset" ) )   { r->SetDataOffset( u32 ); return true; }
                return false;
            }
            if ( auto* r { record.As<Omf::OmfLidataRecord>( ) }; r ) {
                if ( k == QStringLiteral( "is32Bit" ) )      { r->SetIs32Bit( bVal ); return true; }
                if ( k == QStringLiteral( "segmentIndex" ) ) { r->SetSegmentIndex( Omf::SegmentIndex { u16 } ); return true; }
                if ( k == QStringLiteral( "dataOffset" ) )   { r->SetDataOffset( u32 ); return true; }
                return false;
            }
            if ( auto* r { record.As<Omf::OmfFixuppRecord>( ) }; r ) {
                if ( k == QStringLiteral( "is32Bit" ) ) { r->SetIs32Bit( bVal ); return true; }
                if ( ( idx >= 0 ) && ( static_cast<std::size_t>( idx ) < r->GetSubrecords( ).size( ) ) ) {
                    auto subs { r->GetSubrecords( ) };
                    auto& sub { subs[static_cast<std::size_t>( idx )] };
                    if ( std::holds_alternative<Omf::OmfFixuppRecord::ThreadSubrecord>( sub ) ) {
                        auto& ts { std::get<Omf::OmfFixuppRecord::ThreadSubrecord>( sub ) };
                        if ( k == QStringLiteral( "subIsFrame" ) )   { ts.isFrameThread = bVal; r->SetSubrecords( std::move( subs ) ); return true; }
                        if ( k == QStringLiteral( "subThreadNum" ) ) { ts.threadNumber  = static_cast<std::uint8_t>( u8 & 0x03u ); r->SetSubrecords( std::move( subs ) ); return true; }
                        if ( k == QStringLiteral( "subMethod" ) )    { ts.method        = static_cast<std::uint8_t>( u8 & 0x07u ); r->SetSubrecords( std::move( subs ) ); return true; }
                        if ( k == QStringLiteral( "subIndex" ) )     { ts.index         = u16;  r->SetSubrecords( std::move( subs ) ); return true; }
                    } else {
                        auto& fs { std::get<Omf::OmfFixuppRecord::FixupSubrecord>( sub ) };
                        if ( k == QStringLiteral( "fixSegRel" ) )   { fs.isSegmentRelative = bVal; r->SetSubrecords( std::move( subs ) ); return true; }
                        if ( k == QStringLiteral( "fixLocation" ) ) { fs.location = static_cast<Omf::FixupLocationType>( u8 ); r->SetSubrecords( std::move( subs ) ); return true; }
                        if ( k == QStringLiteral( "fixOffset" ) )   { fs.dataRecordOffset = static_cast<std::uint16_t>( u16 & 0x03FFu ); r->SetSubrecords( std::move( subs ) ); return true; }
                    }
                }
                return false;
            }
            if ( auto* r { record.As<Omf::OmfComdatRecord>( ) }; r ) {
                if ( k == QStringLiteral( "is32Bit" ) )           { r->SetIs32Bit( bVal ); return true; }
                if ( k == QStringLiteral( "publicNameIndex" ) )   { r->SetPublicNameIndex( Omf::NameIndex { u16 } ); return true; }
                if ( k == QStringLiteral( "flags" ) )             { r->SetFlags( u8 ); return true; }
                if ( k == QStringLiteral( "selectionCriteria" ) ) { r->SetSelectionCriteria( static_cast<Omf::OmfComdatRecord::SelectionCriteria>( u8 ) ); return true; }
                if ( k == QStringLiteral( "allocationType" ) )    { r->SetAllocationType( static_cast<Omf::OmfComdatRecord::AllocationType>( u8 ) ); return true; }
                if ( k == QStringLiteral( "alignment" ) )         { r->SetAlignment( static_cast<Omf::OmfSegdefRecord::Alignment>( u8 ) ); return true; }
                if ( k == QStringLiteral( "dataOffset" ) )        { r->SetDataOffset( u32 ); return true; }
                if ( k == QStringLiteral( "typeIndex" ) )         { r->SetTypeIndex( Omf::TypeIndex { u16 } ); return true; }
                if ( k == QStringLiteral( "baseGroup" ) )         { r->SetExplicitBase( Omf::GroupIndex { u16 }, r->GetPublicBaseSegment( ), r->GetPublicBaseFrame( ) ); return true; }
                if ( k == QStringLiteral( "baseSegment" ) )       { r->SetExplicitBase( r->GetPublicBaseGroup( ), Omf::SegmentIndex { u16 }, r->GetPublicBaseFrame( ) ); return true; }
                return false;
            }
            if ( auto* r { record.As<Omf::OmfAliasRecord>( ) }; r ) {
                if ( ( idx >= 0 ) && ( static_cast<std::size_t>( idx ) < r->GetAliases( ).size( ) ) ) {
                    auto aliases { r->GetAliases( ) };
                    auto enc { EncodeValidatedOmfString( newValue.toString( ), codePage, true, outError ) };
                    if ( !enc.has_value( ) ) { return false; }
                    if ( k == QStringLiteral( "aliasName" ) )      { aliases[static_cast<std::size_t>( idx )].aliasName      = std::move( *enc ); r->SetAliases( std::move( aliases ) ); return true; }
                    if ( k == QStringLiteral( "substituteName" ) ) { aliases[static_cast<std::size_t>( idx )].substituteName = std::move( *enc ); r->SetAliases( std::move( aliases ) ); return true; }
                }
                return false;
            }
            if ( auto* r { record.As<Omf::OmfLinnumRecord>( ) }; r ) {
                if ( k == QStringLiteral( "is32Bit" ) )     { r->SetIs32Bit( bVal ); return true; }
                if ( k == QStringLiteral( "baseGroup" ) )   { r->SetBaseGroup( Omf::GroupIndex { u16 } ); return true; }
                if ( k == QStringLiteral( "baseSegment" ) ) { r->SetBaseSegment( Omf::SegmentIndex { u16 } ); return true; }
                if ( ( idx >= 0 ) && ( static_cast<std::size_t>( idx ) < r->GetEntries( ).size( ) ) ) {
                    auto entries { r->GetEntries( ) };
                    if ( k == QStringLiteral( "lineNum" ) ) { entries[static_cast<std::size_t>( idx )].lineNumber = u16; r->SetEntries( std::move( entries ) ); return true; }
                    if ( k == QStringLiteral( "lineOff" ) ) { entries[static_cast<std::size_t>( idx )].offset     = u32; r->SetEntries( std::move( entries ) ); return true; }
                }
                return false;
            }
            if ( auto* r { record.As<Omf::OmfLinsymRecord>( ) }; r ) {
                if ( k == QStringLiteral( "is32Bit" ) )         { r->SetIs32Bit( bVal ); return true; }
                if ( k == QStringLiteral( "flags" ) )           { r->SetFlags( u8 ); return true; }
                if ( k == QStringLiteral( "symbolNameIndex" ) ) { r->SetSymbolNameIndex( Omf::NameIndex { u16 } ); return true; }
                if ( ( idx >= 0 ) && ( static_cast<std::size_t>( idx ) < r->GetEntries( ).size( ) ) ) {
                    auto entries { r->GetEntries( ) };
                    if ( k == QStringLiteral( "lineNum" ) ) { entries[static_cast<std::size_t>( idx )].lineNumber = u16; r->SetEntries( std::move( entries ) ); return true; }
                    if ( k == QStringLiteral( "lineOff" ) ) { entries[static_cast<std::size_t>( idx )].offset     = u32; r->SetEntries( std::move( entries ) ); return true; }
                }
                return false;
            }
            if ( auto* r { record.As<Omf::OmfLocsymRecord>( ) }; r ) {
                if ( k == QStringLiteral( "is32Bit" ) )     { r->SetIs32Bit( bVal ); return true; }
                if ( k == QStringLiteral( "baseGroup" ) )   { r->SetBaseGroup( Omf::GroupIndex { u16 } ); return true; }
                if ( k == QStringLiteral( "baseSegment" ) ) { r->SetBaseSegment( Omf::SegmentIndex { u16 } ); return true; }
                if ( ( idx >= 0 ) && ( static_cast<std::size_t>( idx ) < r->GetSymbols( ).size( ) ) ) {
                    auto syms { r->GetSymbols( ) };
                    auto& sym { syms[static_cast<std::size_t>( idx )] };
                    if ( k == QStringLiteral( "symName" ) ) {
                        auto enc { EncodeValidatedOmfString( newValue.toString( ), codePage, true, outError ) };
                        if ( !enc.has_value( ) ) { return false; }
                        sym.name = std::move( *enc );
                        r->SetSymbols( std::move( syms ) );
                        return true;
                    }
                    if ( k == QStringLiteral( "symOffset" ) ) { sym.offset = u32; r->SetSymbols( std::move( syms ) ); return true; }
                    if ( k == QStringLiteral( "symType" ) )   { sym.typeIndex = Omf::TypeIndex { u16 }; r->SetSymbols( std::move( syms ) ); return true; }
                }
                return false;
            }
            if ( auto* r { record.As<Omf::OmfTypdefRecord>( ) }; r ) {
                if ( k == QStringLiteral( "typeName" ) ) {
                    auto enc { EncodeValidatedOmfString( newValue.toString( ), codePage, true, outError ) };
                    if ( !enc.has_value( ) ) { return false; }
                    r->SetTypeName( std::move( *enc ) );
                    return true;
                }
                return false;
            }
            if ( auto* r { record.As<Omf::OmfBakpatRecord>( ) }; r ) {
                if ( k == QStringLiteral( "is32Bit" ) )      { r->SetIs32Bit( bVal ); return true; }
                if ( k == QStringLiteral( "segmentIndex" ) ) { r->SetSegmentIndex( Omf::SegmentIndex { u16 } ); return true; }
                if ( k == QStringLiteral( "locationType" ) ) { r->SetLocationType( static_cast<Omf::FixupLocationType>( u8 ) ); return true; }
                if ( ( idx >= 0 ) && ( static_cast<std::size_t>( idx ) < r->GetEntries( ).size( ) ) ) {
                    auto entries { r->GetEntries( ) };
                    if ( k == QStringLiteral( "bpOffset" ) ) { entries[static_cast<std::size_t>( idx )].offset = u32; r->SetEntries( std::move( entries ) ); return true; }
                    if ( k == QStringLiteral( "bpValue" ) )  { entries[static_cast<std::size_t>( idx )].value  = u32; r->SetEntries( std::move( entries ) ); return true; }
                }
                return false;
            }
            if ( auto* r { record.As<Omf::OmfNbkpatRecord>( ) }; r ) {
                if ( k == QStringLiteral( "is32Bit" ) )         { r->SetIs32Bit( bVal ); return true; }
                if ( k == QStringLiteral( "locationType" ) )    { r->SetLocationType( static_cast<Omf::FixupLocationType>( u8 ) ); return true; }
                if ( k == QStringLiteral( "publicNameIndex" ) ) { r->SetPublicNameIndex( Omf::NameIndex { u16 } ); return true; }
                if ( ( idx >= 0 ) && ( static_cast<std::size_t>( idx ) < r->GetEntries( ).size( ) ) ) {
                    auto entries { r->GetEntries( ) };
                    if ( k == QStringLiteral( "bpOffset" ) ) { entries[static_cast<std::size_t>( idx )].offset = u32; r->SetEntries( std::move( entries ) ); return true; }
                    if ( k == QStringLiteral( "bpValue" ) )  { entries[static_cast<std::size_t>( idx )].value  = u32; r->SetEntries( std::move( entries ) ); return true; }
                }
                return false;
            }
            if ( auto* r { record.As<Omf::OmfVernumRecord>( ) }; r ) {
                if ( k == QStringLiteral( "version" ) ) {
                    auto enc { EncodeValidatedOmfString( newValue.toString( ), codePage, false, outError ) };
                    if ( !enc.has_value( ) ) { return false; }
                    r->SetVersion( std::move( *enc ) );
                    return true;
                }
                return false;
            }
            if ( auto* r { record.As<Omf::OmfVendextRecord>( ) }; r ) {
                if ( k == QStringLiteral( "subtype" ) ) { r->SetSubtype( u16 ); return true; }
                return false;
            }
            if ( auto* r { record.As<Omf::OmfRheadrRecord>( ) }; r ) {
                if ( k == QStringLiteral( "moduleName" ) ) {
                    auto enc { EncodeValidatedOmfString( newValue.toString( ), codePage, true, outError ) };
                    if ( !enc.has_value( ) ) { return false; }
                    r->SetModuleName( std::move( *enc ) );
                    return true;
                }
                if ( k == QStringLiteral( "moduleType" ) ) { r->SetModuleType( u8 ); return true; }
                return false;
            }
            if ( auto* r { record.As<Omf::OmfOvldefRecord>( ) }; r ) {
                if ( k == QStringLiteral( "overlayName" ) ) {
                    auto enc { EncodeValidatedOmfString( newValue.toString( ), codePage, true, outError ) };
                    if ( !enc.has_value( ) ) { return false; }
                    r->SetOverlayName( std::move( *enc ) );
                    return true;
                }
                if ( k == QStringLiteral( "locBlock" ) )  { r->SetLocation( u16, r->GetLocationByteOffset( ) ); return true; }
                if ( k == QStringLiteral( "locOffset" ) ) { r->SetLocation( r->GetLocationBlock( ), u16 );      return true; }
                return false;
            }
            if ( auto* r { record.As<Omf::OmfEndrecRecord>( ) }; r ) {
                if ( k == QStringLiteral( "endType" ) ) { r->SetEndType( static_cast<Omf::OmfEndrecRecord::EndType>( u8 ) ); return true; }
                return false;
            }
            if ( auto* r { record.As<Omf::OmfBlkdefRecord>( ) }; r ) {
                if ( k == QStringLiteral( "is32Bit" ) )     { r->SetIs32Bit( bVal ); return true; }
                if ( k == QStringLiteral( "blockName" ) ) {
                    auto enc { EncodeValidatedOmfString( newValue.toString( ), codePage, true, outError ) };
                    if ( !enc.has_value( ) ) { return false; }
                    r->SetBlockName( std::move( *enc ) );
                    return true;
                }
                if ( k == QStringLiteral( "baseGroup" ) )   { r->SetBase( Omf::GroupIndex { u16 }, r->GetBaseSegment( ), r->GetBaseFrame( ) ); return true; }
                if ( k == QStringLiteral( "baseSegment" ) ) { r->SetBase( r->GetBaseGroup( ), Omf::SegmentIndex { u16 }, r->GetBaseFrame( ) ); return true; }
                if ( k == QStringLiteral( "blockOffset" ) ) { r->SetBlockOffset( u32 ); return true; }
                if ( k == QStringLiteral( "blockLength" ) ) { r->SetBlockLength( u32 ); return true; }
                if ( k == QStringLiteral( "procFlags" ) )   { r->SetProcedureFlags( u8 ); return true; }
                if ( k == QStringLiteral( "typeIndex" ) )   { r->SetTypeIndex( Omf::TypeIndex { u16 } ); return true; }
                return false;
            }
            if ( auto* r { record.As<Omf::OmfBlkendRecord>( ) }; r ) {
                if ( k == QStringLiteral( "is32Bit" ) ) { r->SetIs32Bit( bVal ); return true; }
                return false;
            }
            if ( auto* r { record.As<Omf::OmfDebsymRecord>( ) }; r ) {
                if ( k == QStringLiteral( "frameMethod" ) ) { r->SetFrameMethod( u8 ); return true; }
                if ( ( idx >= 0 ) && ( static_cast<std::size_t>( idx ) < r->GetSymbols( ).size( ) ) ) {
                    auto syms { r->GetSymbols( ) };
                    if ( k == QStringLiteral( "symName" ) ) {
                        auto enc { EncodeValidatedOmfString( newValue.toString( ), codePage, true, outError ) };
                        if ( !enc.has_value( ) ) { return false; }
                        syms[static_cast<std::size_t>( idx )].name = std::move( *enc );
                        r->SetSymbols( std::move( syms ) );
                        return true;
                    }
                    if ( k == QStringLiteral( "symOffset" ) ) { syms[static_cast<std::size_t>( idx )].offset = u32; r->SetSymbols( std::move( syms ) ); return true; }
                }
                return false;
            }
            if ( auto* r { record.As<Omf::OmfPedataRecord>( ) }; r ) {
                if ( k == QStringLiteral( "frameNumber" ) ) { r->SetFrameNumber( u16 ); return true; }
                if ( k == QStringLiteral( "offset" ) )      { r->SetOffset( u8 );       return true; }
                return false;
            }
            if ( auto* r { record.As<Omf::OmfPidataRecord>( ) }; r ) {
                if ( k == QStringLiteral( "frameNumber" ) ) { r->SetFrameNumber( u16 ); return true; }
                if ( k == QStringLiteral( "offset" ) )      { r->SetOffset( u8 );       return true; }
                return false;
            }
            if ( auto* r { record.As<Omf::OmfLibhedRecord>( ) }; r ) {
                if ( k == QStringLiteral( "moduleCount" ) ) { r->SetModuleCount( u32 ); return true; }
                if ( k == QStringLiteral( "dictBlock" ) )   { r->SetDictionaryLocation( u16, r->GetDictionaryByteOffset( ) ); return true; }
                if ( k == QStringLiteral( "dictOffset" ) )  { r->SetDictionaryLocation( r->GetDictionaryBlockNumber( ), u16 ); return true; }
                if ( k == QStringLiteral( "flags" ) )       { r->SetFlags( u8 ); return true; }
                return false;
            }
            if ( auto* r { record.As<Omf::OmfLibnamRecord>( ) }; r ) {
                if ( ( k == QStringLiteral( "modName" ) ) && ( idx >= 0 ) && ( static_cast<std::size_t>( idx ) < r->GetModuleNames( ).size( ) ) ) {
                    auto enc { EncodeValidatedOmfString( newValue.toString( ), codePage, true, outError ) };
                    if ( !enc.has_value( ) ) { return false; }
                    auto names { r->GetModuleNames( ) };
                    names[static_cast<std::size_t>( idx )] = std::move( *enc );
                    r->SetModuleNames( std::move( names ) );
                    return true;
                }
                return false;
            }
            if ( auto* r { record.As<Omf::OmfLiblocRecord>( ) }; r ) {
                if ( ( idx >= 0 ) && ( static_cast<std::size_t>( idx ) < r->GetLocations( ).size( ) ) ) {
                    auto locs { r->GetLocations( ) };
                    if ( k == QStringLiteral( "locBlock" ) )  { locs[static_cast<std::size_t>( idx )].blockNumber = u16; r->SetLocations( std::move( locs ) ); return true; }
                    if ( k == QStringLiteral( "locOffset" ) ) { locs[static_cast<std::size_t>( idx )].byteOffset  = u16; r->SetLocations( std::move( locs ) ); return true; }
                }
                return false;
            }
            if ( auto* r { record.As<Omf::OmfMsLibHeaderRecord>( ) }; r ) {
                if ( k == QStringLiteral( "pageSize" ) )      { r->SetPageSize( u16 ); return true; }
                if ( k == QStringLiteral( "caseSensitive" ) ) {
                    std::uint8_t const newFlags { static_cast<std::uint8_t>( bVal ? ( r->GetFlags( ) | 0x01u ) : ( r->GetFlags( ) & ~0x01u ) ) };
                    r->SetFlags( newFlags );
                    return true;
                }
                return false;
            }
            if ( auto* r { record.As<Omf::OmfUnknownRecord>( ) }; r ) {
                if ( k == QStringLiteral( "opcode" ) ) { r->SetRecordType( static_cast<Omf::RecordType>( u8 ) ); return true; }
                return false;
            }
        } catch ( std::exception const& ex ) {
            if ( outError != nullptr ) { *outError = QString::fromUtf8( ex.what( ) ); }
            return false;
        }
        return false;
    }

    //=========================================================================
    // Repeating List Entry Mutations (Add / Remove / Move)
    //=========================================================================

    bool RecordSchema::AddListEntry( Omf::OmfRecord& record, QString const& listKey, QString* const outError ) {
        try {
            if ( auto* r { record.As<Omf::OmfLnamesRecord>( ) }; r && ( listKey == QStringLiteral( "names" ) ) ) {
                r->AddName( "NEW_NAME" );
                return true;
            }
            if ( auto* r { record.As<Omf::OmfGrpdefRecord>( ) }; r && ( listKey == QStringLiteral( "components" ) ) ) {
                r->AddComponent( Omf::OmfGrpdefRecord::Component { 0xFFu, Omf::SegmentIndex { 1u } } );
                return true;
            }
            if ( auto* r { record.As<Omf::OmfPubdefRecord>( ) }; r && ( listKey == QStringLiteral( "symbols" ) ) ) {
                r->AddSymbol( Omf::OmfPubdefRecord::PublicSymbol { "_new_symbol", 0u, Omf::TypeIndex { 0u } } );
                return true;
            }
            if ( auto* r { record.As<Omf::OmfExtdefRecord>( ) }; r && ( listKey == QStringLiteral( "symbols" ) ) ) {
                r->AddSymbol( Omf::OmfExtdefRecord::ExternalSymbol { "_new_extern", Omf::TypeIndex { 0u } } );
                return true;
            }
            if ( auto* r { record.As<Omf::OmfCextdefRecord>( ) }; r && ( listKey == QStringLiteral( "externals" ) ) ) {
                r->AddExternal( Omf::OmfCextdefRecord::ComdatExternal { Omf::NameIndex { 1u }, Omf::TypeIndex { 0u } } );
                return true;
            }
            if ( auto* r { record.As<Omf::OmfComdefRecord>( ) }; r && ( listKey == QStringLiteral( "symbols" ) ) ) {
                r->AddSymbol( Omf::OmfComdefRecord::CommunalSymbol { "_new_communal", Omf::TypeIndex { 0u }, 0x62u, 4u, 1u } );
                return true;
            }
            if ( auto* r { record.As<Omf::OmfFixuppRecord>( ) }; r && ( listKey == QStringLiteral( "subrecords" ) ) ) {
                Omf::OmfFixuppRecord::FixupSubrecord fs;
                fs.isSegmentRelative           = true;
                fs.location                    = Omf::FixupLocationType::Offset16;
                fs.dataRecordOffset            = 0u;
                fs.target.frameMethodOrThread  = static_cast<std::uint8_t>( Omf::FrameMethod::TargetSeg );
                fs.target.targetMethodOrThread = static_cast<std::uint8_t>( Omf::TargetMethod::SegmentNoDisp );
                fs.target.targetDatum          = 1u;
                r->AddSubrecord( fs );
                return true;
            }
            if ( auto* r { record.As<Omf::OmfAliasRecord>( ) }; r && ( listKey == QStringLiteral( "aliases" ) ) ) {
                r->AddAlias( Omf::OmfAliasRecord::AliasEntry { "_alias_sym", "_target_sym" } );
                return true;
            }
            if ( auto* r { record.As<Omf::OmfLinnumRecord>( ) }; r && ( listKey == QStringLiteral( "entries" ) ) ) {
                r->AddEntry( Omf::OmfLinnumRecord::LineNumberEntry { 1u, 0u } );
                return true;
            }
            if ( auto* r { record.As<Omf::OmfLinsymRecord>( ) }; r && ( listKey == QStringLiteral( "entries" ) ) ) {
                auto entries { r->GetEntries( ) };
                entries.push_back( Omf::OmfLinnumRecord::LineNumberEntry { 1u, 0u } );
                r->SetEntries( std::move( entries ) );
                return true;
            }
            if ( auto* r { record.As<Omf::OmfLocsymRecord>( ) }; r && ( listKey == QStringLiteral( "symbols" ) ) ) {
                auto syms { r->GetSymbols( ) };
                syms.push_back( Omf::OmfPubdefRecord::PublicSymbol { "_local_sym", 0u, Omf::TypeIndex { 0u } } );
                r->SetSymbols( std::move( syms ) );
                return true;
            }
            if ( auto* r { record.As<Omf::OmfBakpatRecord>( ) }; r && ( listKey == QStringLiteral( "entries" ) ) ) {
                auto entries { r->GetEntries( ) };
                entries.push_back( Omf::OmfBakpatRecord::BackpatchEntry { 0u, 0u } );
                r->SetEntries( std::move( entries ) );
                return true;
            }
            if ( auto* r { record.As<Omf::OmfNbkpatRecord>( ) }; r && ( listKey == QStringLiteral( "entries" ) ) ) {
                auto entries { r->GetEntries( ) };
                entries.push_back( Omf::OmfBakpatRecord::BackpatchEntry { 0u, 0u } );
                r->SetEntries( std::move( entries ) );
                return true;
            }
            if ( auto* r { record.As<Omf::OmfLidataRecord>( ) }; r && ( listKey == QStringLiteral( "blocks" ) ) ) {
                auto blocks { r->GetBlocks( ) };
                Omf::OmfLidataRecord::IteratedDataBlock b;
                b.repeatCount = 1u;
                b.content     = std::vector<std::byte> { std::byte { 0x00 } };
                blocks.push_back( std::move( b ) );
                r->SetBlocks( std::move( blocks ) );
                return true;
            }
            if ( auto* r { record.As<Omf::OmfDebsymRecord>( ) }; r && ( listKey == QStringLiteral( "symbols" ) ) ) {
                auto syms { r->GetSymbols( ) };
                syms.push_back( Omf::OmfPubdefRecord::PublicSymbol { "_debug_sym", 0u, Omf::TypeIndex { 0u } } );
                r->SetSymbols( std::move( syms ) );
                return true;
            }
            if ( auto* r { record.As<Omf::OmfLibnamRecord>( ) }; r && ( listKey == QStringLiteral( "moduleNames" ) ) ) {
                r->AddModuleName( "NEWMOD" );
                return true;
            }
            if ( auto* r { record.As<Omf::OmfLiblocRecord>( ) }; r && ( listKey == QStringLiteral( "locations" ) ) ) {
                r->AddLocation( Omf::OmfLiblocRecord::ModuleLocation { 0u, 0u } );
                return true;
            }
            if ( auto* r { record.As<Omf::OmfLibdicRecord>( ) }; r && ( listKey == QStringLiteral( "groups" ) ) ) {
                auto groups { r->GetModulePublicGroups( ) };
                groups.emplace_back( );
                r->SetModulePublicGroups( std::move( groups ) );
                return true;
            }
        } catch ( std::exception const& ex ) {
            if ( outError != nullptr ) { *outError = QString::fromUtf8( ex.what( ) ); }
            return false;
        }
        return false;
    }

    bool RecordSchema::RemoveListEntry( Omf::OmfRecord& record, QString const& listKey, int const itemIndex, QString* const outError ) {
        if ( itemIndex < 0 ) {
            return false;
        }
        auto const idx { static_cast<std::size_t>( itemIndex ) };

        auto removeFrom = [&]( auto vec, auto setter ) -> bool {
            if ( idx >= vec.size( ) ) { return false; }
            vec.erase( vec.begin( ) + static_cast<std::ptrdiff_t>( idx ) );
            setter( std::move( vec ) );
            return true;
        };

        try {
            if ( auto* r { record.As<Omf::OmfLnamesRecord>( ) };  r && ( listKey == QStringLiteral( "names" ) ) )       { return removeFrom( r->GetNames( ),              [r]( auto v ) { r->SetNames( std::move( v ) );              } ); }
            if ( auto* r { record.As<Omf::OmfGrpdefRecord>( ) };  r && ( listKey == QStringLiteral( "components" ) ) )  { return removeFrom( r->GetComponents( ),         [r]( auto v ) { r->SetComponents( std::move( v ) );         } ); }
            if ( auto* r { record.As<Omf::OmfPubdefRecord>( ) };  r && ( listKey == QStringLiteral( "symbols" ) ) )     { return removeFrom( r->GetSymbols( ),            [r]( auto v ) { r->SetSymbols( std::move( v ) );            } ); }
            if ( auto* r { record.As<Omf::OmfExtdefRecord>( ) };  r && ( listKey == QStringLiteral( "symbols" ) ) )     { return removeFrom( r->GetSymbols( ),            [r]( auto v ) { r->SetSymbols( std::move( v ) );            } ); }
            if ( auto* r { record.As<Omf::OmfCextdefRecord>( ) }; r && ( listKey == QStringLiteral( "externals" ) ) )   { return removeFrom( r->GetExternals( ),          [r]( auto v ) { r->SetExternals( std::move( v ) );          } ); }
            if ( auto* r { record.As<Omf::OmfComdefRecord>( ) };  r && ( listKey == QStringLiteral( "symbols" ) ) )     { return removeFrom( r->GetSymbols( ),            [r]( auto v ) { r->SetSymbols( std::move( v ) );            } ); }
            if ( auto* r { record.As<Omf::OmfFixuppRecord>( ) };  r && ( listKey == QStringLiteral( "subrecords" ) ) )  { return removeFrom( r->GetSubrecords( ),         [r]( auto v ) { r->SetSubrecords( std::move( v ) );         } ); }
            if ( auto* r { record.As<Omf::OmfAliasRecord>( ) };   r && ( listKey == QStringLiteral( "aliases" ) ) )     { return removeFrom( r->GetAliases( ),            [r]( auto v ) { r->SetAliases( std::move( v ) );            } ); }
            if ( auto* r { record.As<Omf::OmfLinnumRecord>( ) };  r && ( listKey == QStringLiteral( "entries" ) ) )     { return removeFrom( r->GetEntries( ),            [r]( auto v ) { r->SetEntries( std::move( v ) );            } ); }
            if ( auto* r { record.As<Omf::OmfLinsymRecord>( ) };  r && ( listKey == QStringLiteral( "entries" ) ) )     { return removeFrom( r->GetEntries( ),            [r]( auto v ) { r->SetEntries( std::move( v ) );            } ); }
            if ( auto* r { record.As<Omf::OmfLocsymRecord>( ) };  r && ( listKey == QStringLiteral( "symbols" ) ) )     { return removeFrom( r->GetSymbols( ),            [r]( auto v ) { r->SetSymbols( std::move( v ) );            } ); }
            if ( auto* r { record.As<Omf::OmfBakpatRecord>( ) };  r && ( listKey == QStringLiteral( "entries" ) ) )     { return removeFrom( r->GetEntries( ),            [r]( auto v ) { r->SetEntries( std::move( v ) );            } ); }
            if ( auto* r { record.As<Omf::OmfNbkpatRecord>( ) };  r && ( listKey == QStringLiteral( "entries" ) ) )     { return removeFrom( r->GetEntries( ),            [r]( auto v ) { r->SetEntries( std::move( v ) );            } ); }
            if ( auto* r { record.As<Omf::OmfLidataRecord>( ) };  r && ( listKey == QStringLiteral( "blocks" ) ) )      { return removeFrom( r->GetBlocks( ),             [r]( auto v ) { r->SetBlocks( std::move( v ) );             } ); }
            if ( auto* r { record.As<Omf::OmfRidataRecord>( ) };  r && ( listKey == QStringLiteral( "blocks" ) ) )      { return removeFrom( r->GetBlocks( ),             [r]( auto v ) { r->SetBlocks( std::move( v ) );             } ); }
            if ( auto* r { record.As<Omf::OmfPidataRecord>( ) };  r && ( listKey == QStringLiteral( "blocks" ) ) )      { return removeFrom( r->GetBlocks( ),             [r]( auto v ) { r->SetBlocks( std::move( v ) );             } ); }
            if ( auto* r { record.As<Omf::OmfRegintRecord>( ) };  r && ( listKey == QStringLiteral( "entries" ) ) )     { return removeFrom( r->GetEntries( ),            [r]( auto v ) { r->SetEntries( std::move( v ) );            } ); }
            if ( auto* r { record.As<Omf::OmfDebsymRecord>( ) };  r && ( listKey == QStringLiteral( "symbols" ) ) )     { return removeFrom( r->GetSymbols( ),            [r]( auto v ) { r->SetSymbols( std::move( v ) );            } ); }
            if ( auto* r { record.As<Omf::OmfLibnamRecord>( ) };  r && ( listKey == QStringLiteral( "moduleNames" ) ) ) { return removeFrom( r->GetModuleNames( ),        [r]( auto v ) { r->SetModuleNames( std::move( v ) );        } ); }
            if ( auto* r { record.As<Omf::OmfLiblocRecord>( ) };  r && ( listKey == QStringLiteral( "locations" ) ) )   { return removeFrom( r->GetLocations( ),          [r]( auto v ) { r->SetLocations( std::move( v ) );          } ); }
            if ( auto* r { record.As<Omf::OmfLibdicRecord>( ) };  r && ( listKey == QStringLiteral( "groups" ) ) )      { return removeFrom( r->GetModulePublicGroups( ), [r]( auto v ) { r->SetModulePublicGroups( std::move( v ) ); } ); }
        } catch ( std::exception const& ex ) {
            if ( outError != nullptr ) { *outError = QString::fromUtf8( ex.what( ) ); }
            return false;
        }
        return false;
    }

    bool RecordSchema::MoveListEntry( Omf::OmfRecord& record, QString const& listKey, int const fromIndex, int const toIndex, QString* const outError ) {
        auto moveIn = [&]( auto vec, auto setter ) -> bool {
            if ( !MoveVectorItem( vec, fromIndex, toIndex ) ) { return false; }
            setter( std::move( vec ) );
            return true;
        };

        try {
            if ( auto* r { record.As<Omf::OmfLnamesRecord>( ) };  r && ( listKey == QStringLiteral( "names" ) ) )       { return moveIn( r->GetNames( ),              [r]( auto v ) { r->SetNames( std::move( v ) );              } ); }
            if ( auto* r { record.As<Omf::OmfGrpdefRecord>( ) };  r && ( listKey == QStringLiteral( "components" ) ) )  { return moveIn( r->GetComponents( ),         [r]( auto v ) { r->SetComponents( std::move( v ) );         } ); }
            if ( auto* r { record.As<Omf::OmfPubdefRecord>( ) };  r && ( listKey == QStringLiteral( "symbols" ) ) )     { return moveIn( r->GetSymbols( ),            [r]( auto v ) { r->SetSymbols( std::move( v ) );            } ); }
            if ( auto* r { record.As<Omf::OmfExtdefRecord>( ) };  r && ( listKey == QStringLiteral( "symbols" ) ) )     { return moveIn( r->GetSymbols( ),            [r]( auto v ) { r->SetSymbols( std::move( v ) );            } ); }
            if ( auto* r { record.As<Omf::OmfCextdefRecord>( ) }; r && ( listKey == QStringLiteral( "externals" ) ) )   { return moveIn( r->GetExternals( ),          [r]( auto v ) { r->SetExternals( std::move( v ) );          } ); }
            if ( auto* r { record.As<Omf::OmfComdefRecord>( ) };  r && ( listKey == QStringLiteral( "symbols" ) ) )     { return moveIn( r->GetSymbols( ),            [r]( auto v ) { r->SetSymbols( std::move( v ) );            } ); }
            if ( auto* r { record.As<Omf::OmfFixuppRecord>( ) };  r && ( listKey == QStringLiteral( "subrecords" ) ) )  { return moveIn( r->GetSubrecords( ),         [r]( auto v ) { r->SetSubrecords( std::move( v ) );         } ); }
            if ( auto* r { record.As<Omf::OmfAliasRecord>( ) };   r && ( listKey == QStringLiteral( "aliases" ) ) )     { return moveIn( r->GetAliases( ),            [r]( auto v ) { r->SetAliases( std::move( v ) );            } ); }
            if ( auto* r { record.As<Omf::OmfLinnumRecord>( ) };  r && ( listKey == QStringLiteral( "entries" ) ) )     { return moveIn( r->GetEntries( ),            [r]( auto v ) { r->SetEntries( std::move( v ) );            } ); }
            if ( auto* r { record.As<Omf::OmfLinsymRecord>( ) };  r && ( listKey == QStringLiteral( "entries" ) ) )     { return moveIn( r->GetEntries( ),            [r]( auto v ) { r->SetEntries( std::move( v ) );            } ); }
            if ( auto* r { record.As<Omf::OmfLocsymRecord>( ) };  r && ( listKey == QStringLiteral( "symbols" ) ) )     { return moveIn( r->GetSymbols( ),            [r]( auto v ) { r->SetSymbols( std::move( v ) );            } ); }
            if ( auto* r { record.As<Omf::OmfBakpatRecord>( ) };  r && ( listKey == QStringLiteral( "entries" ) ) )     { return moveIn( r->GetEntries( ),            [r]( auto v ) { r->SetEntries( std::move( v ) );            } ); }
            if ( auto* r { record.As<Omf::OmfNbkpatRecord>( ) };  r && ( listKey == QStringLiteral( "entries" ) ) )     { return moveIn( r->GetEntries( ),            [r]( auto v ) { r->SetEntries( std::move( v ) );            } ); }
            if ( auto* r { record.As<Omf::OmfLidataRecord>( ) };  r && ( listKey == QStringLiteral( "blocks" ) ) )      { return moveIn( r->GetBlocks( ),             [r]( auto v ) { r->SetBlocks( std::move( v ) );             } ); }
            if ( auto* r { record.As<Omf::OmfLibnamRecord>( ) };  r && ( listKey == QStringLiteral( "moduleNames" ) ) ) { return moveIn( r->GetModuleNames( ),        [r]( auto v ) { r->SetModuleNames( std::move( v ) );        } ); }
            if ( auto* r { record.As<Omf::OmfLiblocRecord>( ) };  r && ( listKey == QStringLiteral( "locations" ) ) )   { return moveIn( r->GetLocations( ),          [r]( auto v ) { r->SetLocations( std::move( v ) );          } ); }
        } catch ( std::exception const& ex ) {
            if ( outError != nullptr ) { *outError = QString::fromUtf8( ex.what( ) ); }
            return false;
        }
        return false;
    }

    //=========================================================================
    // CollectAttachedFixups - Finds following FIXUPP(s) for LEDATA/LIDATA/COMDAT
    //=========================================================================

    std::vector<AttachedFixupSpan> RecordSchema::CollectAttachedFixups(
        OmfDocument const&     document,
        RecordLocation const&  dataLocation,
        DisplaySettings const& settings
    ) {
        std::vector<AttachedFixupSpan> spans;
        if ( dataLocation.isLeading || dataLocation.isTrailing || ( dataLocation.moduleIndex < 0 ) || ( dataLocation.recordIndex < 0 ) ) {
            return spans;
        }
        auto const& modules { document.GetFile( ).GetModules( ) };
        auto const  mIdx    { static_cast<std::size_t>( dataLocation.moduleIndex ) };
        if ( mIdx >= modules.size( ) ) {
            return spans;
        }
        auto const recs { modules[mIdx].GetRecords( ) };
        auto const rIdx { static_cast<std::size_t>( dataLocation.recordIndex ) };
        if ( rIdx >= recs.size( ) ) {
            return spans;
        }
        Omf::RecordType const dt { recs[rIdx]->GetRecordType( ) };
        bool const isDataRec {
            ( dt == Omf::RecordType::Ledata ) || ( dt == Omf::RecordType::Ledata32 ) ||
            ( dt == Omf::RecordType::Lidata ) || ( dt == Omf::RecordType::Lidata32 ) ||
            ( dt == Omf::RecordType::Comdat ) || ( dt == Omf::RecordType::Comdat32 )
        };
        if ( !isDataRec ) {
            return spans;
        }

        // Walk immediately following FIXUPP records
        for ( std::size_t next { rIdx + 1u }; next < recs.size( ); ++next ) {
            auto const* fixupp { recs[next]->As<Omf::OmfFixuppRecord>( ) };
            if ( fixupp == nullptr ) {
                break;
            }
            RecordLocation const fixLoc { dataLocation.documentIndex, dataLocation.moduleIndex, static_cast<int>( next ), false, false };
            auto const& subs { fixupp->GetSubrecords( ) };
            for ( std::size_t s { }, subLimit { subs.size( ) }; s < subLimit; ++s ) {
                if ( std::holds_alternative<Omf::OmfFixuppRecord::FixupSubrecord>( subs[s] ) ) {
                    auto const& fs  { std::get<Omf::OmfFixuppRecord::FixupSubrecord>( subs[s] ) };
                    DecodedField df { DecodeFixupTargetSpec( QStringLiteral( "Fixup" ), fs.target, document, dataLocation.documentIndex, dataLocation.moduleIndex, settings ) };
                    spans.push_back( AttachedFixupSpan {
                        fs.dataRecordOffset,
                        FixupLocationByteWidth( fs.location ),
                        FixupLocationName( fs.location ),
                        df.value,
                        fs.isSegmentRelative,
                        fixLoc,
                        static_cast<int>( s )
                    } );
                }
            }
        }
        return spans;
    }

} // namespace OmfExplorer
