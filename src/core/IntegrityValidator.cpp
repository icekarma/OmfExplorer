#include "core/IntegrityValidator.h"

#include <cstddef>
#include <cstdint>

#include <utility>
#include <variant>

#include <QCoreApplication>

namespace OmfExplorer {

    namespace {

        bool IsDataRecordForFixupp( Omf::RecordType const t ) noexcept {
            switch ( t ) {
                case Omf::RecordType::Ledata:
                case Omf::RecordType::Ledata32:
                case Omf::RecordType::Lidata:
                case Omf::RecordType::Lidata32:
                case Omf::RecordType::Comdat:
                case Omf::RecordType::Comdat32:
                case Omf::RecordType::Redata:
                case Omf::RecordType::Ridata:
                case Omf::RecordType::Fixupp:
                case Omf::RecordType::Fixupp32:
                    return true;
                default:
                    return false;
            }
        }

        QString MakeRecLabel( int const recIdx, Omf::RecordType const type ) {
            std::string_view const name { GetRecordTypeName( type ) };
            return QStringLiteral( "[%1] %2" )
                .arg( recIdx )
                .arg( QString::fromLatin1( name.data( ), static_cast<qsizetype>( name.size( ) ) ) );
        }

    } // anonymous namespace

    std::vector<DiagnosticItem> IntegrityValidator::ValidateDocument(
        OmfDocument const&     document,
        int const              docIndex,
        DisplaySettings const& settings
    ) {
        std::vector<DiagnosticItem> out;
        QString const&              fileName { document.GetDisplayName( ) };
        Omf::OmfFile const&         file     { document.GetFile( )        };

        auto emitDiag = [&](
            DiagnosticSeverity const sev,
            int const                modIdx,
            RecordLocation const&    loc,
            QString const&           modName,
            QString const&           recLabel,
            QString const&           code,
            QString const&           msg
        ) {
            out.push_back( DiagnosticItem { sev, docIndex, modIdx, loc, fileName, modName, recLabel, code, msg } );
        };

        auto checkChecksum = [&]( Omf::OmfRecord const& rec, int const modIdx, RecordLocation const& loc, QString const& modName, QString const& recLabel ) {
            Omf::RecordType const t       { rec.GetRecordType( ) };
            bool const            isMsLib { ( t == Omf::RecordType::MsLibHeader ) || ( t == Omf::RecordType::MsLibEnd ) };
            if ( !isMsLib && !rec.HasValidChecksum( ) ) {
                emitDiag(
                    DiagnosticSeverity::Warning,
                    modIdx,
                    loc,
                    modName,
                    recLabel,
                    QStringLiteral( "CHK001" ),
                    QStringLiteral( "Invalid checksum: stored %1, expected %2" )
                        .arg( FormatHex8( rec.GetOriginalChecksum( ) ), FormatHex8( rec.ComputeChecksum( ) ) )
                );
            }
        };

        auto const leading { file.GetLeadingRecords( ) };
        for ( std::size_t i { }, limit { leading.size( ) }; i < limit; ++i ) {
            RecordLocation const loc { docIndex, -1, static_cast<int>( i ), true, false };
            checkChecksum( *leading[i], -1, loc, QStringLiteral( "<Library>" ), MakeRecLabel( static_cast<int>( i ), leading[i]->GetRecordType( ) ) );
        }

        auto const& modules { file.GetModules( ) };
        for ( std::size_t m { }, modLimit { modules.size( ) }; m < modLimit; ++m ) {
            Omf::OmfModule const& mod     { modules[m] };
            int const             modIdx  { static_cast<int>( m ) };
            QString const         modName { ResolveModuleDisplayName( mod, m, settings.codePage ) };
            auto const            recs    { mod.GetRecords( ) };

            if ( recs.empty( ) ) {
                emitDiag( DiagnosticSeverity::Warning, modIdx, RecordLocation { }, modName, QStringLiteral( "<empty>" ),
                    QStringLiteral( "MOD001" ), QStringLiteral( "Module contains no records" ) );
                continue;
            }

            // Total table sizes in module
            std::size_t totalNames { };
            std::size_t totalSegs  { };
            std::size_t totalGrps  { };
            std::size_t totalExts  { };

            for ( auto const& rec : recs ) {
                if ( auto const* l { rec->As<Omf::OmfLnamesRecord>( ) }; l ) {
                    totalNames += l->GetNames( ).size( );
                } else if ( rec->As<Omf::OmfSegdefRecord>( ) != nullptr ) {
                    ++totalSegs;
                } else if ( rec->As<Omf::OmfGrpdefRecord>( ) != nullptr ) {
                    ++totalGrps;
                } else if ( auto const* e { rec->As<Omf::OmfExtdefRecord>( ) }; e ) {
                    totalExts += e->GetSymbols( ).size( );
                } else if ( auto const* c { rec->As<Omf::OmfComdefRecord>( ) }; c ) {
                    totalExts += c->GetSymbols( ).size( );
                } else if ( auto const* ce { rec->As<Omf::OmfCextdefRecord>( ) }; ce ) {
                    totalExts += ce->GetExternals( ).size( );
                }
            }

            // Header / footer checks
            {
                Omf::RecordType const firstType { recs.front( )->GetRecordType( ) };
                if ( ( firstType != Omf::RecordType::Theadr ) && ( firstType != Omf::RecordType::Lheadr ) && ( firstType != Omf::RecordType::Rheadr ) ) {
                    RecordLocation const loc { docIndex, modIdx, 0, false, false };
                    emitDiag( DiagnosticSeverity::Warning, modIdx, loc, modName, MakeRecLabel( 0, firstType ),
                        QStringLiteral( "MOD001" ), QStringLiteral( "Module does not begin with THEADR, LHEADR, or RHEADR" ) );
                }
                Omf::RecordType const lastType { recs.back( )->GetRecordType( ) };
                if ( ( lastType != Omf::RecordType::Modend ) && ( lastType != Omf::RecordType::Modend32 ) ) {
                    int const            lastIdx { static_cast<int>( recs.size( ) - 1u ) };
                    RecordLocation const loc     { docIndex, modIdx, lastIdx, false, false };
                    emitDiag( DiagnosticSeverity::Warning, modIdx, loc, modName, MakeRecLabel( lastIdx, lastType ),
                        QStringLiteral( "MOD002" ), QStringLiteral( "Module does not end with MODEND / MODEND32" ) );
                }
            }

            // 15-bit OMF index table limit checks
            constexpr std::size_t kMaxOmfIndex { 32767u };
            if ( totalNames > kMaxOmfIndex ) {
                emitDiag( DiagnosticSeverity::Error, modIdx, RecordLocation { docIndex, modIdx, 0, false, false }, modName, QStringLiteral( "LNAMES" ),
                    QStringLiteral( "IDX005" ), QStringLiteral( "Logical name count (%1) exceeds 15-bit OMF limit (32767)" ).arg( totalNames ) );
            }
            if ( totalSegs > kMaxOmfIndex ) {
                emitDiag( DiagnosticSeverity::Error, modIdx, RecordLocation { docIndex, modIdx, 0, false, false }, modName, QStringLiteral( "SEGDEF" ),
                    QStringLiteral( "IDX005" ), QStringLiteral( "Segment count (%1) exceeds 15-bit OMF limit (32767)" ).arg( totalSegs ) );
            }
            if ( totalGrps > kMaxOmfIndex ) {
                emitDiag( DiagnosticSeverity::Error, modIdx, RecordLocation { docIndex, modIdx, 0, false, false }, modName, QStringLiteral( "GRPDEF" ),
                    QStringLiteral( "IDX005" ), QStringLiteral( "Group count (%1) exceeds 15-bit OMF limit (32767)" ).arg( totalGrps ) );
            }
            if ( totalExts > kMaxOmfIndex ) {
                emitDiag( DiagnosticSeverity::Error, modIdx, RecordLocation { docIndex, modIdx, 0, false, false }, modName, QStringLiteral( "EXTDEF" ),
                    QStringLiteral( "IDX005" ), QStringLiteral( "External count (%1) exceeds 15-bit OMF limit (32767)" ).arg( totalExts ) );
            }

            // Per-record running counts for forward-reference & index bounds checking
            std::size_t seenNames { };
            std::size_t seenSegs  { };
            std::size_t seenGrps  { };
            std::size_t seenExts  { };

            for ( std::size_t r { }, recLimit { recs.size( ) }; r < recLimit; ++r ) {
                Omf::OmfRecord const& rec      { *recs[r] };
                RecordLocation const  loc      { docIndex, modIdx, static_cast<int>( r ), false, false };
                QString const         recLabel { MakeRecLabel( static_cast<int>( r ), rec.GetRecordType( ) ) };

                checkChecksum( rec, modIdx, loc, modName, recLabel );

                auto checkName = [&]( Omf::NameIndex const idx, QString const& field ) {
                    if ( !idx.IsValid( ) ) {
                        return;
                    }
                    if ( idx.value > totalNames ) {
                        emitDiag( DiagnosticSeverity::Error, modIdx, loc, modName, recLabel, QStringLiteral( "IDX001" ),
                            QStringLiteral( "%1 references NameIndex #%2, but module only defines %3" )
                                .arg( field )
                                .arg( idx.value )
                                .arg( QCoreApplication::translate( "OmfExplorer", "%n logical name(s)", nullptr, static_cast<int>( totalNames ) ) ) );
                    } else if ( idx.value > seenNames ) {
                        emitDiag( DiagnosticSeverity::Warning, modIdx, loc, modName, recLabel, QStringLiteral( "ORD001" ),
                            QStringLiteral( "%1 forward-references NameIndex #%2 before its LNAMES record" ).arg( field ).arg( idx.value ) );
                    }
                };

                auto checkSeg = [&]( Omf::SegmentIndex const idx, QString const& field ) {
                    if ( !idx.IsValid( ) ) {
                        return;
                    }
                    if ( idx.value > totalSegs ) {
                        emitDiag( DiagnosticSeverity::Error, modIdx, loc, modName, recLabel, QStringLiteral( "IDX002" ),
                            QStringLiteral( "%1 references SegmentIndex #%2, but module only defines %3" )
                                .arg( field )
                                .arg( idx.value )
                                .arg( QCoreApplication::translate( "OmfExplorer", "%n segment(s)", nullptr, static_cast<int>( totalSegs ) ) ) );
                    } else if ( idx.value > seenSegs ) {
                        emitDiag( DiagnosticSeverity::Warning, modIdx, loc, modName, recLabel, QStringLiteral( "ORD001" ),
                            QStringLiteral( "%1 forward-references SegmentIndex #%2 before its SEGDEF record" ).arg( field ).arg( idx.value ) );
                    }
                };

                auto checkGrp = [&]( Omf::GroupIndex const idx, QString const& field ) {
                    if ( !idx.IsValid( ) ) {
                        return;
                    }
                    if ( idx.value > totalGrps ) {
                        emitDiag( DiagnosticSeverity::Error, modIdx, loc, modName, recLabel, QStringLiteral( "IDX003" ),
                            QStringLiteral( "%1 references GroupIndex #%2, but module only defines %3" )
                                .arg( field )
                                .arg( idx.value )
                                .arg( QCoreApplication::translate( "OmfExplorer", "%n group(s)", nullptr, static_cast<int>( totalGrps ) ) ) );
                    } else if ( idx.value > seenGrps ) {
                        emitDiag( DiagnosticSeverity::Warning, modIdx, loc, modName, recLabel, QStringLiteral( "ORD001" ),
                            QStringLiteral( "%1 forward-references GroupIndex #%2 before its GRPDEF record" ).arg( field ).arg( idx.value ) );
                    }
                };

                auto checkExt = [&]( Omf::ExternalIndex const idx, QString const& field ) {
                    if ( !idx.IsValid( ) ) {
                        return;
                    }
                    if ( idx.value > totalExts ) {
                        emitDiag( DiagnosticSeverity::Error, modIdx, loc, modName, recLabel, QStringLiteral( "IDX004" ),
                            QStringLiteral( "%1 references ExternalIndex #%2, but module only defines %3" )
                                .arg( field )
                                .arg( idx.value )
                                .arg( QCoreApplication::translate( "OmfExplorer", "%n external(s)", nullptr, static_cast<int>( totalExts ) ) ) );
                    } else if ( idx.value > seenExts ) {
                        emitDiag( DiagnosticSeverity::Warning, modIdx, loc, modName, recLabel, QStringLiteral( "ORD001" ),
                            QStringLiteral( "%1 forward-references ExternalIndex #%2 before its EXTDEF/COMDEF/CEXTDEF" ).arg( field ).arg( idx.value ) );
                    }
                };

                auto checkFixupSpec = [&]( Omf::FixupTargetSpec const& spec, QString const& prefix ) {
                    if ( !spec.frameUsesThread && spec.frameDatum.has_value( ) ) {
                        if ( spec.frameMethodOrThread == 0u ) {
                            checkSeg( Omf::SegmentIndex { *spec.frameDatum }, prefix + QStringLiteral( " Frame" ) );
                        } else if ( spec.frameMethodOrThread == 1u ) {
                            checkGrp( Omf::GroupIndex { *spec.frameDatum }, prefix + QStringLiteral( " Frame" ) );
                        } else if ( spec.frameMethodOrThread == 2u ) {
                            checkExt( Omf::ExternalIndex { *spec.frameDatum }, prefix + QStringLiteral( " Frame" ) );
                        }
                    }
                    if ( !spec.targetUsesThread && spec.targetDatum.has_value( ) ) {
                        std::uint8_t const bm { static_cast<std::uint8_t>( spec.targetMethodOrThread & 0x03u ) };
                        if ( bm == 0u ) {
                            checkSeg( Omf::SegmentIndex { *spec.targetDatum }, prefix + QStringLiteral( " Target" ) );
                        } else if ( bm == 1u ) {
                            checkGrp( Omf::GroupIndex { *spec.targetDatum }, prefix + QStringLiteral( " Target" ) );
                        } else if ( bm == 2u ) {
                            checkExt( Omf::ExternalIndex { *spec.targetDatum }, prefix + QStringLiteral( " Target" ) );
                        }
                    }
                };

                if ( auto const* lnames { rec.As<Omf::OmfLnamesRecord>( ) }; lnames ) {
                    seenNames += lnames->GetNames( ).size( );
                } else if ( auto const* seg { rec.As<Omf::OmfSegdefRecord>( ) }; seg ) {
                    checkName( seg->GetSegmentNameIndex( ), QStringLiteral( "SegmentName" ) );
                    checkName( seg->GetClassNameIndex( ),   QStringLiteral( "ClassName"   ) );
                    checkName( seg->GetOverlayNameIndex( ), QStringLiteral( "OverlayName" ) );
                    ++seenSegs;
                } else if ( auto const* grp { rec.As<Omf::OmfGrpdefRecord>( ) }; grp ) {
                    checkName( grp->GetGroupNameIndex( ), QStringLiteral( "GroupName" ) );
                    for ( auto const& comp : grp->GetComponents( ) ) {
                        if ( comp.descriptor == 0xFFu ) {
                            checkSeg( comp.segmentIndex, QStringLiteral( "Component" ) );
                        }
                    }
                    ++seenGrps;
                } else if ( auto const* ext { rec.As<Omf::OmfExtdefRecord>( ) }; ext ) {
                    seenExts += ext->GetSymbols( ).size( );
                } else if ( auto const* comdef { rec.As<Omf::OmfComdefRecord>( ) }; comdef ) {
                    seenExts += comdef->GetSymbols( ).size( );
                } else if ( auto const* cext { rec.As<Omf::OmfCextdefRecord>( ) }; cext ) {
                    for ( auto const& e : cext->GetExternals( ) ) {
                        checkName( e.logicalNameIndex, QStringLiteral( "CEXTDEF Name" ) );
                    }
                    seenExts += cext->GetExternals( ).size( );
                } else if ( auto const* pub { rec.As<Omf::OmfPubdefRecord>( ) }; pub ) {
                    checkGrp( pub->GetBaseGroup( ),   QStringLiteral( "BaseGroup"   ) );
                    checkSeg( pub->GetBaseSegment( ), QStringLiteral( "BaseSegment" ) );
                } else if ( auto const* locsym { rec.As<Omf::OmfLocsymRecord>( ) }; locsym ) {
                    checkGrp( locsym->GetBaseGroup( ),   QStringLiteral( "BaseGroup"   ) );
                    checkSeg( locsym->GetBaseSegment( ), QStringLiteral( "BaseSegment" ) );
                } else if ( auto const* linnum { rec.As<Omf::OmfLinnumRecord>( ) }; linnum ) {
                    checkGrp( linnum->GetBaseGroup( ),   QStringLiteral( "BaseGroup"   ) );
                    checkSeg( linnum->GetBaseSegment( ), QStringLiteral( "BaseSegment" ) );
                } else if ( auto const* linsym { rec.As<Omf::OmfLinsymRecord>( ) }; linsym ) {
                    checkName( linsym->GetSymbolNameIndex( ), QStringLiteral( "SymbolName" ) );
                } else if ( auto const* led { rec.As<Omf::OmfLedataRecord>( ) }; led ) {
                    checkSeg( led->GetSegmentIndex( ), QStringLiteral( "Segment" ) );
                } else if ( auto const* lid { rec.As<Omf::OmfLidataRecord>( ) }; lid ) {
                    checkSeg( lid->GetSegmentIndex( ), QStringLiteral( "Segment" ) );
                } else if ( auto const* cd { rec.As<Omf::OmfComdatRecord>( ) }; cd ) {
                    checkName( cd->GetPublicNameIndex( ),  QStringLiteral( "PublicName"  ) );
                    checkGrp( cd->GetPublicBaseGroup( ),   QStringLiteral( "BaseGroup"   ) );
                    checkSeg( cd->GetPublicBaseSegment( ), QStringLiteral( "BaseSegment" ) );
                } else if ( auto const* bp { rec.As<Omf::OmfBakpatRecord>( ) }; bp ) {
                    checkSeg( bp->GetSegmentIndex( ), QStringLiteral( "Segment" ) );
                } else if ( auto const* nbp { rec.As<Omf::OmfNbkpatRecord>( ) }; nbp ) {
                    checkName( nbp->GetPublicNameIndex( ), QStringLiteral( "PublicName" ) );
                } else if ( auto const* blk { rec.As<Omf::OmfBlkdefRecord>( ) }; blk ) {
                    checkGrp( blk->GetBaseGroup( ),   QStringLiteral( "BaseGroup"   ) );
                    checkSeg( blk->GetBaseSegment( ), QStringLiteral( "BaseSegment" ) );
                } else if ( auto const* modend { rec.As<Omf::OmfModendRecord>( ) }; modend ) {
                    if ( modend->IsStartRelocatable( ) ) {
                        checkFixupSpec( std::get<Omf::FixupTargetSpec>( modend->GetStartAddress( ) ), QStringLiteral( "StartAddress" ) );
                    }
                } else if ( auto const* fixupp { rec.As<Omf::OmfFixuppRecord>( ) }; fixupp ) {
                    // Check if FIXUPP contains any FixupSubrecord (threads alone are legal anywhere in a module)
                    bool hasFixupSub { false };
                    for ( std::size_t s { }, subLimit { fixupp->GetSubrecords( ).size( ) }; s < subLimit; ++s ) {
                        auto const& sub { fixupp->GetSubrecords( )[s] };
                        if ( std::holds_alternative<Omf::OmfFixuppRecord::ThreadSubrecord>( sub ) ) {
                            auto const& ts { std::get<Omf::OmfFixuppRecord::ThreadSubrecord>( sub ) };
                            QString const pfx { QStringLiteral( "Thread[%1]" ).arg( s ) };
                            if ( ts.isFrameThread ) {
                                if ( ts.method == 0u ) { checkSeg( Omf::SegmentIndex { ts.index }, pfx ); }
                                else if ( ts.method == 1u ) { checkGrp( Omf::GroupIndex { ts.index }, pfx ); }
                                else if ( ts.method == 2u ) { checkExt( Omf::ExternalIndex { ts.index }, pfx ); }
                            } else {
                                std::uint8_t const bm { static_cast<std::uint8_t>( ts.method & 0x03u ) };
                                if ( bm == 0u ) { checkSeg( Omf::SegmentIndex { ts.index }, pfx ); }
                                else if ( bm == 1u ) { checkGrp( Omf::GroupIndex { ts.index }, pfx ); }
                                else if ( bm == 2u ) { checkExt( Omf::ExternalIndex { ts.index }, pfx ); }
                            }
                        } else {
                            hasFixupSub = true;
                            auto const& fs { std::get<Omf::OmfFixuppRecord::FixupSubrecord>( sub ) };
                            checkFixupSpec( fs.target, QStringLiteral( "Fixup[%1]" ).arg( s ) );
                        }
                    }

                    if ( hasFixupSub ) {
                        if ( ( r == 0u ) || !IsDataRecordForFixupp( recs[r - 1u]->GetRecordType( ) ) ) {
                            emitDiag( DiagnosticSeverity::Error, modIdx, loc, modName, recLabel, QStringLiteral( "FIX001" ),
                                QStringLiteral( "Orphaned FIXUPP record: relocation fixups must immediately follow LEDATA, LIDATA, COMDAT, REDATA, or RIDATA" ) );
                        }
                    }
                }
            }
        }

        auto const trailing { file.GetTrailingRecords( ) };
        for ( std::size_t i { }, limit { trailing.size( ) }; i < limit; ++i ) {
            RecordLocation const loc { docIndex, -1, static_cast<int>( i ), false, true };
            checkChecksum( *trailing[i], -1, loc, QStringLiteral( "<Library>" ), MakeRecLabel( static_cast<int>( i ), trailing[i]->GetRecordType( ) ) );
        }

        return out;
    }

