#include "core/WorkspaceSymbolIndex.h"

#include <cstddef>
#include <cstdint>

#include <algorithm>
#include <array>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>

namespace OmfExplorer {

    namespace {

        struct ExternalDecl {
            std::string    rawName;
            RecordLocation declLocation;
            bool           isLocal { false };
        };

        struct ThreadState {
            std::array<std::optional<std::uint16_t>, 4> frameExt;
            std::array<std::optional<std::uint16_t>, 4> targetExt;
        };

        void CollectExternalRefsFromFixupTarget(
            Omf::FixupTargetSpec const& spec,
            ThreadState const&          threads,
            std::vector<std::uint16_t>& outExtIndices
        ) {
            if ( spec.frameUsesThread ) {
                std::uint8_t const t { static_cast<std::uint8_t>( spec.frameMethodOrThread & 0x03u ) };
                if ( threads.frameExt[t].has_value( ) ) {
                    outExtIndices.push_back( *threads.frameExt[t] );
                }
            } else if ( ( spec.frameMethodOrThread == static_cast<std::uint8_t>( Omf::FrameMethod::ExternalIndex ) ) &&
                        spec.frameDatum.has_value( ) && ( *spec.frameDatum != 0u ) )
            {
                outExtIndices.push_back( *spec.frameDatum );
            }

            if ( spec.targetUsesThread ) {
                std::uint8_t const t { static_cast<std::uint8_t>( spec.targetMethodOrThread & 0x03u ) };
                if ( threads.targetExt[t].has_value( ) ) {
                    outExtIndices.push_back( *threads.targetExt[t] );
                }
            } else {
                std::uint8_t const baseMethod { static_cast<std::uint8_t>( spec.targetMethodOrThread & 0x03u ) };
                if ( ( baseMethod == 2u ) && spec.targetDatum.has_value( ) && ( *spec.targetDatum != 0u ) ) {
                    outExtIndices.push_back( *spec.targetDatum );
                }
            }
        }

        QString JoinUniqueModules( std::vector<SymbolOccurrence> const& occs ) {
            QStringList unique;
            std::set<QString> seen;
            for ( auto const& occ : occs ) {
                if ( seen.insert( occ.moduleDisplayName ).second ) {
                    unique.append( occ.moduleDisplayName );
                }
            }
            return unique.join( QStringLiteral( ", " ) );
        }

        QString JoinUniqueKinds( std::vector<SymbolOccurrence> const& occs ) {
            QStringList unique;
            std::set<QString> seen;
            for ( auto const& occ : occs ) {
                if ( seen.insert( occ.kindLabel ).second ) {
                    unique.append( occ.kindLabel );
                }
            }
            return unique.join( QStringLiteral( ", " ) );
        }

        QString JoinUniqueSegments( std::vector<SymbolOccurrence> const& occs ) {
            QStringList unique;
            std::set<QString> seen;
            for ( auto const& occ : occs ) {
                if ( !occ.segmentLabel.isEmpty( ) && seen.insert( occ.segmentLabel ).second ) {
                    unique.append( occ.segmentLabel );
                }
            }
            return unique.join( QStringLiteral( ", " ) );
        }

        QString ResolveBaseSegmentLabel(
            OmfDocument const&                 doc,
            int const                          moduleIndex,
            Omf::SegmentIndex const            segIdx,
            std::optional<std::uint16_t> const baseFrame,
            Omf::CodePage const                codePage
        ) {
            if ( segIdx.IsValid( ) ) {
                if ( auto const segName { doc.ResolveSegmentName( moduleIndex, segIdx ) }; segName.has_value( ) && !segName->empty( ) ) {
                    return DecodeToQString( *segName, codePage );
                }
                return QStringLiteral( "SEG#%1" ).arg( segIdx.value );
            }
            if ( baseFrame.has_value( ) ) {
                return QStringLiteral( "ABS (%1)" ).arg( FormatHex16( *baseFrame ) );
            }
            return QStringLiteral( "ABS" );
        }

