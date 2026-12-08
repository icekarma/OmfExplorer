#include "disasm/X86Disassembler.h"

#include <Zydis.h>

#include <cstddef>
#include <cstdint>

#include <algorithm>
#include <map>
#include <variant>
#include <vector>

#include <QCoreApplication>

namespace OmfExplorer {

    namespace {

        struct DataChunk {
            std::uint32_t                  segmentOffset  { };
            std::vector<std::byte>         bytes;
            std::vector<AttachedFixupSpan> fixups;
            RecordLocation                 sourceLocation { };
        };

        Omf::SegmentIndex FindSegmentIndexForSegdefRecord(
            Omf::OmfModule const& module,
            int const             segdefRecordIndex
        ) noexcept {
            std::uint16_t segIdx { 0u };
            auto const recs { module.GetRecords( ) };
            for ( std::size_t r { }, limit { recs.size( ) }; r < limit; ++r ) {
                if ( recs[r]->As<Omf::OmfSegdefRecord>( ) != nullptr ) {
                    ++segIdx;
                    if ( static_cast<int>( r ) == segdefRecordIndex ) {
                        return Omf::SegmentIndex { segIdx };
                    }
                }
            }
            return Omf::SegmentIndex { 0u };
        }

        Omf::OmfSegdefRecord const* FindSegdefByIndex(
            Omf::OmfModule const&   module,
            Omf::SegmentIndex const targetSeg
        ) noexcept {
            if ( !targetSeg.IsValid( ) ) {
                return nullptr;
            }
            std::uint16_t cur { 0u };
            for ( auto const& recPtr : module.GetRecords( ) ) {
                if ( auto const* seg { recPtr->As<Omf::OmfSegdefRecord>( ) }; seg != nullptr ) {
                    ++cur;
                    if ( cur == targetSeg.value ) {
                        return seg;
                    }
                }
            }
            return nullptr;
        }

        void CollectSegmentAnnotations(
            Omf::OmfModule const&                            module,
            Omf::SegmentIndex const                          segIndex,
            DisplaySettings const&                           settings,
            std::map<std::uint32_t, QStringList>&            outLabels,
            std::map<std::uint32_t, std::vector<std::uint16_t>>& outLines
        ) {
            if ( !segIndex.IsValid( ) ) {
                return;
            }
            for ( auto const& recPtr : module.GetRecords( ) ) {
                Omf::OmfRecord const& rec { *recPtr };
                if ( auto const* pub { rec.As<Omf::OmfPubdefRecord>( ) }; pub && ( pub->GetBaseSegment( ) == segIndex ) ) {
                    for ( auto const& sym : pub->GetSymbols( ) ) {
                        QString const label { FormatSymbolForDisplay( sym.name, settings ) };
                        if ( !label.isEmpty( ) && !outLabels[sym.offset].contains( label ) ) {
                            outLabels[sym.offset].append( label );
                        }
                    }
                } else if ( auto const* loc { rec.As<Omf::OmfLocsymRecord>( ) }; loc && ( loc->GetBaseSegment( ) == segIndex ) ) {
                    for ( auto const& sym : loc->GetSymbols( ) ) {
                        QString const label { FormatSymbolForDisplay( sym.name, settings ) };
                        if ( !label.isEmpty( ) && !outLabels[sym.offset].contains( label ) ) {
                            outLabels[sym.offset].append( label );
                        }
                    }
                } else if ( auto const* lin { rec.As<Omf::OmfLinnumRecord>( ) }; lin && ( lin->GetBaseSegment( ) == segIndex ) ) {
                    for ( auto const& entry : lin->GetEntries( ) ) {
                        auto& vec { outLines[entry.offset] };
                        if ( std::find( vec.begin( ), vec.end( ), entry.lineNumber ) == vec.end( ) ) {
                            vec.push_back( entry.lineNumber );
                        }
                    }
                }
            }
        }

