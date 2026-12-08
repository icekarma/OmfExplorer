#include "core/SymbolRenamer.h"

#include "core/UndoCommands.h"

#include <omf/OmfCodePage.h>

#include <cstddef>
#include <cstdint>

#include <algorithm>
#include <map>
#include <set>
#include <unordered_map>
#include <utility>

namespace OmfExplorer {

    namespace {

        constexpr char ToLowerAscii( char const ch ) noexcept {
            return ( ( ch >= 'A' ) && ( ch <= 'Z' ) )
                ? static_cast<char>( ch + ( 'a' - 'A' ) )
                : ch;
        }

        bool MatchesSymbol( std::string_view const candidate, std::string_view const target, bool const caseInsensitive ) noexcept {
            if ( candidate.size( ) != target.size( ) ) {
                return false;
            }
            if ( !caseInsensitive ) {
                return candidate == target;
            }
            for ( std::size_t i { }, limit { candidate.size( ) }; i < limit; ++i ) {
                if ( ToLowerAscii( candidate[i] ) != ToLowerAscii( target[i] ) ) {
                    return false;
                }
            }
            return true;
        }

        QString MakeRecordLabel( int const recIdx, Omf::RecordType const type ) {
            std::string_view const sv { GetRecordTypeName( type ) };
            return QStringLiteral( "[%1] %2" )
                .arg( recIdx )
                .arg( QString::fromLatin1( sv.data( ), static_cast<qsizetype>( sv.size( ) ) ) );
        }

        // Collects 1-based NameIndex values referenced as symbol names by COMDAT, CEXTDEF, LINSYM, or NBKPAT.
        std::unordered_map<std::uint16_t, QStringList> CollectSymbolLnameRefs( Omf::OmfModule const& module ) {
            std::unordered_map<std::uint16_t, QStringList> refs;
            auto addRef = [&]( Omf::NameIndex const idx, QString const& tag ) {
                if ( !idx.IsValid( ) ) {
                    return;
                }
                auto& list { refs[idx.value] };
                if ( !list.contains( tag ) ) {
                    list.append( tag );
                }
            };

            for ( auto const& recPtr : module.GetRecords( ) ) {
                Omf::OmfRecord const& rec { *recPtr };
                if ( auto const* cd { rec.As<Omf::OmfComdatRecord>( ) }; cd ) {
                    addRef( cd->GetPublicNameIndex( ), QStringLiteral( "COMDAT" ) );
                } else if ( auto const* cext { rec.As<Omf::OmfCextdefRecord>( ) }; cext ) {
                    for ( auto const& e : cext->GetExternals( ) ) {
                        addRef( e.logicalNameIndex, QStringLiteral( "CEXTDEF" ) );
                    }
                } else if ( auto const* linsym { rec.As<Omf::OmfLinsymRecord>( ) }; linsym ) {
                    addRef( linsym->GetSymbolNameIndex( ), QStringLiteral( "LINSYM" ) );
                } else if ( auto const* nbp { rec.As<Omf::OmfNbkpatRecord>( ) }; nbp ) {
                    addRef( nbp->GetPublicNameIndex( ), QStringLiteral( "NBKPAT" ) );
                }
            }
            return refs;
        }

        std::vector<int> TargetDocumentsForScope(
            OmfWorkspace const& workspace,
            RenameScope const   scope,
            int const           activeDocIndex
        ) {
            std::vector<int> docs;
            int const        count { workspace.GetDocumentCount( ) };
            if ( scope == RenameScope::AllOpenFiles ) {
                docs.reserve( static_cast<std::size_t>( count ) );
                for ( int d { }; d < count; ++d ) {
                    docs.push_back( d );
                }
            } else if ( ( activeDocIndex >= 0 ) && ( activeDocIndex < count ) ) {
                docs.push_back( activeDocIndex );
            }
            return docs;
        }