    std::vector<DiagnosticItem> IntegrityValidator::ValidateWorkspace( OmfWorkspace const& workspace ) {
        std::vector<DiagnosticItem> all;
        int const docCount { workspace.GetDocumentCount( ) };
        for ( int d { }; d < docCount; ++d ) {
            if ( auto const* doc { workspace.GetDocument( d ) }; doc != nullptr ) {
                auto items { ValidateDocument( *doc, d, workspace.GetDisplaySettings( ) ) };
                all.insert( all.end( ), std::make_move_iterator( items.begin( ) ), std::make_move_iterator( items.end( ) ) );
            }
        }
        return all;
    }

    //=========================================================================
    // DiagnosticsModel
    //=========================================================================

    DiagnosticsModel::DiagnosticsModel( QObject* const parent ):
        QAbstractTableModel { parent }
    {
        /*empty*/
    }

    void DiagnosticsModel::SetDiagnostics( std::vector<DiagnosticItem> items ) {
        beginResetModel( );
        _items        = std::move( items );
        _errorCount   = 0;
        _warningCount = 0;
        for ( auto const& item : _items ) {
            if ( item.severity == DiagnosticSeverity::Error ) {
                ++_errorCount;
            } else if ( item.severity == DiagnosticSeverity::Warning ) {
                ++_warningCount;
            }
        }
        endResetModel( );
    }