        void CollectComdatAnnotations(
            Omf::OmfModule const&                            module,
            Omf::NameIndex const                             pubNameIdx,
            DisplaySettings const&                           settings,
            std::map<std::uint32_t, QStringList>&            outLabels,
            std::map<std::uint32_t, std::vector<std::uint16_t>>& outLines
        ) {
            if ( !pubNameIdx.IsValid( ) ) {
                return;
            }
            if ( auto const resolved { module.ResolveName( pubNameIdx ) }; resolved.has_value( ) ) {
                QString const label { FormatSymbolForDisplay( *resolved, settings ) };
                if ( !label.isEmpty( ) ) {
                    outLabels[0u].append( label );
                }
            }
            for ( auto const& recPtr : module.GetRecords( ) ) {
                if ( auto const* linsym { recPtr->As<Omf::OmfLinsymRecord>( ) }; linsym && ( linsym->GetSymbolNameIndex( ) == pubNameIdx ) ) {
                    for ( auto const& entry : linsym->GetEntries( ) ) {
                        auto& vec { outLines[entry.offset] };
                        if ( std::find( vec.begin( ), vec.end( ), entry.lineNumber ) == vec.end( ) ) {
                            vec.push_back( entry.lineNumber );
                        }
                    }
                }
            }
        }

        void DisassembleChunk(
            DataChunk const&                                     chunk,
            ZydisDecoder const&                                  decoder,
            ZydisFormatter const&                                formatter,
            std::map<std::uint32_t, QStringList> const&          labelsByOffset,
            std::map<std::uint32_t, std::vector<std::uint16_t>> const& linesByOffset,
            std::vector<DisasmInstruction>&                      outInstructions
        ) {
            std::size_t const total { chunk.bytes.size( ) };
            std::size_t       pos   { 0u };

            ZydisDecodedInstruction insn;
            ZydisDecodedOperand     operands[ZYDIS_MAX_OPERAND_COUNT];
            char                    textBuf[256] { };

            while ( pos < total ) {
                std::uint32_t const segOff { static_cast<std::uint32_t>( chunk.segmentOffset + pos ) };
                DisasmInstruction   row;
                row.segmentOffset      = segOff;
                row.recordByteOffset   = pos;
                row.sourceDataLocation = chunk.sourceLocation;

                if ( auto const it { labelsByOffset.find( segOff ) }; it != labelsByOffset.end( ) ) {
                    row.labels = it->second;
                }
                if ( auto const it { linesByOffset.find( segOff ) }; it != linesByOffset.end( ) ) {
                    row.lineNumbers = it->second;
                }

                ZyanStatus const decStatus {
                    ZydisDecoderDecodeFull(
                        &decoder,
                        chunk.bytes.data( ) + pos,
                        total - pos,
                        &insn,
                        operands
                    )
                };

                if ( ZYAN_SUCCESS( decStatus ) && ( insn.length > 0u ) ) {
                    row.length             = insn.length;
                    row.isValidInstruction = true;
                    row.bytes.assign(
                        chunk.bytes.begin( ) + static_cast<std::ptrdiff_t>( pos ),
                        chunk.bytes.begin( ) + static_cast<std::ptrdiff_t>( pos + insn.length )
                    );

                    ZyanStatus const fmtStatus {
                        ZydisFormatterFormatInstruction(
                            &formatter,
                            &insn,
                            operands,
                            insn.operand_count_visible,
                            textBuf,
                            sizeof( textBuf ),
                            static_cast<ZyanU64>( segOff ),
                            ZYAN_NULL
                        )
                    };
                    if ( ZYAN_SUCCESS( fmtStatus ) ) {
                        row.text = QString::fromLatin1( textBuf );
                    } else {
                        row.text = QStringLiteral( "<format error>" );
                    }
                } else {
                    row.length             = 1u;
                    row.isValidInstruction = false;
                    row.bytes.push_back( chunk.bytes[pos] );
                    row.text = QStringLiteral( "db %1" ).arg( FormatHex8( static_cast<std::uint8_t>( chunk.bytes[pos] ) ) );
                }

                // Attach any FIXUPP spans overlapping [pos, pos + row.length)
                std::size_t const insnEnd { pos + row.length };
                for ( AttachedFixupSpan const& sp : chunk.fixups ) {
                    std::size_t const spEnd { sp.byteOffset + std::max<std::size_t>( sp.byteLength, 1u ) };
                    if ( ( sp.byteOffset < insnEnd ) && ( spEnd > pos ) ) {
                        row.fixups.push_back( sp );
                    }
                }

                pos += row.length;
                outInstructions.push_back( std::move( row ) );
            }
        }

    } // anonymous namespace