        // Mutates a cloned record in place; returns true if any occurrence was renamed.
        bool MutateRecord(
            Omf::OmfRecord&                                       rec,
            std::string_view const                                oldName,
            std::string_view const                                newName,
            bool const                                            caseInsensitive,
            std::unordered_map<std::uint16_t, QStringList> const& symLnameRefs,
            std::uint16_t const                                   lnamesStartIdx
        ) {
            bool changed { false };
            auto match = [&]( std::string_view const s ) {
                return MatchesSymbol( s, oldName, caseInsensitive );
            };

            if ( auto* r { rec.As<Omf::OmfPubdefRecord>( ) }; r ) {
                auto syms { r->GetSymbols( ) };
                for ( auto& sym : syms ) {
                    if ( match( sym.name ) ) { sym.name = std::string { newName }; changed = true; }
                }
                if ( changed ) { r->SetSymbols( std::move( syms ) ); }
                return changed;
            }
            if ( auto* r { rec.As<Omf::OmfExtdefRecord>( ) }; r ) {
                auto syms { r->GetSymbols( ) };
                for ( auto& sym : syms ) {
                    if ( match( sym.name ) ) { sym.name = std::string { newName }; changed = true; }
                }
                if ( changed ) { r->SetSymbols( std::move( syms ) ); }
                return changed;
            }
            if ( auto* r { rec.As<Omf::OmfComdefRecord>( ) }; r ) {
                auto syms { r->GetSymbols( ) };
                for ( auto& sym : syms ) {
                    if ( match( sym.name ) ) { sym.name = std::string { newName }; changed = true; }
                }
                if ( changed ) { r->SetSymbols( std::move( syms ) ); }
                return changed;
            }
            if ( auto* r { rec.As<Omf::OmfLocsymRecord>( ) }; r ) {
                auto syms { r->GetSymbols( ) };
                for ( auto& sym : syms ) {
                    if ( match( sym.name ) ) { sym.name = std::string { newName }; changed = true; }
                }
                if ( changed ) { r->SetSymbols( std::move( syms ) ); }
                return changed;
            }
            if ( auto* r { rec.As<Omf::OmfDebsymRecord>( ) }; r ) {
                auto syms { r->GetSymbols( ) };
                for ( auto& sym : syms ) {
                    if ( match( sym.name ) ) { sym.name = std::string { newName }; changed = true; }
                }
                if ( changed ) { r->SetSymbols( std::move( syms ) ); }
                return changed;
            }
            if ( auto* r { rec.As<Omf::OmfAliasRecord>( ) }; r ) {
                auto aliases { r->GetAliases( ) };
                for ( auto& entry : aliases ) {
                    if ( match( entry.aliasName ) )      { entry.aliasName      = std::string { newName }; changed = true; }
                    if ( match( entry.substituteName ) ) { entry.substituteName = std::string { newName }; changed = true; }
                }
                if ( changed ) { r->SetAliases( std::move( aliases ) ); }
                return changed;
            }
            if ( auto* r { rec.As<Omf::OmfLnamesRecord>( ) }; r ) {
                auto const& names { r->GetNames( ) };
                for ( std::size_t i { }, limit { names.size( ) }; i < limit; ++i ) {
                    std::uint16_t const nameIdx { static_cast<std::uint16_t>( lnamesStartIdx + i ) };
                    if ( symLnameRefs.contains( nameIdx ) && match( names[i] ) ) {
                        r->SetName( i, std::string { newName } );
                        changed = true;
                    }
                }
                return changed;
            }
            if ( auto* r { rec.As<Omf::OmfLibdicRecord>( ) }; r ) {
                auto groups { r->GetModulePublicGroups( ) };
                for ( auto& grp : groups ) {
                    for ( auto& sym : grp ) {
                        if ( match( sym ) ) { sym = std::string { newName }; changed = true; }
                    }
                }
                if ( changed ) { r->SetModulePublicGroups( std::move( groups ) ); }
                return changed;
            }
            return false;
        }

    } // anonymous namespace

    int RenamePlan::GetAffectedDocumentCount( ) const {
        std::set<int> docs;
        for ( RenameHit const& h : hits ) {
            docs.insert( h.documentIndex );
        }
        return static_cast<int>( docs.size( ) );
    }