    DiagnosticItem const* DiagnosticsModel::GetItem( int const row ) const noexcept {
        if ( ( row < 0 ) || ( static_cast<std::size_t>( row ) >= _items.size( ) ) ) {
            return nullptr;
        }
        return &_items[static_cast<std::size_t>( row )];
    }

    int DiagnosticsModel::rowCount( QModelIndex const& parent ) const {
        return parent.isValid( ) ? 0 : static_cast<int>( _items.size( ) );
    }

    int DiagnosticsModel::columnCount( QModelIndex const& /*parent*/ ) const {
        return ColCount;
    }

    QVariant DiagnosticsModel::data( QModelIndex const& idx, int const role ) const {
        if ( !idx.isValid( ) ) {
            return QVariant( );
        }
        DiagnosticItem const* const item { GetItem( idx.row( ) ) };
        if ( item == nullptr ) {
            return QVariant( );
        }

        if ( role == Qt::DisplayRole ) {
            switch ( idx.column( ) ) {
                case ColSeverity:
                    switch ( item->severity ) {
                        case DiagnosticSeverity::Error:   return QStringLiteral( "Error"   );
                        case DiagnosticSeverity::Warning: return QStringLiteral( "Warning" );
                        case DiagnosticSeverity::Info:    return QStringLiteral( "Info"    );
                    }
                    return QStringLiteral( "Info" );
                case ColCode:    return item->code;
                case ColFile:    return item->fileName;
                case ColModule:  return item->moduleName;
                case ColRecord:  return item->recordLabel;
                case ColMessage: return item->message;
                default:         return QVariant( );
            }
        }

        if ( role == Qt::ToolTipRole ) {
            return item->message;
        }

        return QVariant( );
    }

    QVariant DiagnosticsModel::headerData( int const section, Qt::Orientation const orientation, int const role ) const {
        if ( ( orientation != Qt::Horizontal ) || ( role != Qt::DisplayRole ) ) {
            return QVariant( );
        }
        switch ( section ) {
            case ColSeverity: return QStringLiteral( "Severity" );
            case ColCode:     return QStringLiteral( "Code"     );
            case ColFile:     return QStringLiteral( "File"     );
            case ColModule:   return QStringLiteral( "Module"   );
            case ColRecord:   return QStringLiteral( "Record"   );
            case ColMessage:  return QStringLiteral( "Message"  );
            default:          return QVariant( );
        }
    }

} // namespace OmfExplorer