        QString ResolveComdefSegmentLabel(
            OmfDocument const&  doc,
            int const           moduleIndex,
            std::uint8_t const  dataSegmentType,
            Omf::CodePage const codePage
        ) {
            if ( dataSegmentType == static_cast<std::uint8_t>( Omf::OmfComdefRecord::DataSegmentType::FarComm ) ) {
                return QStringLiteral( "FAR" );
            }
            if ( dataSegmentType == static_cast<std::uint8_t>( Omf::OmfComdefRecord::DataSegmentType::NearComm ) ) {
                return QStringLiteral( "NEAR" );
            }
            if ( ( dataSegmentType >= 0x01u ) && ( dataSegmentType <= 0x5Fu ) ) {
                return ResolveBaseSegmentLabel( doc, moduleIndex, Omf::SegmentIndex { dataSegmentType }, std::nullopt, codePage );
            }
            return FormatHex8( dataSegmentType );
        }

        QString ResolveComdatSegmentLabel(
            OmfDocument const&         doc,
            int const                  moduleIndex,
            Omf::OmfComdatRecord const& comdat,
            Omf::CodePage const        codePage
        ) {
            switch ( comdat.GetAllocationType( ) ) {
                case Omf::OmfComdatRecord::AllocationType::Explicit:
                    return ResolveBaseSegmentLabel( doc, moduleIndex, comdat.GetPublicBaseSegment( ), comdat.GetPublicBaseFrame( ), codePage );
                case Omf::OmfComdatRecord::AllocationType::FarCode:
                    return QStringLiteral( "FAR_CODE" );
                case Omf::OmfComdatRecord::AllocationType::FarData:
                    return QStringLiteral( "FAR_DATA" );
                case Omf::OmfComdatRecord::AllocationType::Code32:
                    return QStringLiteral( "CODE32" );
                case Omf::OmfComdatRecord::AllocationType::Data32:
                    return QStringLiteral( "DATA32" );
            }
            return { };
        }

    } // anonymous namespace