    bool X86Disassembler::CanDisassembleRecord( Omf::OmfRecord const* const record ) noexcept {
        if ( record == nullptr ) {
            return false;
        }
        return ( record->As<Omf::OmfLedataRecord>( ) != nullptr )
            || ( record->As<Omf::OmfLidataRecord>( ) != nullptr )
            || ( record->As<Omf::OmfComdatRecord>( ) != nullptr )
            || ( record->As<Omf::OmfSegdefRecord>( ) != nullptr );
    }

    DisasmResult X86Disassembler::Disassemble(
        OmfDocument const&    document,
        RecordLocation const& location,
        DisasmOptions const&  options
    ) {
        DisasmResult result;
        if ( !location.IsValid( ) || location.isLeading || location.isTrailing || ( location.moduleIndex < 0 ) ) {
            return result;
        }

        auto const& modules { document.GetFile( ).GetModules( ) };
        if ( static_cast<std::size_t>( location.moduleIndex ) >= modules.size( ) ) {
            return result;
        }
        Omf::OmfModule const&       module { modules[static_cast<std::size_t>( location.moduleIndex )] };
        Omf::OmfRecord const* const rec    { document.GetRecordAt( location )                           };
        if ( !CanDisassembleRecord( rec ) ) {
            return result;
        }

        Omf::SegmentIndex                                   targetSeg { 0u };
        Omf::NameIndex                                      comdatPub { 0u };
        bool                                                isComdat  { false };
        bool                                                wantWhole { options.wholeSegment };
        std::vector<DataChunk>                              chunks;
        std::map<std::uint32_t, QStringList>                labelsByOffset;
        std::map<std::uint32_t, std::vector<std::uint16_t>> linesByOffset;

        if ( auto const* segdef { rec->As<Omf::OmfSegdefRecord>( ) }; segdef != nullptr ) {
            targetSeg = FindSegmentIndexForSegdefRecord( module, location.recordIndex );
            wantWhole = true;
        } else if ( auto const* led { rec->As<Omf::OmfLedataRecord>( ) }; led != nullptr ) {
            targetSeg = led->GetSegmentIndex( );
            if ( !wantWhole ) {
                DataChunk c;
                c.segmentOffset  = led->GetDataOffset( );
                c.bytes.assign( led->GetData( ).begin( ), led->GetData( ).end( ) );
                c.fixups         = RecordSchema::CollectAttachedFixups( document, location, options.displaySettings );
                c.sourceLocation = location;
                chunks.push_back( std::move( c ) );
            }
        } else if ( auto const* lid { rec->As<Omf::OmfLidataRecord>( ) }; lid != nullptr ) {
            targetSeg = lid->GetSegmentIndex( );
            if ( !wantWhole ) {
                auto const exp { ExpandIteratedBlocks( lid->GetBlocks( ) ) };
                DataChunk  c;
                c.segmentOffset  = lid->GetDataOffset( );
                c.bytes          = exp.bytes;
                c.fixups         = RecordSchema::CollectAttachedFixups( document, location, options.displaySettings );
                c.sourceLocation = location;
                chunks.push_back( std::move( c ) );
            }
        } else if ( auto const* cd { rec->As<Omf::OmfComdatRecord>( ) }; cd != nullptr ) {
            isComdat  = true;
            comdatPub = cd->GetPublicNameIndex( );
            targetSeg = cd->GetPublicBaseSegment( );
            DataChunk c;
            c.segmentOffset  = cd->GetDataOffset( );
            c.fixups         = RecordSchema::CollectAttachedFixups( document, location, options.displaySettings );
            c.sourceLocation = location;
            if ( std::holds_alternative<std::vector<std::byte>>( cd->GetDataPayload( ) ) ) {
                auto const& raw { std::get<std::vector<std::byte>>( cd->GetDataPayload( ) ) };
                c.bytes.assign( raw.begin( ), raw.end( ) );
            } else {
                auto const& blocks { std::get<std::vector<Omf::OmfLidataRecord::IteratedDataBlock>>( cd->GetDataPayload( ) ) };
                c.bytes = ExpandIteratedBlocks( blocks ).bytes;
            }
            chunks.push_back( std::move( c ) );
        }

        if ( wantWhole && !isComdat && targetSeg.IsValid( ) ) {
            auto const recs { module.GetRecords( ) };
            for ( std::size_t r { }, limit { recs.size( ) }; r < limit; ++r ) {
                RecordLocation const rLoc { location.documentIndex, location.moduleIndex, static_cast<int>( r ), false, false };
                if ( auto const* led { recs[r]->As<Omf::OmfLedataRecord>( ) }; led && ( led->GetSegmentIndex( ) == targetSeg ) ) {
                    DataChunk c;
                    c.segmentOffset  = led->GetDataOffset( );
                    c.bytes.assign( led->GetData( ).begin( ), led->GetData( ).end( ) );
                    c.fixups         = RecordSchema::CollectAttachedFixups( document, rLoc, options.displaySettings );
                    c.sourceLocation = rLoc;
                    chunks.push_back( std::move( c ) );
                } else if ( auto const* lid { recs[r]->As<Omf::OmfLidataRecord>( ) }; lid && ( lid->GetSegmentIndex( ) == targetSeg ) ) {
                    DataChunk c;
                    c.segmentOffset  = lid->GetDataOffset( );
                    c.bytes          = ExpandIteratedBlocks( lid->GetBlocks( ) ).bytes;
                    c.fixups         = RecordSchema::CollectAttachedFixups( document, rLoc, options.displaySettings );
                    c.sourceLocation = rLoc;
                    chunks.push_back( std::move( c ) );
                }
            }
            std::stable_sort( chunks.begin( ), chunks.end( ), []( DataChunk const& a, DataChunk const& b ) {
                return a.segmentOffset < b.segmentOffset;
            } );
        }

        // Determine 16-bit vs. 32-bit mode
        Omf::OmfSegdefRecord const* const segdef { FindSegdefByIndex( module, targetSeg ) };
        bool use32 { false };
        if ( options.bitMode == DisasmBitMode::Mode16 ) {
            use32 = false;
        } else if ( options.bitMode == DisasmBitMode::Mode32 ) {
            use32 = true;
        } else if ( segdef != nullptr ) {
            use32 = segdef->IsUse32( );
        } else {
            use32 = rec->Is32Bit( );
        }
        result.resolved32Bit = use32;

        if ( isComdat ) {
            CollectComdatAnnotations( module, comdatPub, options.displaySettings, labelsByOffset, linesByOffset );
        } else {
            CollectSegmentAnnotations( module, targetSeg, options.displaySettings, labelsByOffset, linesByOffset );
        }

        ZydisDecoder decoder;
        ZydisDecoderInit(
            &decoder,
            use32 ? ZYDIS_MACHINE_MODE_LEGACY_32 : ZYDIS_MACHINE_MODE_LEGACY_16,
            use32 ? ZYDIS_STACK_WIDTH_32         : ZYDIS_STACK_WIDTH_16
        );

        ZydisFormatter formatter;
        ZydisFormatterInit(
            &formatter,
            ( options.syntax == DisasmSyntax::Masm ) ? ZYDIS_FORMATTER_STYLE_INTEL_MASM : ZYDIS_FORMATTER_STYLE_INTEL
        );
        ZydisFormatterSetProperty( &formatter, ZYDIS_FORMATTER_PROP_HEX_UPPERCASE, ZYAN_TRUE );

        if ( !chunks.empty( ) ) {
            result.baseOffset = chunks.front( ).segmentOffset;
        }
        for ( DataChunk const& chunk : chunks ) {
            result.totalBytes += chunk.bytes.size( );
            DisassembleChunk( chunk, decoder, formatter, labelsByOffset, linesByOffset, result.instructions );
        }

        QString scopeLabel;
        if ( isComdat ) {
            QString const symName {
                DecodeToQString( module.ResolveName( comdatPub ).value_or( "" ), options.displaySettings.codePage )
            };
            scopeLabel = QStringLiteral( "COMDAT %1" ).arg( symName.isEmpty( ) ? QStringLiteral( "#%1" ).arg( comdatPub.value ) : symName );
        } else {
            QString segName;
            if ( segdef != nullptr ) {
                segName = DecodeToQString( module.ResolveName( segdef->GetSegmentNameIndex( ) ).value_or( "" ), options.displaySettings.codePage );
            }
            scopeLabel = QStringLiteral( "%1Seg#%2%3" )
                .arg( wantWhole ? QStringLiteral( "Segment " ) : QString { } )
                .arg( targetSeg.value )
                .arg( segName.isEmpty( ) ? QString { } : QStringLiteral( " (%1)" ).arg( segName ) );
        }

        result.headerSummary = QStringLiteral( "%1 | %2 | %3 | %4" )
            .arg(
                scopeLabel,
                use32 ? QStringLiteral( "32-bit x86 (USE32)" ) : QStringLiteral( "16-bit x86 (USE16)" ),
                QCoreApplication::translate( "OmfExplorer", "%n instruction(s)", nullptr, static_cast<int>( result.instructions.size( ) ) ),
                FormatByteCount( result.totalBytes )
            );
        return result;
    }