    std::vector<std::string> SymbolRenamer::CollectSymbolsInScope(
        OmfWorkspace const& workspace,
        RenameScope const   scope,
        int const           activeDocIndex,
        int const           activeModuleIndex
    ) {
        std::set<std::string> unique;
        auto addIfNonEmpty = [&]( std::string const& s ) {
            if ( !s.empty( ) ) {
                unique.insert( s );
            }
        };

        for ( int const docIdx : TargetDocumentsForScope( workspace, scope, activeDocIndex ) ) {
            OmfDocument const* const doc { workspace.GetDocument( docIdx ) };
            if ( doc == nullptr ) {
                continue;
            }
            auto const& mods { doc->GetFile( ).GetModules( ) };
            for ( std::size_t m { }, modLimit { mods.size( ) }; m < modLimit; ++m ) {
                if ( ( scope == RenameScope::CurrentModule ) && ( static_cast<int>( m ) != activeModuleIndex ) ) {
                    continue;
                }
                auto const& mod          { mods[m] };
                auto const  symLnameRefs { CollectSymbolLnameRefs( mod ) };
                std::uint16_t nameCursor { 1u };

                for ( auto const& recPtr : mod.GetRecords( ) ) {
                    Omf::OmfRecord const& rec { *recPtr };
                    if ( auto const* pub { rec.As<Omf::OmfPubdefRecord>( ) }; pub ) {
                        for ( auto const& sym : pub->GetSymbols( ) ) { addIfNonEmpty( sym.name ); }
                    } else if ( auto const* ext { rec.As<Omf::OmfExtdefRecord>( ) }; ext ) {
                        for ( auto const& sym : ext->GetSymbols( ) ) { addIfNonEmpty( sym.name ); }
                    } else if ( auto const* com { rec.As<Omf::OmfComdefRecord>( ) }; com ) {
                        for ( auto const& sym : com->GetSymbols( ) ) { addIfNonEmpty( sym.name ); }
                    } else if ( auto const* locSym { rec.As<Omf::OmfLocsymRecord>( ) }; locSym ) {
                        for ( auto const& sym : locSym->GetSymbols( ) ) { addIfNonEmpty( sym.name ); }
                    } else if ( auto const* deb { rec.As<Omf::OmfDebsymRecord>( ) }; deb ) {
                        for ( auto const& sym : deb->GetSymbols( ) ) { addIfNonEmpty( sym.name ); }
                    } else if ( auto const* al { rec.As<Omf::OmfAliasRecord>( ) }; al ) {
                        for ( auto const& a : al->GetAliases( ) ) {
                            addIfNonEmpty( a.aliasName );
                            addIfNonEmpty( a.substituteName );
                        }
                    } else if ( auto const* ln { rec.As<Omf::OmfLnamesRecord>( ) }; ln ) {
                        auto const& names { ln->GetNames( ) };
                        for ( std::size_t i { }, nLimit { names.size( ) }; i < nLimit; ++i ) {
                            if ( symLnameRefs.contains( static_cast<std::uint16_t>( nameCursor + i ) ) ) {
                                addIfNonEmpty( names[i] );
                            }
                        }
                        nameCursor = static_cast<std::uint16_t>( nameCursor + names.size( ) );
                    }
                }
            }
        }

        return std::vector<std::string>( unique.begin( ), unique.end( ) );
    }