    void WorkspaceSymbolIndex::Rebuild( OmfWorkspace const& workspace, SymbolIndexOptions const& options ) {
        _defined.clear( );
        _unresolved.clear( );

        DisplaySettings const&                 settings { workspace.GetDisplaySettings( ) };
        std::map<std::string, SymbolCatalogEntry> table;

        auto ensureEntry = [&]( std::string const& rawName ) -> SymbolCatalogEntry& {
            auto [it, inserted] { table.try_emplace( rawName ) };
            if ( inserted ) {
                it->second.rawName     = rawName;
                it->second.displayName = FormatSymbolForDisplay( rawName, settings );
            }
            return it->second;
        };

        int const docCount { workspace.GetDocumentCount( ) };
        for ( int d { }; d < docCount; ++d ) {
            OmfDocument const* const doc { workspace.GetDocument( d ) };
            if ( doc == nullptr ) {
                continue;
            }
            QString const docPrefix { ( docCount > 1 ) ? ( doc->GetDisplayName( ) + QStringLiteral( ":" ) ) : QString { } };

            auto const& modules { doc->GetFile( ).GetModules( ) };
            for ( std::size_t m { }, modLimit { modules.size( ) }; m < modLimit; ++m ) {
                Omf::OmfModule const& module  { modules[m] };
                QString const         modName { docPrefix + ResolveModuleDisplayName( module, m, settings.codePage ) };

                // 1-based external index table for this module (EXTDEF, LEXTDEF, COMDEF, LCOMDEF, CEXTDEF)
                std::vector<ExternalDecl>         externals;
                std::set<std::string>             definedInThisModule;
                std::set<std::string>             referencedInThisModule;
                std::map<std::string, RecordLocation> firstRefLocInModule;
                ThreadState                       threads;

                auto recordRef = [&]( std::string const& rawName, RecordLocation const& loc, bool const isLocal ) {
                    if ( rawName.empty( ) || ( options.excludeLocals && isLocal ) ) {
                        return;
                    }
                    referencedInThisModule.insert( rawName );
                    firstRefLocInModule.try_emplace( rawName, loc );
                };

                auto const recs { module.GetRecords( ) };
                for ( std::size_t r { }, recLimit { recs.size( ) }; r < recLimit; ++r ) {
                    Omf::OmfRecord const& rec { *recs[r] };
                    RecordLocation const  loc { d, static_cast<int>( m ), static_cast<int>( r ), false, false };

                    if ( auto const* pub { rec.As<Omf::OmfPubdefRecord>( ) }; pub ) {
                        bool const isLocal { pub->IsLocal( ) };
                        if ( !options.excludeLocals || !isLocal ) {
                            QString const kind { isLocal ? QStringLiteral( "LPUBDEF" ) : QStringLiteral( "PUBDEF" ) };
                            QString const seg  { ResolveBaseSegmentLabel( *doc, static_cast<int>( m ), pub->GetBaseSegment( ), pub->GetBaseFrame( ), settings.codePage ) };
                            for ( auto const& sym : pub->GetSymbols( ) ) {
                                if ( !sym.name.empty( ) ) {
                                    definedInThisModule.insert( sym.name );
                                    auto& entry { ensureEntry( sym.name ) };
                                    entry.isDefined = true;
                                    entry.definitions.push_back( SymbolOccurrence { modName, kind, seg, loc, isLocal } );
                                }
                            }
                        }
                    } else if ( auto const* comdef { rec.As<Omf::OmfComdefRecord>( ) }; comdef ) {
                        bool const isLocal { comdef->IsLocal( ) };
                        QString const kind { isLocal ? QStringLiteral( "LCOMDEF" ) : QStringLiteral( "COMDEF" ) };
                        for ( auto const& sym : comdef->GetSymbols( ) ) {
                            externals.push_back( ExternalDecl { sym.name, loc, isLocal } );
                            if ( !sym.name.empty( ) && ( !options.excludeLocals || !isLocal ) ) {
                                QString const seg { ResolveComdefSegmentLabel( *doc, static_cast<int>( m ), sym.dataSegmentType, settings.codePage ) };
                                definedInThisModule.insert( sym.name );
                                auto& entry { ensureEntry( sym.name ) };
                                entry.isDefined = true;
                                entry.definitions.push_back( SymbolOccurrence { modName, kind, seg, loc, isLocal } );
                            }
                        }
                    } else if ( auto const* comdat { rec.As<Omf::OmfComdatRecord>( ) }; comdat ) {
                        bool const isLocal { comdat->IsLocalSymbol( ) };
                        if ( !comdat->IsContinuation( ) && ( !options.excludeLocals || !isLocal ) ) {
                            if ( auto const resolved { module.ResolveName( comdat->GetPublicNameIndex( ) ) }; resolved.has_value( ) && !resolved->empty( ) ) {
                                std::string const name { *resolved };
                                QString const     seg  { ResolveComdatSegmentLabel( *doc, static_cast<int>( m ), *comdat, settings.codePage ) };
                                definedInThisModule.insert( name );
                                auto& entry { ensureEntry( name ) };
                                entry.isDefined = true;
                                entry.definitions.push_back(
                                    SymbolOccurrence { modName, isLocal ? QStringLiteral( "L-COMDAT" ) : QStringLiteral( "COMDAT" ), seg, loc, isLocal }
                                );
                            }
                        }
                    } else if ( auto const* alias { rec.As<Omf::OmfAliasRecord>( ) }; alias ) {
                        for ( auto const& ae : alias->GetAliases( ) ) {
                            if ( !ae.aliasName.empty( ) ) {
                                definedInThisModule.insert( ae.aliasName );
                                auto& entry { ensureEntry( ae.aliasName ) };
                                entry.isDefined = true;
                                entry.definitions.push_back( SymbolOccurrence { modName, QStringLiteral( "ALIAS" ), { }, loc, false } );
                            }
                            if ( !ae.substituteName.empty( ) ) {
                                recordRef( ae.substituteName, loc, false );
                            }
                        }
                    } else if ( auto const* ext { rec.As<Omf::OmfExtdefRecord>( ) }; ext ) {
                        bool const isLocal { ext->IsLocal( ) };
                        for ( auto const& sym : ext->GetSymbols( ) ) {
                            externals.push_back( ExternalDecl { sym.name, loc, isLocal } );
                            if ( options.showUnreferencedExterns ) {
                                recordRef( sym.name, loc, isLocal );
                            }
                        }
                    } else if ( auto const* cext { rec.As<Omf::OmfCextdefRecord>( ) }; cext ) {
                        for ( auto const& sym : cext->GetExternals( ) ) {
                            std::string name;
                            if ( auto const resolved { module.ResolveName( sym.logicalNameIndex ) }; resolved.has_value( ) ) {
                                name = std::string { *resolved };
                            }
                            externals.push_back( ExternalDecl { name, loc, false } );
                            if ( options.showUnreferencedExterns ) {
                                recordRef( name, loc, false );
                            }
                        }
                    } else if ( auto const* fixupp { rec.As<Omf::OmfFixuppRecord>( ) }; fixupp ) {
                        std::vector<std::uint16_t> usedExtIndices;
                        for ( auto const& sub : fixupp->GetSubrecords( ) ) {
                            if ( std::holds_alternative<Omf::OmfFixuppRecord::ThreadSubrecord>( sub ) ) {
                                auto const& ts { std::get<Omf::OmfFixuppRecord::ThreadSubrecord>( sub ) };
                                std::uint8_t const tid { static_cast<std::uint8_t>( ts.threadNumber & 0x03u ) };
                                if ( ts.isFrameThread ) {
                                    if ( ( ts.method == static_cast<std::uint8_t>( Omf::FrameMethod::ExternalIndex ) ) && ( ts.index != 0u ) ) {
                                        threads.frameExt[tid] = ts.index;
                                    } else {
                                        threads.frameExt[tid].reset( );
                                    }
                                } else {
                                    if ( ( ( ts.method & 0x03u ) == 2u ) && ( ts.index != 0u ) ) {
                                        threads.targetExt[tid] = ts.index;
                                    } else {
                                        threads.targetExt[tid].reset( );
                                    }
                                }
                            } else {
                                auto const& fs { std::get<Omf::OmfFixuppRecord::FixupSubrecord>( sub ) };
                                CollectExternalRefsFromFixupTarget( fs.target, threads, usedExtIndices );
                            }
                        }
                        for ( std::uint16_t const extIdx : usedExtIndices ) {
                            if ( ( extIdx >= 1u ) && ( extIdx <= externals.size( ) ) ) {
                                auto const& decl { externals[extIdx - 1u] };
                                recordRef( decl.rawName, loc, decl.isLocal );
                            }
                        }
                    } else if ( auto const* modend { rec.As<Omf::OmfModendRecord>( ) }; modend && modend->IsStartRelocatable( ) ) {
                        std::vector<std::uint16_t> usedExtIndices;
                        CollectExternalRefsFromFixupTarget( std::get<Omf::FixupTargetSpec>( modend->GetStartAddress( ) ), threads, usedExtIndices );
                        for ( std::uint16_t const extIdx : usedExtIndices ) {
                            if ( ( extIdx >= 1u ) && ( extIdx <= externals.size( ) ) ) {
                                auto const& decl { externals[extIdx - 1u] };
                                recordRef( decl.rawName, loc, decl.isLocal );
                            }
                        }
                    }
                }

                // Add module references, filtering out self-references where this module defines the symbol
                for ( std::string const& symName : referencedInThisModule ) {
                    if ( definedInThisModule.contains( symName ) ) {
                        continue;
                    }
                    auto& entry { ensureEntry( symName ) };
                    entry.references.push_back(
                        SymbolOccurrence { modName, QStringLiteral( "REF" ), { }, firstRefLocInModule[symName], false }
                    );
                }
            }
        }

        for ( auto& [name, entry] : table ) {
            if ( entry.isDefined ) {
                _defined.push_back( std::move( entry ) );
            } else if ( !entry.references.empty( ) ) {
                _unresolved.push_back( std::move( entry ) );
            }
        }

        auto sortByDisplay = []( SymbolCatalogEntry const& a, SymbolCatalogEntry const& b ) {
            return QString::compare( a.displayName, b.displayName, Qt::CaseInsensitive ) < 0;
        };
        std::ranges::sort( _defined,    sortByDisplay );
        std::ranges::sort( _unresolved, sortByDisplay );
    }

