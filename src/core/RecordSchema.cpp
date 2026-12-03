#include "core/RecordSchema.h"

#include <cstddef>
#include <cstdint>

#include <algorithm>
#include <map>
#include <string>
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

        QString AlignmentName( Omf::OmfSegdefRecord::Alignment const a ) {
            switch ( a ) {
                case Omf::OmfSegdefRecord::Alignment::Absolute:             return QStringLiteral( "Absolute (0)" );
                case Omf::OmfSegdefRecord::Alignment::ByteRelocatable:      return QStringLiteral( "Byte (1)" );
                case Omf::OmfSegdefRecord::Alignment::WordRelocatable:      return QStringLiteral( "Word (2)" );
                case Omf::OmfSegdefRecord::Alignment::ParagraphRelocatable: return QStringLiteral( "Paragraph / 16B (3)" );
                case Omf::OmfSegdefRecord::Alignment::PageRelocatable:      return QStringLiteral( "Page / 256B (4)" );
                case Omf::OmfSegdefRecord::Alignment::DwordRelocatable:     return QStringLiteral( "Dword / 4B (5)" );
                case Omf::OmfSegdefRecord::Alignment::LoadTimeParagraph:    return QStringLiteral( "LTL Paragraph (6)" );
            }
            return QStringLiteral( "Unknown (%1)" ).arg( static_cast<unsigned>( a ) );
        }

        QString CombinationName( Omf::OmfSegdefRecord::Combination const c ) {
            switch ( c ) {
                case Omf::OmfSegdefRecord::Combination::Private: return QStringLiteral( "Private (0)" );
                case Omf::OmfSegdefRecord::Combination::Public:  return QStringLiteral( "Public (2)" );
                case Omf::OmfSegdefRecord::Combination::Public4: return QStringLiteral( "Public (4)" );
                case Omf::OmfSegdefRecord::Combination::Stack:   return QStringLiteral( "Stack (5)" );
                case Omf::OmfSegdefRecord::Combination::Common:  return QStringLiteral( "Common (6)" );
                case Omf::OmfSegdefRecord::Combination::Public7: return QStringLiteral( "Public (7)" );
            }
            return QStringLiteral( "Unknown (%1)" ).arg( static_cast<unsigned>( c ) );
        }

        QString FixupLocationName( Omf::FixupLocationType const loc ) {
            switch ( loc ) {
                case Omf::FixupLocationType::LowByte:          return QStringLiteral( "LowByte (0)" );
                case Omf::FixupLocationType::Offset16:         return QStringLiteral( "Offset16 (1)" );
                case Omf::FixupLocationType::SegmentBase:      return QStringLiteral( "Base / Segment (2)" );
                case Omf::FixupLocationType::FarPointer16_16:  return QStringLiteral( "FarPtr 16:16 (3)" );
                case Omf::FixupLocationType::HighByte:         return QStringLiteral( "HighByte (4)" );
                case Omf::FixupLocationType::LoaderResolved16: return QStringLiteral( "LoaderResolved16 (5)" );
                case Omf::FixupLocationType::Offset32:         return QStringLiteral( "Offset32 (9)" );
                case Omf::FixupLocationType::FarPointer16_32:  return QStringLiteral( "FarPtr 16:32 (11)" );
                case Omf::FixupLocationType::LoaderResolved32: return QStringLiteral( "LoaderResolved32 (13)" );
            }
            return QStringLiteral( "Loc (%1)" ).arg( static_cast<unsigned>( loc ) );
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

        DecodedField MakeNameRefField(
            QString const&         fieldName,
            OmfDocument const&     doc,
            int const              docIndex,
            int const              moduleIndex,
            Omf::NameIndex const   idx,
            DisplaySettings const& settings
        ) {
            DecodedField f;
            f.name = fieldName;
            if ( !idx.IsValid( ) ) {
                f.value = QStringLiteral( "#0 (none)" );
                return f;
            }
            f.linkTarget = doc.FindLnamesRecordForIndex( docIndex, moduleIndex, idx );
            if ( ( moduleIndex >= 0 ) && ( static_cast<std::size_t>( moduleIndex ) < doc.GetFile( ).GetModules( ).size( ) ) ) {
                if ( auto const resolved { doc.GetFile( ).GetModules( )[static_cast<std::size_t>( moduleIndex )].ResolveName( idx ) }; resolved.has_value( ) ) {
                    f.value  = QStringLiteral( "#%1 \"%2\"" ).arg( idx.value ).arg( DecodeToQString( *resolved, settings.codePage ) );
                    f.detail = QStringLiteral( "Click to jump to LNAMES" );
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
            DisplaySettings const&  settings
        ) {
            DecodedField f;
            f.name = fieldName;
            if ( !idx.IsValid( ) ) {
                f.value = QStringLiteral( "#0 (none)" );
                return f;
            }
            f.linkTarget = doc.FindSegdefRecordForIndex( docIndex, moduleIndex, idx );
            if ( auto const resolved { doc.ResolveSegmentName( moduleIndex, idx ) }; resolved.has_value( ) ) {
                f.value  = QStringLiteral( "#%1 \"%2\"" ).arg( idx.value ).arg( DecodeToQString( *resolved, settings.codePage ) );
                f.detail = QStringLiteral( "Click to jump to SEGDEF" );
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
            DisplaySettings const& settings
        ) {
            DecodedField f;
            f.name = fieldName;
            if ( !idx.IsValid( ) ) {
                f.value = QStringLiteral( "#0 (none)" );
                return f;
            }
            f.linkTarget = doc.FindGrpdefRecordForIndex( docIndex, moduleIndex, idx );
            if ( auto const resolved { doc.ResolveGroupName( moduleIndex, idx ) }; resolved.has_value( ) ) {
                f.value  = QStringLiteral( "#%1 \"%2\"" ).arg( idx.value ).arg( DecodeToQString( *resolved, settings.codePage ) );
                f.detail = QStringLiteral( "Click to jump to GRPDEF" );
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
                f.detail = QStringLiteral( "Click to jump to EXTDEF/COMDEF/CEXTDEF" );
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
                std::uint8_t const baseMethod { static_cast<std::uint8_t>( spec.targetMethodOrThread & 0x03u ) };
                std::uint16_t const datum     { spec.targetDatum.value_or( 0u ) };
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
                root.children.push_back( DecodedField { QStringLiteral( "Target Displacement" ), Hex32( *spec.targetDisplacement ), QString::number( *spec.targetDisplacement ), std::nullopt, { } } );
            }

            root.value = QStringLiteral( "%1 -> %2%3" )
                .arg( root.children[0].value, root.children[1].value )
                .arg( spec.targetDisplacement.has_value( ) ? QStringLiteral( " + %1" ).arg( Hex32( *spec.targetDisplacement ) ) : QString { } );
            return root;
        }

        DecodedField DecodeIteratedBlockField( Omf::OmfLidataRecord::IteratedDataBlock const& block, int const index ) {
            DecodedField f;
            f.name = QStringLiteral( "Block[%1]" ).arg( index );
            if ( std::holds_alternative<std::vector<std::byte>>( block.content ) ) {
                auto const& raw { std::get<std::vector<std::byte>>( block.content ) };
                f.value  = QStringLiteral( "Repeat %1 x %2 byte(s)" ).arg( block.repeatCount ).arg( raw.size( ) );
                QString preview;
                std::size_t const shown { std::min<std::size_t>( raw.size( ), 16u ) };
                for ( std::size_t i { }; i < shown; ++i ) {
                    if ( i > 0u ) {
                        preview.append( QLatin1Char( ' ' ) );
                    }
                    preview.append( QStringLiteral( "%1" ).arg( static_cast<unsigned>( raw[i] ), 2, 16, QLatin1Char( '0' ) ).toUpper( ) );
                }
                if ( raw.size( ) > shown ) {
                    preview.append( QStringLiteral( " ..." ) );
                }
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
            if ( data.size( ) > len ) {
                text.append( QStringLiteral( "..." ) );
            }
            return text;
        }

    } // anonymous namespace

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

        Omf::RecordType const type     { rec->GetRecordType( ) };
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
            out.fields.push_back( DecodedField { QStringLiteral( "Header Kind" ), r->IsLibraryHeader( ) ? QStringLiteral( "LHEADR (Library Module)" ) : QStringLiteral( "THEADR (Translator Header)" ), { }, std::nullopt, { } } );
            out.fields.push_back( DecodedField { QStringLiteral( "Module Name" ), DecodeToQString( r->GetModuleName( ), settings.codePage ), QStringLiteral( "%1 byte(s)" ).arg( r->GetModuleName( ).size( ) ), std::nullopt, { } } );
            return out;
        }
        if ( auto const* r { rec->As<Omf::OmfComentRecord>( ) }; r ) {
            out.fields.push_back( DecodedField { QStringLiteral( "No Purge (NP)" ), BoolStr( r->IsNoPurge( ) ), { }, std::nullopt, { } } );
            out.fields.push_back( DecodedField { QStringLiteral( "No List (NL)" ),  BoolStr( r->IsNoList( ) ),  { }, std::nullopt, { } } );
            out.fields.push_back( DecodedField { QStringLiteral( "Comment Class" ), QStringLiteral( "%1 — %2" ).arg( Hex8( r->GetCommentClass( ) ), CommentClassName( r->GetCommentClass( ) ) ), { }, std::nullopt, { } } );
            out.fields.push_back( DecodedField { QStringLiteral( "Comment Data" ),  PrintablePreview( r->GetCommentData( ), settings.codePage ), QStringLiteral( "%1 byte(s)" ).arg( r->GetCommentData( ).size( ) ), std::nullopt, { } } );
            return out;
        }
        if ( auto const* r { rec->As<Omf::OmfModendRecord>( ) }; r ) {
            out.fields.push_back( DecodedField { QStringLiteral( "Main Module" ), BoolStr( r->IsMainModule( ) ), { }, std::nullopt, { } } );
            out.fields.push_back( DecodedField { QStringLiteral( "Has Start Address" ), BoolStr( r->HasStartAddress( ) ), { }, std::nullopt, { } } );
            if ( std::holds_alternative<Omf::FixupTargetSpec>( r->GetStartAddress( ) ) ) {
                out.fields.push_back( DecodeFixupTargetSpec( QStringLiteral( "Start Address (Relocatable)" ), std::get<Omf::FixupTargetSpec>( r->GetStartAddress( ) ), document, d, m, settings ) );
            } else if ( std::holds_alternative<Omf::OmfModendRecord::AbsoluteStartAddress>( r->GetStartAddress( ) ) ) {
                auto const& abs { std::get<Omf::OmfModendRecord::AbsoluteStartAddress>( r->GetStartAddress( ) ) };
                out.fields.push_back( DecodedField { QStringLiteral( "Start Address (Absolute)" ), QStringLiteral( "%1:%2" ).arg( Hex16( abs.frameNumber ), Hex32( abs.offset ) ), { }, std::nullopt, { } } );
            }
            return out;
        }
        if ( auto const* r { rec->As<Omf::OmfLnamesRecord>( ) }; r ) {
            out.fields.push_back( DecodedField { QStringLiteral( "Scope" ), r->IsLocal( ) ? QStringLiteral( "Local (LLNAMES)" ) : QStringLiteral( "Global (LNAMES)" ), { }, std::nullopt, { } } );
            // Compute starting 1-based NameIndex for this LNAMES record in its module
            std::size_t baseIdx { 1u };
            if ( ( m >= 0 ) && ( static_cast<std::size_t>( m ) < document.GetFile( ).GetModules( ).size( ) ) ) {
                auto const recs { document.GetFile( ).GetModules( )[static_cast<std::size_t>( m )].GetRecords( ) };
                for ( int idx { }; idx < location.recordIndex; ++idx ) {
                    if ( auto const* prev { recs[static_cast<std::size_t>( idx )]->As<Omf::OmfLnamesRecord>( ) }; prev ) {
                        baseIdx += prev->GetNames( ).size( );
                    }
                }
            }
            DecodedField listField { QStringLiteral( "Logical Names" ), QStringLiteral( "%1 name(s)" ).arg( r->GetNames( ).size( ) ), { }, std::nullopt, { } };
            auto const& names { r->GetNames( ) };
            for ( std::size_t i { }, limit { names.size( ) }; i < limit; ++i ) {
                listField.children.push_back( DecodedField {
                    QStringLiteral( "#%1" ).arg( baseIdx + i ),
                    QStringLiteral( "\"%1\"" ).arg( DecodeToQString( names[i], settings.codePage ) ),
                    QStringLiteral( "%1 B" ).arg( names[i].size( ) ),
                    std::nullopt,
                    { }
                } );
            }
            out.fields.push_back( std::move( listField ) );
            return out;
        }
        if ( auto const* r { rec->As<Omf::OmfSegdefRecord>( ) }; r ) {
            out.fields.push_back( DecodedField { QStringLiteral( "Alignment (A)" ),   AlignmentName( r->GetAlignment( ) ),   { }, std::nullopt, { } } );
            out.fields.push_back( DecodedField { QStringLiteral( "Combination (C)" ), CombinationName( r->GetCombination( ) ), { }, std::nullopt, { } } );
            out.fields.push_back( DecodedField { QStringLiteral( "Big / MaxLen (B)" ), BoolStr( r->IsMaxLength( ) ), { }, std::nullopt, { } } );
            out.fields.push_back( DecodedField { QStringLiteral( "Use32 (P)" ),        BoolStr( r->IsUse32( ) ),     { }, std::nullopt, { } } );
            if ( r->GetAbsoluteFrame( ).has_value( ) ) {
                out.fields.push_back( DecodedField { QStringLiteral( "Absolute Frame" ), Hex16( *r->GetAbsoluteFrame( ) ), { }, std::nullopt, { } } );
            }
            if ( r->GetAbsoluteOffset( ).has_value( ) ) {
                out.fields.push_back( DecodedField { QStringLiteral( "Absolute Offset" ), Hex8( *r->GetAbsoluteOffset( ) ), { }, std::nullopt, { } } );
            }
            out.fields.push_back( DecodedField { QStringLiteral( "Segment Length" ), QStringLiteral( "%1 (%2 bytes)" ).arg( Hex32( r->GetSegmentLength( ) ) ).arg( r->GetSegmentLength( ) ), { }, std::nullopt, { } } );
            out.fields.push_back( MakeNameRefField( QStringLiteral( "Segment Name" ), document, d, m, r->GetSegmentNameIndex( ), settings ) );
            out.fields.push_back( MakeNameRefField( QStringLiteral( "Class Name" ),   document, d, m, r->GetClassNameIndex( ),   settings ) );
            out.fields.push_back( MakeNameRefField( QStringLiteral( "Overlay Name" ), document, d, m, r->GetOverlayNameIndex( ), settings ) );
            return out;
        }
        if ( auto const* r { rec->As<Omf::OmfGrpdefRecord>( ) }; r ) {
            out.fields.push_back( MakeNameRefField( QStringLiteral( "Group Name" ), document, d, m, r->GetGroupNameIndex( ), settings ) );
            DecodedField comps { QStringLiteral( "Components" ), QStringLiteral( "%1 item(s)" ).arg( r->GetComponents( ).size( ) ), { }, std::nullopt, { } };
            auto const& items { r->GetComponents( ) };
            for ( std::size_t i { }, limit { items.size( ) }; i < limit; ++i ) {
                if ( items[i].descriptor == 0xFFu ) {
                    comps.children.push_back( MakeSegmentRefField( QStringLiteral( "[%1] Segment" ).arg( i ), document, d, m, items[i].segmentIndex, settings ) );
                } else {
                    comps.children.push_back( DecodedField { QStringLiteral( "[%1] Descriptor %2" ).arg( i ).arg( Hex8( items[i].descriptor ) ), QStringLiteral( "Index #%1" ).arg( items[i].segmentIndex.value ), { }, std::nullopt, { } } );
                }
            }
            out.fields.push_back( std::move( comps ) );
            return out;
        }
        if ( auto const* r { rec->As<Omf::OmfPubdefRecord>( ) }; r ) {
            out.fields.push_back( DecodedField { QStringLiteral( "Scope" ), r->IsLocal( ) ? QStringLiteral( "Local (LPUBDEF)" ) : QStringLiteral( "Public (PUBDEF)" ), { }, std::nullopt, { } } );
            out.fields.push_back( MakeGroupRefField( QStringLiteral( "Base Group" ), document, d, m, r->GetBaseGroup( ), settings ) );
            out.fields.push_back( MakeSegmentRefField( QStringLiteral( "Base Segment" ), document, d, m, r->GetBaseSegment( ), settings ) );
            if ( r->GetBaseFrame( ).has_value( ) ) {
                out.fields.push_back( DecodedField { QStringLiteral( "Base Frame" ), Hex16( *r->GetBaseFrame( ) ), { }, std::nullopt, { } } );
            }
            DecodedField listField { QStringLiteral( "Symbols" ), QStringLiteral( "%1 symbol(s)" ).arg( r->GetSymbols( ).size( ) ), { }, std::nullopt, { } };
            for ( std::size_t i { }, limit { r->GetSymbols( ).size( ) }; i < limit; ++i ) {
                auto const& sym { r->GetSymbols( )[i] };
                QString const disp { FormatSymbolForDisplay( sym.name, settings ) };
                QString const raw  { DecodeToQString( sym.name, settings.codePage ) };
                listField.children.push_back( DecodedField {
                    QStringLiteral( "[%1] %2" ).arg( i ).arg( disp ),
                    QStringLiteral( "Offset %1 | Type #%2" ).arg( Hex32( sym.offset ) ).arg( sym.typeIndex.value ),
                    ( disp != raw ) ? QStringLiteral( "Raw: %1" ).arg( raw ) : QString { },
                    std::nullopt,
                    { }
                } );
            }
            out.fields.push_back( std::move( listField ) );
            return out;
        }
        if ( auto const* r { rec->As<Omf::OmfExtdefRecord>( ) }; r ) {
            out.fields.push_back( DecodedField { QStringLiteral( "Scope" ), r->IsLocal( ) ? QStringLiteral( "Local (LEXTDEF)" ) : QStringLiteral( "Global (EXTDEF)" ), { }, std::nullopt, { } } );
            DecodedField listField { QStringLiteral( "Externals" ), QStringLiteral( "%1 symbol(s)" ).arg( r->GetSymbols( ).size( ) ), { }, std::nullopt, { } };
            for ( std::size_t i { }, limit { r->GetSymbols( ).size( ) }; i < limit; ++i ) {
                auto const& sym { r->GetSymbols( )[i] };
                QString const disp { FormatSymbolForDisplay( sym.name, settings ) };
                QString const raw  { DecodeToQString( sym.name, settings.codePage ) };
                listField.children.push_back( DecodedField {
                    QStringLiteral( "[%1] %2" ).arg( i ).arg( disp ),
                    QStringLiteral( "Type #%1" ).arg( sym.typeIndex.value ),
                    ( disp != raw ) ? QStringLiteral( "Raw: %1" ).arg( raw ) : QString { },
                    std::nullopt,
                    { }
                } );
            }
            out.fields.push_back( std::move( listField ) );
            return out;
        }
        if ( auto const* r { rec->As<Omf::OmfCextdefRecord>( ) }; r ) {
            DecodedField listField { QStringLiteral( "COMDAT Externals" ), QStringLiteral( "%1 symbol(s)" ).arg( r->GetExternals( ).size( ) ), { }, std::nullopt, { } };
            for ( std::size_t i { }, limit { r->GetExternals( ).size( ) }; i < limit; ++i ) {
                auto const& ext { r->GetExternals( )[i] };
                DecodedField item { MakeNameRefField( QStringLiteral( "[%1] Logical Name" ).arg( i ), document, d, m, ext.logicalNameIndex, settings ) };
                item.detail = QStringLiteral( "Type #%1" ).arg( ext.typeIndex.value );
                listField.children.push_back( std::move( item ) );
            }
            out.fields.push_back( std::move( listField ) );
            return out;
        }
        if ( auto const* r { rec->As<Omf::OmfComdefRecord>( ) }; r ) {
            out.fields.push_back( DecodedField { QStringLiteral( "Scope" ), r->IsLocal( ) ? QStringLiteral( "Local (LCOMDEF)" ) : QStringLiteral( "Global (COMDEF)" ), { }, std::nullopt, { } } );
            DecodedField listField { QStringLiteral( "Communal Symbols" ), QStringLiteral( "%1 symbol(s)" ).arg( r->GetSymbols( ).size( ) ), { }, std::nullopt, { } };
            for ( std::size_t i { }, limit { r->GetSymbols( ).size( ) }; i < limit; ++i ) {
                auto const& sym { r->GetSymbols( )[i] };
                QString const kind {
                    ( sym.dataSegmentType == 0x61u ) ? QStringLiteral( "FAR (%1 x %2 B)" ).arg( sym.elementCount ).arg( sym.elementSize )
                    : ( ( sym.dataSegmentType == 0x62u ) ? QStringLiteral( "NEAR (%1 B)" ).arg( sym.elementCount )
                        : QStringLiteral( "Type %1 (%2 B)" ).arg( Hex8( sym.dataSegmentType ) ).arg( sym.elementCount ) )
                };
                listField.children.push_back( DecodedField {
                    QStringLiteral( "[%1] %2" ).arg( i ).arg( FormatSymbolForDisplay( sym.name, settings ) ),
                    kind,
                    QStringLiteral( "Type #%1" ).arg( sym.typeIndex.value ),
                    std::nullopt,
                    { }
                } );
            }
            out.fields.push_back( std::move( listField ) );
            return out;
        }
        if ( auto const* r { rec->As<Omf::OmfLedataRecord>( ) }; r ) {
            out.fields.push_back( MakeSegmentRefField( QStringLiteral( "Segment" ), document, d, m, r->GetSegmentIndex( ), settings ) );
            out.fields.push_back( DecodedField { QStringLiteral( "Enumerated Data Offset" ), Hex32( r->GetDataOffset( ) ), QString::number( r->GetDataOffset( ) ), std::nullopt, { } } );
            out.fields.push_back( DecodedField { QStringLiteral( "Data Length" ), QStringLiteral( "%1 byte(s)" ).arg( r->GetData( ).size( ) ), { }, std::nullopt, { } } );
            return out;
        }
        if ( auto const* r { rec->As<Omf::OmfLidataRecord>( ) }; r ) {
            out.fields.push_back( MakeSegmentRefField( QStringLiteral( "Segment" ), document, d, m, r->GetSegmentIndex( ), settings ) );
            out.fields.push_back( DecodedField { QStringLiteral( "Iterated Data Offset" ), Hex32( r->GetDataOffset( ) ), QString::number( r->GetDataOffset( ) ), std::nullopt, { } } );
            DecodedField blocksField { QStringLiteral( "Iterated Data Blocks" ), QStringLiteral( "%1 root block(s)" ).arg( r->GetBlocks( ).size( ) ), { }, std::nullopt, { } };
            for ( std::size_t i { }, limit { r->GetBlocks( ).size( ) }; i < limit; ++i ) {
                blocksField.children.push_back( DecodeIteratedBlockField( r->GetBlocks( )[i], static_cast<int>( i ) ) );
            }
            out.fields.push_back( std::move( blocksField ) );
            return out;
        }
        if ( auto const* r { rec->As<Omf::OmfFixuppRecord>( ) }; r ) {
            DecodedField listField { QStringLiteral( "Subrecords" ), QStringLiteral( "%1 item(s)" ).arg( r->GetSubrecords( ).size( ) ), { }, std::nullopt, { } };
            auto const& subs { r->GetSubrecords( ) };
            for ( std::size_t i { }, limit { subs.size( ) }; i < limit; ++i ) {
                if ( std::holds_alternative<Omf::OmfFixuppRecord::ThreadSubrecord>( subs[i] ) ) {
                    auto const& ts { std::get<Omf::OmfFixuppRecord::ThreadSubrecord>( subs[i] ) };
                    listField.children.push_back( DecodedField {
                        QStringLiteral( "[%1] THREAD (%2 #%3)" ).arg( i ).arg( ts.isFrameThread ? QStringLiteral( "Frame" ) : QStringLiteral( "Target" ) ).arg( ts.threadNumber ),
                        QStringLiteral( "Method %1%2 | Index #%3" ).arg( ts.isFrameThread ? QLatin1Char( 'F' ) : QLatin1Char( 'T' ) ).arg( ts.method ).arg( ts.index ),
                        { },
                        std::nullopt,
                        { }
                    } );
                } else {
                    auto const& fs { std::get<Omf::OmfFixuppRecord::FixupSubrecord>( subs[i] ) };
                    DecodedField ff { DecodeFixupTargetSpec(
                        QStringLiteral( "[%1] FIXUP @+0x%2" ).arg( i ).arg( fs.dataRecordOffset, 3, 16, QLatin1Char( '0' ) ).toUpper( ),
                        fs.target, document, d, m, settings
                    ) };
                    ff.detail = QStringLiteral( "%1 | %2" ).arg( fs.isSegmentRelative ? QStringLiteral( "Seg-Rel" ) : QStringLiteral( "Self-Rel" ), FixupLocationName( fs.location ) );
                    listField.children.push_back( std::move( ff ) );
                }
            }
            out.fields.push_back( std::move( listField ) );
            return out;
        }
        if ( auto const* r { rec->As<Omf::OmfComdatRecord>( ) }; r ) {
            out.fields.push_back( MakeNameRefField( QStringLiteral( "Public Name" ), document, d, m, r->GetPublicNameIndex( ), settings ) );
            out.fields.push_back( DecodedField {
                QStringLiteral( "Flags" ),
                Hex8( r->GetFlags( ) ),
                QStringLiteral( "Cont=%1, Iter=%2, Local=%3, Code=%4" )
                    .arg( BoolStr( r->IsContinuation( ) ), BoolStr( r->IsIteratedData( ) ), BoolStr( r->IsLocalSymbol( ) ), BoolStr( r->IsCodeSegmentData( ) ) ),
                std::nullopt,
                { }
            } );
            out.fields.push_back( DecodedField { QStringLiteral( "Selection Criteria" ), QString::number( static_cast<unsigned>( r->GetSelectionCriteria( ) ) ), { }, std::nullopt, { } } );
            out.fields.push_back( DecodedField { QStringLiteral( "Allocation Type" ),    QString::number( static_cast<unsigned>( r->GetAllocationType( ) ) ),    { }, std::nullopt, { } } );
            out.fields.push_back( DecodedField { QStringLiteral( "Alignment" ),          AlignmentName( r->GetAlignment( ) ), { }, std::nullopt, { } } );
            out.fields.push_back( DecodedField { QStringLiteral( "Data Offset" ),        Hex32( r->GetDataOffset( ) ),        { }, std::nullopt, { } } );
            out.fields.push_back( DecodedField { QStringLiteral( "Type Index" ),         QStringLiteral( "#%1" ).arg( r->GetTypeIndex( ).value ), { }, std::nullopt, { } } );
            out.fields.push_back( MakeGroupRefField( QStringLiteral( "Base Group" ),     document, d, m, r->GetPublicBaseGroup( ),   settings ) );
            out.fields.push_back( MakeSegmentRefField( QStringLiteral( "Base Segment" ), document, d, m, r->GetPublicBaseSegment( ), settings ) );
            if ( std::holds_alternative<std::vector<std::byte>>( r->GetDataPayload( ) ) ) {
                out.fields.push_back( DecodedField { QStringLiteral( "Raw Data" ), QStringLiteral( "%1 byte(s)" ).arg( std::get<std::vector<std::byte>>( r->GetDataPayload( ) ).size( ) ), { }, std::nullopt, { } } );
            } else {
                auto const& blocks { std::get<std::vector<Omf::OmfLidataRecord::IteratedDataBlock>>( r->GetDataPayload( ) ) };
                DecodedField bf { QStringLiteral( "Iterated Blocks" ), QStringLiteral( "%1 block(s)" ).arg( blocks.size( ) ), { }, std::nullopt, { } };
                for ( std::size_t i { }, limit { blocks.size( ) }; i < limit; ++i ) {
                    bf.children.push_back( DecodeIteratedBlockField( blocks[i], static_cast<int>( i ) ) );
                }
                out.fields.push_back( std::move( bf ) );
            }
            return out;
        }
        if ( auto const* r { rec->As<Omf::OmfAliasRecord>( ) }; r ) {
            DecodedField listField { QStringLiteral( "Aliases" ), QStringLiteral( "%1 entry(ies)" ).arg( r->GetAliases( ).size( ) ), { }, std::nullopt, { } };
            for ( std::size_t i { }, limit { r->GetAliases( ).size( ) }; i < limit; ++i ) {
                auto const& ae { r->GetAliases( )[i] };
                listField.children.push_back( DecodedField {
                    QStringLiteral( "[%1] %2" ).arg( i ).arg( FormatSymbolForDisplay( ae.aliasName, settings ) ),
                    QStringLiteral( "-> %1" ).arg( FormatSymbolForDisplay( ae.substituteName, settings ) ),
                    { },
                    std::nullopt,
                    { }
                } );
            }
            out.fields.push_back( std::move( listField ) );
            return out;
        }
        if ( auto const* r { rec->As<Omf::OmfLinnumRecord>( ) }; r ) {
            out.fields.push_back( MakeGroupRefField( QStringLiteral( "Base Group" ),     document, d, m, r->GetBaseGroup( ),   settings ) );
            out.fields.push_back( MakeSegmentRefField( QStringLiteral( "Base Segment" ), document, d, m, r->GetBaseSegment( ), settings ) );
            DecodedField entries { QStringLiteral( "Line Numbers" ), QStringLiteral( "%1 entry(ies)" ).arg( r->GetEntries( ).size( ) ), { }, std::nullopt, { } };
            for ( auto const& e : r->GetEntries( ) ) {
                entries.children.push_back( DecodedField { QStringLiteral( "Line %1" ).arg( e.lineNumber ), Hex32( e.offset ), { }, std::nullopt, { } } );
            }
            out.fields.push_back( std::move( entries ) );
            return out;
        }
        if ( auto const* r { rec->As<Omf::OmfLinsymRecord>( ) }; r ) {
            out.fields.push_back( DecodedField { QStringLiteral( "Flags" ), QStringLiteral( "%1 (Continuation=%2)" ).arg( Hex8( r->GetFlags( ) ), BoolStr( r->IsContinuation( ) ) ), { }, std::nullopt, { } } );
            out.fields.push_back( MakeNameRefField( QStringLiteral( "COMDAT Symbol" ), document, d, m, r->GetSymbolNameIndex( ), settings ) );
            DecodedField entries { QStringLiteral( "Line Numbers" ), QStringLiteral( "%1 entry(ies)" ).arg( r->GetEntries( ).size( ) ), { }, std::nullopt, { } };
            for ( auto const& e : r->GetEntries( ) ) {
                entries.children.push_back( DecodedField { QStringLiteral( "Line %1" ).arg( e.lineNumber ), Hex32( e.offset ), { }, std::nullopt, { } } );
            }
            out.fields.push_back( std::move( entries ) );
            return out;
        }
        if ( auto const* r { rec->As<Omf::OmfLocsymRecord>( ) }; r ) {
            out.fields.push_back( MakeGroupRefField( QStringLiteral( "Base Group" ),     document, d, m, r->GetBaseGroup( ),   settings ) );
            out.fields.push_back( MakeSegmentRefField( QStringLiteral( "Base Segment" ), document, d, m, r->GetBaseSegment( ), settings ) );
            DecodedField listField { QStringLiteral( "Local Symbols" ), QStringLiteral( "%1 symbol(s)" ).arg( r->GetSymbols( ).size( ) ), { }, std::nullopt, { } };
            for ( std::size_t i { }, limit { r->GetSymbols( ).size( ) }; i < limit; ++i ) {
                auto const& sym { r->GetSymbols( )[i] };
                listField.children.push_back( DecodedField {
                    QStringLiteral( "[%1] %2" ).arg( i ).arg( FormatSymbolForDisplay( sym.name, settings ) ),
                    QStringLiteral( "Offset %1 | Type #%2" ).arg( Hex32( sym.offset ) ).arg( sym.typeIndex.value ),
                    { },
                    std::nullopt,
                    { }
                } );
            }
            out.fields.push_back( std::move( listField ) );
            return out;
        }
        if ( auto const* r { rec->As<Omf::OmfTypdefRecord>( ) }; r ) {
            out.fields.push_back( DecodedField { QStringLiteral( "Type Name" ), DecodeToQString( r->GetTypeName( ), settings.codePage ), { }, std::nullopt, { } } );
            out.fields.push_back( DecodedField { QStringLiteral( "Descriptor Bytes" ), QStringLiteral( "%1 byte(s)" ).arg( r->GetRawTypeDescriptor( ).size( ) ), { }, std::nullopt, { } } );
            return out;
        }
        if ( auto const* r { rec->As<Omf::OmfBakpatRecord>( ) }; r ) {
            out.fields.push_back( MakeSegmentRefField( QStringLiteral( "Segment" ), document, d, m, r->GetSegmentIndex( ), settings ) );
            out.fields.push_back( DecodedField { QStringLiteral( "Location Type" ), FixupLocationName( r->GetLocationType( ) ), { }, std::nullopt, { } } );
            DecodedField listField { QStringLiteral( "Backpatches" ), QStringLiteral( "%1 entry(ies)" ).arg( r->GetEntries( ).size( ) ), { }, std::nullopt, { } };
            for ( std::size_t i { }, limit { r->GetEntries( ).size( ) }; i < limit; ++i ) {
                auto const& bp { r->GetEntries( )[i] };
                listField.children.push_back( DecodedField { QStringLiteral( "[%1] Offset %2" ).arg( i ).arg( Hex32( bp.offset ) ), QStringLiteral( "Value %1" ).arg( Hex32( bp.value ) ), { }, std::nullopt, { } } );
            }
            out.fields.push_back( std::move( listField ) );
            return out;
        }
        if ( auto const* r { rec->As<Omf::OmfNbkpatRecord>( ) }; r ) {
            out.fields.push_back( DecodedField { QStringLiteral( "Location Type" ), FixupLocationName( r->GetLocationType( ) ), { }, std::nullopt, { } } );
            out.fields.push_back( MakeNameRefField( QStringLiteral( "COMDAT Symbol" ), document, d, m, r->GetPublicNameIndex( ), settings ) );
            DecodedField listField { QStringLiteral( "Named Backpatches" ), QStringLiteral( "%1 entry(ies)" ).arg( r->GetEntries( ).size( ) ), { }, std::nullopt, { } };
            for ( std::size_t i { }, limit { r->GetEntries( ).size( ) }; i < limit; ++i ) {
                auto const& bp { r->GetEntries( )[i] };
                listField.children.push_back( DecodedField { QStringLiteral( "[%1] Offset %2" ).arg( i ).arg( Hex32( bp.offset ) ), QStringLiteral( "Value %1" ).arg( Hex32( bp.value ) ), { }, std::nullopt, { } } );
            }
            out.fields.push_back( std::move( listField ) );
            return out;
        }
        if ( auto const* r { rec->As<Omf::OmfVernumRecord>( ) }; r ) {
            out.fields.push_back( DecodedField { QStringLiteral( "OMF Version" ), DecodeToQString( r->GetVersion( ), settings.codePage ), { }, std::nullopt, { } } );
            return out;
        }
        if ( auto const* r { rec->As<Omf::OmfVendextRecord>( ) }; r ) {
            out.fields.push_back( DecodedField { QStringLiteral( "Vendor Subtype" ), Hex16( r->GetSubtype( ) ), { }, std::nullopt, { } } );
            out.fields.push_back( DecodedField { QStringLiteral( "Extension Data" ), QStringLiteral( "%1 byte(s)" ).arg( r->GetExtensionData( ).size( ) ), PrintablePreview( r->GetExtensionData( ), settings.codePage ), std::nullopt, { } } );
            return out;
        }
        if ( auto const* r { rec->As<Omf::OmfRheadrRecord>( ) }; r ) {
            out.fields.push_back( DecodedField { QStringLiteral( "Module Name" ), DecodeToQString( r->GetModuleName( ), settings.codePage ), { }, std::nullopt, { } } );
            out.fields.push_back( DecodedField { QStringLiteral( "Module Type" ), Hex8( r->GetModuleType( ) ), { }, std::nullopt, { } } );
            out.fields.push_back( DecodedField { QStringLiteral( "Trailing Attributes" ), QStringLiteral( "%1 byte(s)" ).arg( r->GetTrailingAttributes( ).size( ) ), { }, std::nullopt, { } } );
            return out;
        }
        if ( auto const* r { rec->As<Omf::OmfRegintRecord>( ) }; r ) {
            DecodedField listField { QStringLiteral( "Register Initializers" ), QStringLiteral( "%1 entry(ies)" ).arg( r->GetEntries( ).size( ) ), { }, std::nullopt, { } };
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
                    listField.children.push_back( DecodeFixupTargetSpec( QStringLiteral( "[%1] %2" ).arg( i ).arg( regName ), e.relocTarget, document, d, m, settings ) );
                } else {
                    listField.children.push_back( DecodedField { QStringLiteral( "[%1] %2" ).arg( i ).arg( regName ), QStringLiteral( "Frame %1" ).arg( Hex16( e.explicitFrame ) ), { }, std::nullopt, { } } );
                }
            }
            out.fields.push_back( std::move( listField ) );
            return out;
        }
        if ( auto const* r { rec->As<Omf::OmfRedataRecord>( ) }; r ) {
            out.fields.push_back( DecodeFixupTargetSpec( QStringLiteral( "Base Location" ), r->GetBaseSpec( ), document, d, m, settings ) );
            out.fields.push_back( DecodedField { QStringLiteral( "Data Length" ), QStringLiteral( "%1 byte(s)" ).arg( r->GetData( ).size( ) ), { }, std::nullopt, { } } );
            return out;
        }
        if ( auto const* r { rec->As<Omf::OmfRidataRecord>( ) }; r ) {
            out.fields.push_back( DecodeFixupTargetSpec( QStringLiteral( "Base Location" ), r->GetBaseSpec( ), document, d, m, settings ) );
            DecodedField bf { QStringLiteral( "Iterated Blocks" ), QStringLiteral( "%1 block(s)" ).arg( r->GetBlocks( ).size( ) ), { }, std::nullopt, { } };
            for ( std::size_t i { }, limit { r->GetBlocks( ).size( ) }; i < limit; ++i ) {
                bf.children.push_back( DecodeIteratedBlockField( r->GetBlocks( )[i], static_cast<int>( i ) ) );
            }
            out.fields.push_back( std::move( bf ) );
            return out;
        }
        if ( auto const* r { rec->As<Omf::OmfOvldefRecord>( ) }; r ) {
            out.fields.push_back( DecodedField { QStringLiteral( "Overlay Name" ), DecodeToQString( r->GetOverlayName( ), settings.codePage ), { }, std::nullopt, { } } );
            out.fields.push_back( DecodedField { QStringLiteral( "Location" ), QStringLiteral( "Block %1 + %2" ).arg( r->GetLocationBlock( ) ).arg( r->GetLocationByteOffset( ) ), { }, std::nullopt, { } } );
            out.fields.push_back( DecodedField { QStringLiteral( "Attributes" ), Hex8( r->GetOverlayAttributes( ) ), { }, std::nullopt, { } } );
            return out;
        }
        if ( auto const* r { rec->As<Omf::OmfEndrecRecord>( ) }; r ) {
            out.fields.push_back( DecodedField { QStringLiteral( "End Type" ), ( r->GetEndType( ) == Omf::OmfEndrecRecord::EndType::Overlay ) ? QStringLiteral( "Overlay (0)" ) : QStringLiteral( "Block (1)" ), { }, std::nullopt, { } } );
            return out;
        }
        if ( auto const* r { rec->As<Omf::OmfBlkdefRecord>( ) }; r ) {
            out.fields.push_back( DecodedField { QStringLiteral( "Block Name" ), DecodeToQString( r->GetBlockName( ), settings.codePage ), { }, std::nullopt, { } } );
            out.fields.push_back( MakeGroupRefField( QStringLiteral( "Base Group" ),     document, d, m, r->GetBaseGroup( ),   settings ) );
            out.fields.push_back( MakeSegmentRefField( QStringLiteral( "Base Segment" ), document, d, m, r->GetBaseSegment( ), settings ) );
            out.fields.push_back( DecodedField { QStringLiteral( "Offset" ), Hex32( r->GetBlockOffset( ) ), { }, std::nullopt, { } } );
            out.fields.push_back( DecodedField { QStringLiteral( "Length" ), Hex32( r->GetBlockLength( ) ), { }, std::nullopt, { } } );
            out.fields.push_back( DecodedField { QStringLiteral( "Procedure Flags" ), Hex8( r->GetProcedureFlags( ) ), { }, std::nullopt, { } } );
            return out;
        }
        if ( rec->As<Omf::OmfBlkendRecord>( ) != nullptr ) {
            out.fields.push_back( DecodedField { QStringLiteral( "Block End" ), QStringLiteral( "Closes innermost BLKDEF scope" ), { }, std::nullopt, { } } );
            return out;
        }
        if ( auto const* r { rec->As<Omf::OmfDebsymRecord>( ) }; r ) {
            out.fields.push_back( DecodedField { QStringLiteral( "Frame Method" ), Hex8( r->GetFrameMethod( ) ), { }, std::nullopt, { } } );
            out.fields.push_back( DecodeFixupTargetSpec( QStringLiteral( "Base Spec" ), r->GetBaseSpec( ), document, d, m, settings ) );
            DecodedField listField { QStringLiteral( "Debug Symbols" ), QStringLiteral( "%1 symbol(s)" ).arg( r->GetSymbols( ).size( ) ), { }, std::nullopt, { } };
            for ( std::size_t i { }, limit { r->GetSymbols( ).size( ) }; i < limit; ++i ) {
                auto const& sym { r->GetSymbols( )[i] };
                listField.children.push_back( DecodedField { QStringLiteral( "[%1] %2" ).arg( i ).arg( FormatSymbolForDisplay( sym.name, settings ) ), Hex32( sym.offset ), { }, std::nullopt, { } } );
            }
            out.fields.push_back( std::move( listField ) );
            return out;
        }
        if ( auto const* r { rec->As<Omf::OmfPedataRecord>( ) }; r ) {
            out.fields.push_back( DecodedField { QStringLiteral( "Frame Number" ), Hex16( r->GetFrameNumber( ) ), { }, std::nullopt, { } } );
            out.fields.push_back( DecodedField { QStringLiteral( "Offset" ),       Hex8( r->GetOffset( ) ),       { }, std::nullopt, { } } );
            out.fields.push_back( DecodedField { QStringLiteral( "Data Length" ),  QStringLiteral( "%1 byte(s)" ).arg( r->GetData( ).size( ) ), { }, std::nullopt, { } } );
            return out;
        }
        if ( auto const* r { rec->As<Omf::OmfPidataRecord>( ) }; r ) {
            out.fields.push_back( DecodedField { QStringLiteral( "Frame Number" ), Hex16( r->GetFrameNumber( ) ), { }, std::nullopt, { } } );
            out.fields.push_back( DecodedField { QStringLiteral( "Offset" ),       Hex8( r->GetOffset( ) ),       { }, std::nullopt, { } } );
            DecodedField bf { QStringLiteral( "Iterated Blocks" ), QStringLiteral( "%1 block(s)" ).arg( r->GetBlocks( ).size( ) ), { }, std::nullopt, { } };
            for ( std::size_t i { }, limit { r->GetBlocks( ).size( ) }; i < limit; ++i ) {
                bf.children.push_back( DecodeIteratedBlockField( r->GetBlocks( )[i], static_cast<int>( i ) ) );
            }
            out.fields.push_back( std::move( bf ) );
            return out;
        }
        if ( auto const* r { rec->As<Omf::OmfLibhedRecord>( ) }; r ) {
            out.fields.push_back( DecodedField { QStringLiteral( "Module Count" ), QString::number( r->GetModuleCount( ) ), { }, std::nullopt, { } } );
            out.fields.push_back( DecodedField { QStringLiteral( "Dictionary Location" ), QStringLiteral( "Block %1 + %2" ).arg( r->GetDictionaryBlockNumber( ) ).arg( r->GetDictionaryByteOffset( ) ), { }, std::nullopt, { } } );
            out.fields.push_back( DecodedField { QStringLiteral( "Flags" ), Hex8( r->GetFlags( ) ), { }, std::nullopt, { } } );
            return out;
        }
        if ( auto const* r { rec->As<Omf::OmfLibnamRecord>( ) }; r ) {
            DecodedField listField { QStringLiteral( "Module Names" ), QStringLiteral( "%1 module(s)" ).arg( r->GetModuleNames( ).size( ) ), { }, std::nullopt, { } };
            for ( std::size_t i { }, limit { r->GetModuleNames( ).size( ) }; i < limit; ++i ) {
                listField.children.push_back( DecodedField { QStringLiteral( "[%1]" ).arg( i ), DecodeToQString( r->GetModuleNames( )[i], settings.codePage ), { }, std::nullopt, { } } );
            }
            out.fields.push_back( std::move( listField ) );
            return out;
        }
        if ( auto const* r { rec->As<Omf::OmfLiblocRecord>( ) }; r ) {
            DecodedField listField { QStringLiteral( "Module Locations" ), QStringLiteral( "%1 entry(ies)" ).arg( r->GetLocations( ).size( ) ), { }, std::nullopt, { } };
            for ( std::size_t i { }, limit { r->GetLocations( ).size( ) }; i < limit; ++i ) {
                auto const& loc { r->GetLocations( )[i] };
                listField.children.push_back( DecodedField { QStringLiteral( "[%1]" ).arg( i ), QStringLiteral( "Block %1 + %2" ).arg( loc.blockNumber ).arg( loc.byteOffset ), { }, std::nullopt, { } } );
            }
            out.fields.push_back( std::move( listField ) );
            return out;
        }
        if ( auto const* r { rec->As<Omf::OmfLibdicRecord>( ) }; r ) {
            DecodedField groupsField { QStringLiteral( "Public Groups" ), QStringLiteral( "%1 module group(s)" ).arg( r->GetModulePublicGroups( ).size( ) ), { }, std::nullopt, { } };
            for ( std::size_t i { }, limit { r->GetModulePublicGroups( ).size( ) }; i < limit; ++i ) {
                auto const& grp { r->GetModulePublicGroups( )[i] };
                DecodedField gf { QStringLiteral( "Module #%1" ).arg( i + 1u ), QStringLiteral( "%1 symbol(s)" ).arg( grp.size( ) ), { }, std::nullopt, { } };
                for ( auto const& sym : grp ) {
                    gf.children.push_back( DecodedField { FormatSymbolForDisplay( sym, settings ), { }, { }, std::nullopt, { } } );
                }
                groupsField.children.push_back( std::move( gf ) );
            }
            out.fields.push_back( std::move( groupsField ) );
            return out;
        }
        if ( auto const* r { rec->As<Omf::OmfMsLibHeaderRecord>( ) }; r ) {
            out.fields.push_back( DecodedField { QStringLiteral( "Page Size" ), QStringLiteral( "%1 bytes" ).arg( r->GetPageSize( ) ), { }, std::nullopt, { } } );
            out.fields.push_back( DecodedField { QStringLiteral( "Dictionary File Offset" ), Hex32( r->GetDictionaryFileOffset( ) ), QString::number( r->GetDictionaryFileOffset( ) ), std::nullopt, { } } );
            out.fields.push_back( DecodedField { QStringLiteral( "Dictionary Block Count" ), QStringLiteral( "%1 (512-byte blocks)" ).arg( r->GetDictionaryBlockCount( ) ), { }, std::nullopt, { } } );
            out.fields.push_back( DecodedField { QStringLiteral( "Flags" ), QStringLiteral( "%1 (Case-Sensitive=%2)" ).arg( Hex8( r->GetFlags( ) ), BoolStr( r->IsCaseSensitive( ) ) ), { }, std::nullopt, { } } );
            out.fields.push_back( DecodedField { QStringLiteral( "Header Padding" ), QStringLiteral( "%1 byte(s)" ).arg( r->GetPaddingBytes( ).size( ) ), { }, std::nullopt, { } } );
            return out;
        }
        if ( auto const* r { rec->As<Omf::OmfMsLibEndRecord>( ) }; r ) {
            out.fields.push_back( DecodedField { QStringLiteral( "Alignment Padding" ), QStringLiteral( "%1 byte(s) (+ 1 trailer byte)" ).arg( r->GetPaddingBytes( ).size( ) ), { }, std::nullopt, { } } );
            return out;
        }

        out.fields.push_back( DecodedField { QStringLiteral( "Raw Unknown Record" ), QStringLiteral( "%1 payload byte(s)" ).arg( out.payloadSize ), PrintablePreview( rec->GetRawPayload( ), settings.codePage ), std::nullopt, { } } );
        return out;
    }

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

        // Segments summary
        DecodedField segsField { QStringLiteral( "Segments" ), { }, { }, std::nullopt, { } };
        DecodedField pubsField { QStringLiteral( "Public & Communal Definitions" ), { }, { }, std::nullopt, { } };
        DecodedField extsField { QStringLiteral( "External Declarations" ), { }, { }, std::nullopt, { } };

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
                    QStringLiteral( "Click to jump to SEGDEF" ),
                    loc,
                    { }
                } );
                ++segNum;
            } else if ( auto const* pub { recs[r]->As<Omf::OmfPubdefRecord>( ) }; pub ) {
                for ( auto const& sym : pub->GetSymbols( ) ) {
                    pubsField.children.push_back( DecodedField {
                        FormatSymbolForDisplay( sym.name, settings ),
                        QStringLiteral( "%1 | Seg#%2 + %3" ).arg( pub->IsLocal( ) ? QStringLiteral( "LPUBDEF" ) : QStringLiteral( "PUBDEF" ) ).arg( pub->GetBaseSegment( ).value ).arg( Hex32( sym.offset ) ),
                        QStringLiteral( "Click to jump to record" ),
                        loc,
                        { }
                    } );
                }
            } else if ( auto const* ext { recs[r]->As<Omf::OmfExtdefRecord>( ) }; ext ) {
                for ( auto const& sym : ext->GetSymbols( ) ) {
                    extsField.children.push_back( DecodedField {
                        FormatSymbolForDisplay( sym.name, settings ),
                        ext->IsLocal( ) ? QStringLiteral( "LEXTDEF" ) : QStringLiteral( "EXTDEF" ),
                        QStringLiteral( "Click to jump to record" ),
                        loc,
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
            { }
        } );
        out.fields.push_back( DecodedField { QStringLiteral( "Modules" ),       QString::number( f.GetModules( ).size( ) ),                 { }, std::nullopt, { } } );
        out.fields.push_back( DecodedField { QStringLiteral( "Total Records" ), QString::number( f.GetRecords( ).size( ) ),                 { }, std::nullopt, { } } );
        out.fields.push_back( DecodedField { QStringLiteral( "Original Size" ), QStringLiteral( "%1 byte(s)" ).arg( document.GetOriginalBytes( ).size( ) ), { }, std::nullopt, { } } );
        out.fields.push_back( DecodedField { QStringLiteral( "Checksum Warnings on Load" ), QString::number( document.GetLoadChecksumWarnings( ).size( ) ), { }, std::nullopt, { } } );

        if ( auto const* hdr { f.GetMsLibHeader( ) }; hdr != nullptr ) {
            out.fields.push_back( DecodedField { QStringLiteral( "MS .LIB Page Size" ),   QStringLiteral( "%1 bytes" ).arg( hdr->GetPageSize( ) ), { }, std::nullopt, { } } );
            out.fields.push_back( DecodedField { QStringLiteral( "MS .LIB Dict Offset" ), Hex32( hdr->GetDictionaryFileOffset( ) ), { }, std::nullopt, { } } );
            out.fields.push_back( DecodedField { QStringLiteral( "MS .LIB Dict Blocks" ), QString::number( hdr->GetDictionaryBlockCount( ) ), { }, std::nullopt, { } } );
            out.fields.push_back( DecodedField { QStringLiteral( "Case-Sensitive Dict" ), BoolStr( hdr->IsCaseSensitive( ) ), { }, std::nullopt, { } } );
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
        out.title      = QStringLiteral( "MS-DOS .LIB Hashed Dictionary" );
        out.fileOffset = document.ComputeMsLibDictionaryOffset( );
        out.payloadSize = dictBytes.size( );
        out.totalSize   = dictBytes.size( );
        out.subtitle   = QStringLiteral( "Offset %1 | %2 byte(s) | %3 block(s)" )
            .arg( Hex32( static_cast<std::uint32_t>( out.fileOffset ) ) )
            .arg( dictBytes.size( ) )
            .arg( dictBytes.size( ) / 512u );

        // Build map from module page number -> module index so dictionary entries can link to the module's first record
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

        DecodedField tableField { QStringLiteral( "Indexed Public Symbols" ), QStringLiteral( "%1 symbol(s)" ).arg( entries.size( ) ), { }, std::nullopt, { } };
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
                { }
            } );
        }
        out.fields.push_back( std::move( tableField ) );
        return out;
    }

} // namespace OmfExplorer