    RenamePlan SymbolRenamer::PlanRename(
        OmfWorkspace const&    workspace,
        RenameScope const      scope,
        int const              activeDocIndex,
        int const              activeModuleIndex,
        std::string_view const oldRawName,
        QString const&         newDisplayName,
        Omf::CodePage const    codePage,
        bool const             caseInsensitive
    ) {
        RenamePlan plan;
        plan.scope           = scope;
        plan.caseInsensitive = caseInsensitive;
        plan.oldRawName      = std::string { oldRawName };
        plan.oldDisplayName  = DecodeToQString( oldRawName, codePage );
        plan.newDisplayName  = newDisplayName;

        if ( oldRawName.empty( ) ) {
            plan.validationError = QStringLiteral( "Select or enter an existing symbol name to rename." );
            return plan;
        }
        if ( newDisplayName.isEmpty( ) ) {
            plan.validationError = QStringLiteral( "New symbol name cannot be empty." );
            return plan;
        }

        std::optional<std::string> const encoded {
            Omf::EncodeOmfStringUtf8( newDisplayName.toStdString( ), codePage )
        };
        if ( !encoded.has_value( ) ) {
            plan.validationError = QStringLiteral( "New symbol name contains characters that cannot be encoded in the active code page." );
            return plan;
        }
        if ( encoded->size( ) > 255u ) {
            plan.validationError = QStringLiteral( "New symbol name exceeds the 255-byte OMF string limit (%1)." ).arg( FormatByteCount( encoded->size( ) ) );
            return plan;
        }
        if ( ( *encoded == oldRawName ) && !caseInsensitive ) {
            plan.validationError = QStringLiteral( "New symbol name is identical to the current name." );
            return plan;
        }
        plan.newRawName = *encoded;

        auto match = [&]( std::string_view const s ) {
            return MatchesSymbol( s, oldRawName, caseInsensitive );
        };

        for ( int const docIdx : TargetDocumentsForScope( workspace, scope, activeDocIndex ) ) {
            OmfDocument const* const doc { workspace.GetDocument( docIdx ) };
            if ( doc == nullptr ) {
                continue;
            }
            QString const& fileName { doc->GetDisplayName( ) };
            bool           docHit   { false };

            auto const& mods { doc->GetFile( ).GetModules( ) };
            for ( std::size_t m { }, modLimit { mods.size( ) }; m < modLimit; ++m ) {
                if ( ( scope == RenameScope::CurrentModule ) && ( static_cast<int>( m ) != activeModuleIndex ) ) {
                    continue;
                }
                auto const&   mod          { mods[m] };
                QString const modName      { ResolveModuleDisplayName( mod, m, codePage ) };
                auto const    symLnameRefs { CollectSymbolLnameRefs( mod ) };
                std::uint16_t nameCursor   { 1u };

                auto const recs { mod.GetRecords( ) };
                for ( std::size_t r { }, recLimit { recs.size( ) }; r < recLimit; ++r ) {
                    Omf::OmfRecord const& rec      { *recs[r] };
                    RecordLocation const  loc      { docIdx, static_cast<int>( m ), static_cast<int>( r ), false, false };
                    QString const         recLabel { MakeRecordLabel( static_cast<int>( r ), rec.GetRecordType( ) ) };

                    auto addHit = [&]( QString const& summary ) {
                        plan.hits.push_back( RenameHit { docIdx, static_cast<int>( m ), loc, fileName, modName, recLabel, summary } );
                        docHit = true;
                    };

                    if ( auto const* pub { rec.As<Omf::OmfPubdefRecord>( ) }; pub ) {
                        for ( std::size_t i { }, n { pub->GetSymbols( ).size( ) }; i < n; ++i ) {
                            if ( match( pub->GetSymbols( )[i].name ) ) {
                                addHit( QStringLiteral( "Symbol[%1] (Public%2)" ).arg( i ).arg( pub->IsLocal( ) ? QStringLiteral( ", Local" ) : QString { } ) );
                            }
                        }
                    } else if ( auto const* ext { rec.As<Omf::OmfExtdefRecord>( ) }; ext ) {
                        for ( std::size_t i { }, n { ext->GetSymbols( ).size( ) }; i < n; ++i ) {
                            if ( match( ext->GetSymbols( )[i].name ) ) {
                                addHit( QStringLiteral( "External[%1]%2" ).arg( i ).arg( ext->IsLocal( ) ? QStringLiteral( " (Local)" ) : QString { } ) );
                            }
                        }
                    } else if ( auto const* com { rec.As<Omf::OmfComdefRecord>( ) }; com ) {
                        for ( std::size_t i { }, n { com->GetSymbols( ).size( ) }; i < n; ++i ) {
                            if ( match( com->GetSymbols( )[i].name ) ) {
                                addHit( QStringLiteral( "Communal[%1]%2" ).arg( i ).arg( com->IsLocal( ) ? QStringLiteral( " (Local)" ) : QString { } ) );
                            }
                        }
                    } else if ( auto const* locSym { rec.As<Omf::OmfLocsymRecord>( ) }; locSym ) {
                        for ( std::size_t i { }, n { locSym->GetSymbols( ).size( ) }; i < n; ++i ) {
                            if ( match( locSym->GetSymbols( )[i].name ) ) {
                                addHit( QStringLiteral( "LocalSymbol[%1]" ).arg( i ) );
                            }
                        }
                    } else if ( auto const* deb { rec.As<Omf::OmfDebsymRecord>( ) }; deb ) {
                        for ( std::size_t i { }, n { deb->GetSymbols( ).size( ) }; i < n; ++i ) {
                            if ( match( deb->GetSymbols( )[i].name ) ) {
                                addHit( QStringLiteral( "DebugSymbol[%1]" ).arg( i ) );
                            }
                        }
                    } else if ( auto const* al { rec.As<Omf::OmfAliasRecord>( ) }; al ) {
                        for ( std::size_t i { }, n { al->GetAliases( ).size( ) }; i < n; ++i ) {
                            auto const& e { al->GetAliases( )[i] };
                            if ( match( e.aliasName ) )      { addHit( QStringLiteral( "Alias[%1].aliasName" ).arg( i ) );      }
                            if ( match( e.substituteName ) ) { addHit( QStringLiteral( "Alias[%1].substituteName" ).arg( i ) ); }
                        }
                    } else if ( auto const* ln { rec.As<Omf::OmfLnamesRecord>( ) }; ln ) {
                        auto const& names { ln->GetNames( ) };
                        for ( std::size_t i { }, n { names.size( ) }; i < n; ++i ) {
                            std::uint16_t const idx { static_cast<std::uint16_t>( nameCursor + i ) };
                            auto const it { symLnameRefs.find( idx ) };
                            if ( ( it != symLnameRefs.end( ) ) && match( names[i] ) ) {
                                addHit( QStringLiteral( "Name #%1 (used by %2)" ).arg( idx ).arg( it->second.join( QStringLiteral( ", " ) ) ) );
                            }
                        }
                        nameCursor = static_cast<std::uint16_t>( nameCursor + names.size( ) );
                    }
                }
            }

            // Check Intel LIBDIC in leading/trailing records when scope includes the whole file
            if ( scope != RenameScope::CurrentModule ) {
                auto checkWrapper = [&]( std::span<std::unique_ptr<Omf::OmfRecord> const> const recs, bool const isLeading ) {
                    for ( std::size_t i { }, limit { recs.size( ) }; i < limit; ++i ) {
                        if ( auto const* dic { recs[i]->As<Omf::OmfLibdicRecord>( ) }; dic ) {
                            auto const& groups { dic->GetModulePublicGroups( ) };
                            for ( std::size_t g { }, gLim { groups.size( ) }; g < gLim; ++g ) {
                                for ( std::size_t s { }, sLim { groups[g].size( ) }; s < sLim; ++s ) {
                                    if ( match( groups[g][s] ) ) {
                                        RecordLocation const loc { docIdx, -1, static_cast<int>( i ), isLeading, !isLeading };
                                        plan.hits.push_back( RenameHit {
                                            docIdx,
                                            -1,
                                            loc,
                                            fileName,
                                            QStringLiteral( "<Library>" ),
                                            MakeRecordLabel( static_cast<int>( i ), dic->GetRecordType( ) ),
                                            QStringLiteral( "LIBDIC ModuleGroup[%1][%2]" ).arg( g ).arg( s )
                                        } );
                                        docHit = true;
                                    }
                                }
                            }
                        }
                    }
                };
                checkWrapper( doc->GetFile( ).GetLeadingRecords( ),  true  );
                checkWrapper( doc->GetFile( ).GetTrailingRecords( ), false );
            }

            if ( docHit && doc->GetFile( ).IsMsLibrary( ) ) {
                plan.msLibFilesToRebuild.append( fileName );
            }
        }

        return plan;
    }