    //=========================================================================
    // SymbolCatalogModel
    //=========================================================================

    SymbolCatalogModel::SymbolCatalogModel( Mode const mode, QObject* const parent ):
        QAbstractTableModel { parent },
        _mode               { mode   }
    {
        /*empty*/
    }

    void SymbolCatalogModel::SetEntries( std::vector<SymbolCatalogEntry> entries ) {
        beginResetModel( );
        _entries = std::move( entries );
        endResetModel( );
    }

    SymbolCatalogEntry const* SymbolCatalogModel::GetEntry( int const row ) const noexcept {
        if ( ( row < 0 ) || ( static_cast<std::size_t>( row ) >= _entries.size( ) ) ) {
            return nullptr;
        }
        return &_entries[static_cast<std::size_t>( row )];
    }

    int SymbolCatalogModel::rowCount( QModelIndex const& parent ) const {
        return parent.isValid( ) ? 0 : static_cast<int>( _entries.size( ) );
    }

    int SymbolCatalogModel::columnCount( QModelIndex const& /*parent*/ ) const {
        return ( _mode == Mode::Defined ) ? ColCount : 3;
    }

    QVariant SymbolCatalogModel::data( QModelIndex const& idx, int const role ) const {
        if ( !idx.isValid( ) ) {
            return QVariant( );
        }
        SymbolCatalogEntry const* const entry { GetEntry( idx.row( ) ) };
        if ( entry == nullptr ) {
            return QVariant( );
        }

        if ( role == Qt::DisplayRole ) {
            if ( _mode == Mode::Defined ) {
                switch ( idx.column( ) ) {
                    case ColSymbol:       return entry->displayName;
                    case ColKind:         return JoinUniqueKinds( entry->definitions );
                    case ColSegment:      return JoinUniqueSegments( entry->definitions );
                    case ColDefinedIn:    return JoinUniqueModules( entry->definitions );
                    case ColReferencedBy: return JoinUniqueModules( entry->references );
                    case ColRefCount:     return static_cast<int>( entry->references.size( ) );
                    default:              return QVariant( );
                }
            }
            switch ( idx.column( ) ) {
                case 0:  return entry->displayName;
                case 1:  return JoinUniqueModules( entry->references );
                case 2:  return static_cast<int>( entry->references.size( ) );
                default: return QVariant( );
            }
        }

        if ( role == Qt::ToolTipRole ) {
            QString const raw { QString::fromLatin1( entry->rawName.data( ), static_cast<qsizetype>( entry->rawName.size( ) ) ) };
            return ( raw != entry->displayName )
                ? QStringLiteral( "%1\nRaw: %2" ).arg( entry->displayName, raw )
                : entry->displayName;
        }

        return QVariant( );
    }

    QVariant SymbolCatalogModel::headerData( int const section, Qt::Orientation const orientation, int const role ) const {
        if ( ( orientation != Qt::Horizontal ) || ( role != Qt::DisplayRole ) ) {
            return QVariant( );
        }
        if ( _mode == Mode::Defined ) {
            switch ( section ) {
                case ColSymbol:       return QStringLiteral( "Symbol"        );
                case ColKind:         return QStringLiteral( "Kind"          );
                case ColSegment:      return QStringLiteral( "Segment"       );
                case ColDefinedIn:    return QStringLiteral( "Defined In"    );
                case ColReferencedBy: return QStringLiteral( "Referenced By" );
                case ColRefCount:     return QStringLiteral( "Refs"          );
                default:              return QVariant( );
            }
        }
        switch ( section ) {
            case 0:  return QStringLiteral( "Unresolved External" );
            case 1:  return QStringLiteral( "Referenced By"       );
            case 2:  return QStringLiteral( "Refs"                );
            default: return QVariant( );
        }
    }

} // namespace OmfExplorer