    QString X86Disassembler::FormatAsText(
        DisasmResult const& result,
        bool const          showLabels,
        bool const          showLines
    ) {
        QString out;
        out.append( QStringLiteral( "; %1\n" ).arg( result.headerSummary ) );

        int const offsetWidth { result.resolved32Bit ? 8 : 4 };
        for ( DisasmInstruction const& insn : result.instructions ) {
            if ( showLines && !insn.lineNumbers.empty( ) ) {
                QStringList lineStrs;
                for ( std::uint16_t const ln : insn.lineNumbers ) {
                    lineStrs.append( QString::number( ln ) );
                }
                out.append( QStringLiteral( "; Line %1\n" ).arg( lineStrs.join( QStringLiteral( ", " ) ) ) );
            }
            if ( showLabels && !insn.labels.empty( ) ) {
                for ( QString const& lbl : insn.labels ) {
                    out.append( QStringLiteral( "%1:\n" ).arg( lbl ) );
                }
            }

            QString bytesStr;
            for ( std::size_t i { }, limit { insn.bytes.size( ) }; i < limit; ++i ) {
                if ( i > 0u ) { bytesStr.append( QLatin1Char( ' ' ) ); }
                bytesStr.append( QStringLiteral( "%1" ).arg( static_cast<unsigned>( insn.bytes[i] ), 2, 16, QLatin1Char( '0' ) ).toUpper( ) );
            }

            QString line {
                QStringLiteral( "  %1  %2  %3" )
                    .arg( FormatHex( insn.segmentOffset, offsetWidth ) )
                    .arg( bytesStr, -24 )
                    .arg( insn.text )
            };

            if ( !insn.fixups.empty( ) ) {
                QStringList fxStrs;
                for ( AttachedFixupSpan const& fx : insn.fixups ) {
                    fxStrs.append( QStringLiteral( "FIXUPP %1 (%2) -> %3" )
                        .arg( fx.locationLabel, fx.isSegmentRel ? QStringLiteral( "Seg-Rel" ) : QStringLiteral( "Self-Rel" ), fx.targetSummary ) );
                }
                line.append( QStringLiteral( "    ; %1" ).arg( fxStrs.join( QStringLiteral( " | " ) ) ) );
            }
            line.append( QLatin1Char( '\n' ) );
            out.append( line );
        }

        return out;
    }

} // namespace OmfExplorer