    int SymbolRenamer::ApplyPlan( OmfWorkspace& workspace, RenamePlan const& plan ) {
        if ( !plan.IsValid( ) || !plan.HasHits( ) ) {
            return 0;
        }

        // Deduplicate RecordLocations per documentIndex in stable order
        std::map<int, std::vector<RecordLocation>> locsByDoc;
        for ( RenameHit const& hit : plan.hits ) {
            auto& vec { locsByDoc[hit.documentIndex] };
            if ( std::find( vec.begin( ), vec.end( ), hit.location ) == vec.end( ) ) {
                vec.push_back( hit.location );
            }
        }

        int totalModifiedRecords { };
        QString const macroText {
            QStringLiteral( "Rename '%1' -> '%2'" ).arg( plan.oldDisplayName, plan.newDisplayName )
        };

        for ( auto const& [docIdx, locs] : locsByDoc ) {
            OmfDocument* const doc { workspace.GetDocument( docIdx ) };
            if ( doc == nullptr ) {
                continue;
            }

            // Precompute per-module symbol LNAME refs & starting LNAMES indices before mutating
            std::unordered_map<int, std::unordered_map<std::uint16_t, QStringList>> modSymLnameRefs;
            std::unordered_map<int, std::unordered_map<int, std::uint16_t>>         modLnamesStart;
            auto const& mods { doc->GetFile( ).GetModules( ) };
            for ( RecordLocation const& loc : locs ) {
                if ( !loc.isLeading && !loc.isTrailing && ( loc.moduleIndex >= 0 ) &&
                     !modSymLnameRefs.contains( loc.moduleIndex ) &&
                     ( static_cast<std::size_t>( loc.moduleIndex ) < mods.size( ) ) ) {
                    auto const& mod { mods[static_cast<std::size_t>( loc.moduleIndex )] };
                    modSymLnameRefs[loc.moduleIndex] = CollectSymbolLnameRefs( mod );
                    std::uint16_t cursor { 1u };
                    auto const recs { mod.GetRecords( ) };
                    for ( std::size_t r { }, lim { recs.size( ) }; r < lim; ++r ) {
                        if ( auto const* ln { recs[r]->As<Omf::OmfLnamesRecord>( ) }; ln ) {
                            modLnamesStart[loc.moduleIndex][static_cast<int>( r )] = cursor;
                            cursor = static_cast<std::uint16_t>( cursor + ln->GetNames( ).size( ) );
                        }
                    }
                }
            }

            static std::unordered_map<std::uint16_t, QStringList> const kEmptyRefs;
            UndoStack& stack { doc->GetUndoStack( ) };
            stack.BeginMacro( macroText );
            int docModified { };

            for ( RecordLocation const& loc : locs ) {
                Omf::OmfRecord const* const orig { doc->GetRecordAt( loc ) };
                if ( orig == nullptr ) {
                    continue;
                }
                auto cloned { orig->Clone( ) };
                auto const& refs {
                    ( !loc.isLeading && !loc.isTrailing && modSymLnameRefs.contains( loc.moduleIndex ) )
                        ? modSymLnameRefs[loc.moduleIndex]
                        : kEmptyRefs
                };
                std::uint16_t lnamesStart { 1u };
                if ( auto itMod { modLnamesStart.find( loc.moduleIndex ) }; itMod != modLnamesStart.end( ) ) {
                    if ( auto itRec { itMod->second.find( loc.recordIndex ) }; itRec != itMod->second.end( ) ) {
                        lnamesStart = itRec->second;
                    }
                }

                if ( MutateRecord( *cloned, plan.oldRawName, plan.newRawName, plan.caseInsensitive, refs, lnamesStart ) ) {
                    stack.Push( std::make_unique<ModifyRecordCommand>( doc, loc, std::move( cloned ), macroText ) );
                    ++docModified;
                    ++totalModifiedRecords;
                }
            }

            stack.EndMacro( );

            if ( docModified > 0 ) {
                if ( doc->GetFile( ).IsMsLibrary( ) ) {
                    doc->GetFile( ).RebuildLibraryLayout( doc->GetSaveChecksumPolicy( ) );
                }
                workspace.NotifyDocumentChanged( docIdx );
            }
        }

        return totalModifiedRecords;
    }

} // namespace OmfExplorer

