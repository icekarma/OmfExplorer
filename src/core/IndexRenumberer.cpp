#include "core/IndexRenumberer.h"

#include <algorithm>
#include <utility>
#include <variant>
#include <vector>

#include <QCoreApplication>

namespace OmfExplorer {

    namespace {

        // Remaps a single 1-based index value using oldToNew.
        // Returns true if value changed (or became dangling).
        bool RemapOne(
            std::uint16_t&                                          val,
            std::unordered_map<std::uint16_t, std::uint16_t> const& map,
            bool const                                              mutate,
            int&                                                    updatedCount,
            int&                                                    danglingCount
        ) {
            if ( val == 0u ) {
                return false;
            }
            auto const it { map.find( val ) };
            if ( it == map.end( ) ) {
                return false;
            }
            if ( it->second == val ) {
                return false;
            }
            if ( it->second == 0u ) {
                ++danglingCount;
            } else {
                ++updatedCount;
            }
            if ( mutate ) {
                val = it->second;
            }
            return true;
        }

        bool ProcessFixupTargetSpec(
            Omf::FixupTargetSpec&                                   spec,
            IndexSpace const                                        space,
            std::unordered_map<std::uint16_t, std::uint16_t> const& map,
            bool const                                              mutate,
            int&                                                    updatedCount,
            int&                                                    danglingCount
        ) {
            bool changed { false };
            if ( !spec.frameUsesThread && spec.frameDatum.has_value( ) ) {
                bool const matches {
                    ( ( space == IndexSpace::Segment  ) && ( spec.frameMethodOrThread == 0u ) ) ||
                    ( ( space == IndexSpace::Group    ) && ( spec.frameMethodOrThread == 1u ) ) ||
                    ( ( space == IndexSpace::External ) && ( spec.frameMethodOrThread == 2u ) )
                };
                if ( matches ) {
                    std::uint16_t v { *spec.frameDatum };
                    if ( RemapOne( v, map, mutate, updatedCount, danglingCount ) ) {
                        changed = true;
                        if ( mutate ) {
                            spec.frameDatum = v;
                        }
                    }
                }
            }
            if ( !spec.targetUsesThread && spec.targetDatum.has_value( ) ) {
                std::uint8_t const bm { static_cast<std::uint8_t>( spec.targetMethodOrThread & 0x03u ) };
                bool const matches {
                    ( ( space == IndexSpace::Segment  ) && ( bm == 0u ) ) ||
                    ( ( space == IndexSpace::Group    ) && ( bm == 1u ) ) ||
                    ( ( space == IndexSpace::External ) && ( bm == 2u ) )
                };
                if ( matches ) {
                    std::uint16_t v { *spec.targetDatum };
                    if ( RemapOne( v, map, mutate, updatedCount, danglingCount ) ) {
                        changed = true;
                        if ( mutate ) {
                            spec.targetDatum = v;
                        }
                    }
                }
            }
            return changed;
        }

        // Inspects (or mutates) a single record for references in `space`.
        bool ProcessRecord(
            Omf::OmfRecord&                                         rec,
            IndexSpace const                                        space,
            std::unordered_map<std::uint16_t, std::uint16_t> const& map,
            bool const                                              mutate,
            int&                                                    updatedCount,
            int&                                                    danglingCount
        ) {
            bool changed { false };

            if ( auto* seg { rec.As<Omf::OmfSegdefRecord>( ) }; seg && ( space == IndexSpace::Name ) ) {
                std::uint16_t n1 { seg->GetSegmentNameIndex( ).value };
                std::uint16_t n2 { seg->GetClassNameIndex( ).value   };
                std::uint16_t n3 { seg->GetOverlayNameIndex( ).value };
                bool const c1 { RemapOne( n1, map, mutate, updatedCount, danglingCount ) };
                bool const c2 { RemapOne( n2, map, mutate, updatedCount, danglingCount ) };
                bool const c3 { RemapOne( n3, map, mutate, updatedCount, danglingCount ) };
                changed = c1 || c2 || c3;
                if ( mutate && changed ) {
                    if ( c1 ) { seg->SetSegmentNameIndex( Omf::NameIndex { n1 } ); }
                    if ( c2 ) { seg->SetClassNameIndex(   Omf::NameIndex { n2 } ); }
                    if ( c3 ) { seg->SetOverlayNameIndex( Omf::NameIndex { n3 } ); }
                }
                return changed;
            }

            if ( auto* grp { rec.As<Omf::OmfGrpdefRecord>( ) }; grp ) {
                if ( space == IndexSpace::Name ) {
                    std::uint16_t n { grp->GetGroupNameIndex( ).value };
                    if ( RemapOne( n, map, mutate, updatedCount, danglingCount ) ) {
                        changed = true;
                        if ( mutate ) {
                            grp->SetGroupNameIndex( Omf::NameIndex { n } );
                        }
                    }
                } else if ( space == IndexSpace::Segment ) {
                    auto comps { grp->GetComponents( ) };
                    for ( auto& c : comps ) {
                        if ( c.descriptor == 0xFFu ) {
                            std::uint16_t s { c.segmentIndex.value };
                            if ( RemapOne( s, map, mutate, updatedCount, danglingCount ) ) {
                                changed = true;
                                if ( mutate ) {
                                    c.segmentIndex = Omf::SegmentIndex { s };
                                }
                            }
                        }
                    }
                    if ( mutate && changed ) {
                        grp->SetComponents( std::move( comps ) );
                    }
                }
                return changed;
            }

            if ( auto* pub { rec.As<Omf::OmfPubdefRecord>( ) }; pub ) {
                if ( space == IndexSpace::Group ) {
                    std::uint16_t g { pub->GetBaseGroup( ).value };
                    if ( RemapOne( g, map, mutate, updatedCount, danglingCount ) ) {
                        changed = true;
                        if ( mutate ) { pub->SetBaseGroup( Omf::GroupIndex { g } ); }
                    }
                } else if ( space == IndexSpace::Segment ) {
                    std::uint16_t s { pub->GetBaseSegment( ).value };
                    if ( RemapOne( s, map, mutate, updatedCount, danglingCount ) ) {
                        changed = true;
                        if ( mutate ) { pub->SetBaseSegment( Omf::SegmentIndex { s } ); }
                    }
                }
                return changed;
            }

            if ( auto* locsym { rec.As<Omf::OmfLocsymRecord>( ) }; locsym ) {
                if ( space == IndexSpace::Group ) {
                    std::uint16_t g { locsym->GetBaseGroup( ).value };
                    if ( RemapOne( g, map, mutate, updatedCount, danglingCount ) ) {
                        changed = true;
                        if ( mutate ) { locsym->SetBaseGroup( Omf::GroupIndex { g } ); }
                    }
                } else if ( space == IndexSpace::Segment ) {
                    std::uint16_t s { locsym->GetBaseSegment( ).value };
                    if ( RemapOne( s, map, mutate, updatedCount, danglingCount ) ) {
                        changed = true;
                        if ( mutate ) { locsym->SetBaseSegment( Omf::SegmentIndex { s } ); }
                    }
                }
                return changed;
            }

            if ( auto* linnum { rec.As<Omf::OmfLinnumRecord>( ) }; linnum ) {
                if ( space == IndexSpace::Group ) {
                    std::uint16_t g { linnum->GetBaseGroup( ).value };
                    if ( RemapOne( g, map, mutate, updatedCount, danglingCount ) ) {
                        changed = true;
                        if ( mutate ) { linnum->SetBaseGroup( Omf::GroupIndex { g } ); }
                    }
                } else if ( space == IndexSpace::Segment ) {
                    std::uint16_t s { linnum->GetBaseSegment( ).value };
                    if ( RemapOne( s, map, mutate, updatedCount, danglingCount ) ) {
                        changed = true;
                        if ( mutate ) { linnum->SetBaseSegment( Omf::SegmentIndex { s } ); }
                    }
                }
                return changed;
            }

            if ( auto* linsym { rec.As<Omf::OmfLinsymRecord>( ) }; linsym && ( space == IndexSpace::Name ) ) {
                std::uint16_t n { linsym->GetSymbolNameIndex( ).value };
                if ( RemapOne( n, map, mutate, updatedCount, danglingCount ) ) {
                    changed = true;
                    if ( mutate ) { linsym->SetSymbolNameIndex( Omf::NameIndex { n } ); }
                }
                return changed;
            }

            if ( auto* led { rec.As<Omf::OmfLedataRecord>( ) }; led && ( space == IndexSpace::Segment ) ) {
                std::uint16_t s { led->GetSegmentIndex( ).value };
                if ( RemapOne( s, map, mutate, updatedCount, danglingCount ) ) {
                    changed = true;
                    if ( mutate ) { led->SetSegmentIndex( Omf::SegmentIndex { s } ); }
                }
                return changed;
            }

            if ( auto* lid { rec.As<Omf::OmfLidataRecord>( ) }; lid && ( space == IndexSpace::Segment ) ) {
                std::uint16_t s { lid->GetSegmentIndex( ).value };
                if ( RemapOne( s, map, mutate, updatedCount, danglingCount ) ) {
                    changed = true;
                    if ( mutate ) { lid->SetSegmentIndex( Omf::SegmentIndex { s } ); }
                }
                return changed;
            }

            if ( auto* cext { rec.As<Omf::OmfCextdefRecord>( ) }; cext && ( space == IndexSpace::Name ) ) {
                auto exts { cext->GetExternals( ) };
                for ( auto& e : exts ) {
                    std::uint16_t n { e.logicalNameIndex.value };
                    if ( RemapOne( n, map, mutate, updatedCount, danglingCount ) ) {
                        changed = true;
                        if ( mutate ) { e.logicalNameIndex = Omf::NameIndex { n }; }
                    }
                }
                if ( mutate && changed ) { cext->SetExternals( std::move( exts ) ); }
                return changed;
            }

            if ( auto* cd { rec.As<Omf::OmfComdatRecord>( ) }; cd ) {
                if ( space == IndexSpace::Name ) {
                    std::uint16_t n { cd->GetPublicNameIndex( ).value };
                    if ( RemapOne( n, map, mutate, updatedCount, danglingCount ) ) {
                        changed = true;
                        if ( mutate ) { cd->SetPublicNameIndex( Omf::NameIndex { n } ); }
                    }
                } else if ( ( space == IndexSpace::Group ) || ( space == IndexSpace::Segment ) ) {
                    std::uint16_t g { cd->GetPublicBaseGroup( ).value   };
                    std::uint16_t s { cd->GetPublicBaseSegment( ).value };
                    bool const cg { ( space == IndexSpace::Group   ) && RemapOne( g, map, mutate, updatedCount, danglingCount ) };
                    bool const cs { ( space == IndexSpace::Segment ) && RemapOne( s, map, mutate, updatedCount, danglingCount ) };
                    changed = cg || cs;
                    if ( mutate && changed ) {
                        cd->SetExplicitBase( Omf::GroupIndex { g }, Omf::SegmentIndex { s }, cd->GetPublicBaseFrame( ) );
                    }
                }
                return changed;
            }

            if ( auto* bp { rec.As<Omf::OmfBakpatRecord>( ) }; bp && ( space == IndexSpace::Segment ) ) {
                std::uint16_t s { bp->GetSegmentIndex( ).value };
                if ( RemapOne( s, map, mutate, updatedCount, danglingCount ) ) {
                    changed = true;
                    if ( mutate ) { bp->SetSegmentIndex( Omf::SegmentIndex { s } ); }
                }
                return changed;
            }

            if ( auto* nbp { rec.As<Omf::OmfNbkpatRecord>( ) }; nbp && ( space == IndexSpace::Name ) ) {
                std::uint16_t n { nbp->GetPublicNameIndex( ).value };
                if ( RemapOne( n, map, mutate, updatedCount, danglingCount ) ) {
                    changed = true;
                    if ( mutate ) { nbp->SetPublicNameIndex( Omf::NameIndex { n } ); }
                }
                return changed;
            }

            if ( auto* blk { rec.As<Omf::OmfBlkdefRecord>( ) }; blk && ( ( space == IndexSpace::Group ) || ( space == IndexSpace::Segment ) ) ) {
                std::uint16_t g { blk->GetBaseGroup( ).value   };
                std::uint16_t s { blk->GetBaseSegment( ).value };
                bool const cg { ( space == IndexSpace::Group   ) && RemapOne( g, map, mutate, updatedCount, danglingCount ) };
                bool const cs { ( space == IndexSpace::Segment ) && RemapOne( s, map, mutate, updatedCount, danglingCount ) };
                changed = cg || cs;
                if ( mutate && changed ) {
                    blk->SetBase( Omf::GroupIndex { g }, Omf::SegmentIndex { s }, blk->GetBaseFrame( ) );
                }
                return changed;
            }

            if ( auto* fix { rec.As<Omf::OmfFixuppRecord>( ) }; fix ) {
                auto subs { fix->GetSubrecords( ) };
                for ( auto& sub : subs ) {
                    if ( std::holds_alternative<Omf::OmfFixuppRecord::ThreadSubrecord>( sub ) ) {
                        auto& ts { std::get<Omf::OmfFixuppRecord::ThreadSubrecord>( sub ) };
                        std::uint8_t const m { ts.isFrameThread ? ts.method : static_cast<std::uint8_t>( ts.method & 0x03u ) };
                        bool const matches {
                            ( ( space == IndexSpace::Segment  ) && ( m == 0u ) ) ||
                            ( ( space == IndexSpace::Group    ) && ( m == 1u ) ) ||
                            ( ( space == IndexSpace::External ) && ( m == 2u ) )
                        };
                        if ( matches && RemapOne( ts.index, map, mutate, updatedCount, danglingCount ) ) {
                            changed = true;
                        }
                    } else {
                        auto& fs { std::get<Omf::OmfFixuppRecord::FixupSubrecord>( sub ) };
                        if ( ProcessFixupTargetSpec( fs.target, space, map, mutate, updatedCount, danglingCount ) ) {
                            changed = true;
                        }
                    }
                }
                if ( mutate && changed ) {
                    fix->SetSubrecords( std::move( subs ) );
                }
                return changed;
            }

            if ( auto* modend { rec.As<Omf::OmfModendRecord>( ) }; modend && modend->IsStartRelocatable( ) ) {
                auto spec { std::get<Omf::FixupTargetSpec>( modend->GetStartAddress( ) ) };
                if ( ProcessFixupTargetSpec( spec, space, map, mutate, updatedCount, danglingCount ) ) {
                    changed = true;
                    if ( mutate ) {
                        modend->SetStartAddress( spec );
                    }
                }
                return changed;
            }

            if ( auto* regint { rec.As<Omf::OmfRegintRecord>( ) }; regint ) {
                auto entries { regint->GetEntries( ) };
                for ( auto& e : entries ) {
                    if ( e.isRelocatable && ProcessFixupTargetSpec( e.relocTarget, space, map, mutate, updatedCount, danglingCount ) ) {
                        changed = true;
                    }
                }
                if ( mutate && changed ) { regint->SetEntries( std::move( entries ) ); }
                return changed;
            }

            if ( auto* red { rec.As<Omf::OmfRedataRecord>( ) }; red ) {
                auto spec { red->GetBaseSpec( ) };
                if ( ProcessFixupTargetSpec( spec, space, map, mutate, updatedCount, danglingCount ) ) {
                    changed = true;
                    if ( mutate ) { red->SetBaseSpec( spec ); }
                }
                return changed;
            }

            if ( auto* rid { rec.As<Omf::OmfRidataRecord>( ) }; rid ) {
                auto spec { rid->GetBaseSpec( ) };
                if ( ProcessFixupTargetSpec( spec, space, map, mutate, updatedCount, danglingCount ) ) {
                    changed = true;
                    if ( mutate ) { rid->SetBaseSpec( spec ); }
                }
                return changed;
            }

            if ( auto* deb { rec.As<Omf::OmfDebsymRecord>( ) }; deb ) {
                auto spec { deb->GetBaseSpec( ) };
                if ( ProcessFixupTargetSpec( spec, space, map, mutate, updatedCount, danglingCount ) ) {
                    changed = true;
                    if ( mutate ) { deb->SetBaseSpec( spec ); }
                }
                return changed;
            }

            return false;
        }

        IndexRemapPlan FinalizePlan(
            Omf::OmfModule const&                            module,
            IndexSpace const                                 space,
            std::unordered_map<std::uint16_t, std::uint16_t> oldToNew,
            std::optional<std::size_t> const                 skipRecordIndex = std::nullopt
        ) {
            IndexRemapPlan plan;
            plan.space    = space;
            plan.oldToNew = std::move( oldToNew );

            auto const recs { module.GetRecords( ) };
            for ( std::size_t r { }, limit { recs.size( ) }; r < limit; ++r ) {
                if ( skipRecordIndex.has_value( ) && ( r == *skipRecordIndex ) ) {
                    continue;
                }
                int upd { };
                int dng { };
                if ( ProcessRecord( *recs[r], space, plan.oldToNew, false, upd, dng ) ) {
                    ++plan.affectedRecordCount;
                    plan.updatedRefCount  += upd;
                    plan.danglingRefCount += dng;
                }
            }

            QString const refsText { QCoreApplication::translate( "OmfExplorer", "%n reference(s)", nullptr, plan.updatedRefCount ) };
            QString const recsText { QCoreApplication::translate( "OmfExplorer", "%n record(s)",    nullptr, plan.affectedRecordCount ) };
            QString const dangText {
                ( plan.danglingRefCount > 0 )
                    ? QStringLiteral( " (%1)" ).arg(
                        QCoreApplication::translate(
                            "OmfExplorer",
                            "%n reference(s) point to a deleted index and will be cleared to #0",
                            nullptr,
                            plan.danglingRefCount
                        ) )
                    : QString { }
            };
            plan.summary = QStringLiteral( "%1 across %2 in %3 index space will be updated%4." )
                .arg( refsText, recsText, IndexRenumberer::GetIndexSpaceName( space ), dangText );
            return plan;
        }

    } // anonymous namespace

    std::optional<IndexSpace> IndexRenumberer::GetIndexSpaceForRecord( Omf::OmfRecord const& rec ) noexcept {
        if ( rec.As<Omf::OmfLnamesRecord>( ) != nullptr ) { return IndexSpace::Name;     }
        if ( rec.As<Omf::OmfSegdefRecord>( ) != nullptr ) { return IndexSpace::Segment;  }
        if ( rec.As<Omf::OmfGrpdefRecord>( ) != nullptr ) { return IndexSpace::Group;    }
        if ( rec.As<Omf::OmfExtdefRecord>( ) != nullptr ) { return IndexSpace::External; }
        if ( rec.As<Omf::OmfComdefRecord>( ) != nullptr ) { return IndexSpace::External; }
        if ( rec.As<Omf::OmfCextdefRecord>( ) != nullptr ) { return IndexSpace::External; }
        return std::nullopt;
    }

    std::size_t IndexRenumberer::GetEntryCountForRecord( Omf::OmfRecord const& rec ) noexcept {
        if ( auto const* l { rec.As<Omf::OmfLnamesRecord>( ) };  l  ) { return l->GetNames( ).size( );      }
        if ( rec.As<Omf::OmfSegdefRecord>( ) != nullptr )             { return 1u;                          }
        if ( rec.As<Omf::OmfGrpdefRecord>( ) != nullptr )             { return 1u;                          }
        if ( auto const* e { rec.As<Omf::OmfExtdefRecord>( ) };  e  ) { return e->GetSymbols( ).size( );    }
        if ( auto const* c { rec.As<Omf::OmfComdefRecord>( ) };  c  ) { return c->GetSymbols( ).size( );    }
        if ( auto const* ce { rec.As<Omf::OmfCextdefRecord>( ) }; ce ) { return ce->GetExternals( ).size( ); }
        return 0u;
    }

    QString IndexRenumberer::GetIndexSpaceName( IndexSpace const space ) {
        switch ( space ) {
            case IndexSpace::Name:     return QStringLiteral( "LNAMES"   );
            case IndexSpace::Segment:  return QStringLiteral( "SEGDEF"   );
            case IndexSpace::Group:    return QStringLiteral( "GRPDEF"   );
            case IndexSpace::External: return QStringLiteral( "EXTDEF"   );
        }
        return QStringLiteral( "Unknown" );
    }

    std::optional<IndexRemapPlan> IndexRenumberer::PlanForRemove(
        Omf::OmfModule const& module,
        std::size_t const     removeRecordIndex
    ) {
        auto const recs { module.GetRecords( ) };
        if ( removeRecordIndex >= recs.size( ) ) {
            return std::nullopt;
        }
        auto const space { GetIndexSpaceForRecord( *recs[removeRecordIndex] ) };
        if ( !space.has_value( ) ) {
            return std::nullopt;
        }
        std::size_t const removedCount { GetEntryCountForRecord( *recs[removeRecordIndex] ) };
        if ( removedCount == 0u ) {
            return std::nullopt;
        }

        std::unordered_map<std::uint16_t, std::uint16_t> map;
        std::uint16_t oldIdx { 1u };
        std::uint16_t newIdx { 1u };
        for ( std::size_t r { }, limit { recs.size( ) }; r < limit; ++r ) {
            if ( GetIndexSpaceForRecord( *recs[r] ) != space ) {
                continue;
            }
            std::size_t const count { GetEntryCountForRecord( *recs[r] ) };
            for ( std::size_t i { }; i < count; ++i ) {
                if ( r == removeRecordIndex ) {
                    map[oldIdx] = 0u;
                } else {
                    map[oldIdx] = newIdx;
                    ++newIdx;
                }
                ++oldIdx;
            }
        }

        return FinalizePlan( module, *space, std::move( map ), removeRecordIndex );
    }

    std::optional<IndexRemapPlan> IndexRenumberer::PlanForInsert(
        Omf::OmfModule const& module,
        std::size_t const     insertRecordIndex,
        Omf::OmfRecord const& insertedRecord
    ) {
        auto const space { GetIndexSpaceForRecord( insertedRecord ) };
        if ( !space.has_value( ) ) {
            return std::nullopt;
        }
        std::size_t const insertedCount { GetEntryCountForRecord( insertedRecord ) };
        if ( insertedCount == 0u ) {
            return std::nullopt;
        }

        auto const recs { module.GetRecords( ) };
        std::unordered_map<std::uint16_t, std::uint16_t> map;
        std::uint16_t oldIdx { 1u };
        std::uint16_t newIdx { 1u };

        for ( std::size_t r { }, limit { recs.size( ) }; r <= limit; ++r ) {
            if ( r == insertRecordIndex ) {
                newIdx = static_cast<std::uint16_t>( newIdx + insertedCount );
            }
            if ( r < limit ) {
                if ( GetIndexSpaceForRecord( *recs[r] ) == space ) {
                    std::size_t const count { GetEntryCountForRecord( *recs[r] ) };
                    for ( std::size_t i { }; i < count; ++i ) {
                        map[oldIdx] = newIdx;
                        ++oldIdx;
                        ++newIdx;
                    }
                }
            }
        }

        return FinalizePlan( module, *space, std::move( map ) );
    }

    std::optional<IndexRemapPlan> IndexRenumberer::PlanForMove(
        Omf::OmfModule const& module,
        std::size_t const     fromIndex,
        std::size_t const     toIndex
    ) {
        auto const recs { module.GetRecords( ) };
        if ( ( fromIndex >= recs.size( ) ) || ( toIndex >= recs.size( ) ) || ( fromIndex == toIndex ) ) {
            return std::nullopt;
        }
        auto const space { GetIndexSpaceForRecord( *recs[fromIndex] ) };
        if ( !space.has_value( ) ) {
            return std::nullopt;
        }

        // Compute starting old 1-based index for every record in `space`
        std::vector<std::uint16_t> oldStartByRec( recs.size( ), 0u );
        std::uint16_t cursor { 1u };
        for ( std::size_t r { }, limit { recs.size( ) }; r < limit; ++r ) {
            if ( GetIndexSpaceForRecord( *recs[r] ) == space ) {
                oldStartByRec[r] = cursor;
                cursor = static_cast<std::uint16_t>( cursor + GetEntryCountForRecord( *recs[r] ) );
            }
        }

        // Build simulated record order after MoveRecord(fromIndex, toIndex)
        std::vector<std::size_t> newOrder( recs.size( ) );
        for ( std::size_t i { }, limit { recs.size( ) }; i < limit; ++i ) {
            newOrder[i] = i;
        }
        if ( fromIndex < toIndex ) {
            std::rotate(
                newOrder.begin( ) + static_cast<std::ptrdiff_t>( fromIndex      ),
                newOrder.begin( ) + static_cast<std::ptrdiff_t>( fromIndex + 1u ),
                newOrder.begin( ) + static_cast<std::ptrdiff_t>( toIndex   + 1u )
            );
        } else {
            std::rotate(
                newOrder.begin( ) + static_cast<std::ptrdiff_t>( toIndex        ),
                newOrder.begin( ) + static_cast<std::ptrdiff_t>( fromIndex      ),
                newOrder.begin( ) + static_cast<std::ptrdiff_t>( fromIndex + 1u )
            );
        }

        std::unordered_map<std::uint16_t, std::uint16_t> map;
        std::uint16_t newCursor { 1u };
        for ( std::size_t const origRecIdx : newOrder ) {
            if ( GetIndexSpaceForRecord( *recs[origRecIdx] ) == space ) {
                std::size_t const count    { GetEntryCountForRecord( *recs[origRecIdx] ) };
                std::uint16_t     oldStart { oldStartByRec[origRecIdx]                   };
                for ( std::size_t i { }; i < count; ++i ) {
                    map[static_cast<std::uint16_t>( oldStart + i )] = static_cast<std::uint16_t>( newCursor + i );
                }
                newCursor = static_cast<std::uint16_t>( newCursor + count );
            }
        }

        return FinalizePlan( module, *space, std::move( map ) );
    }

    void IndexRenumberer::ApplyPlan(
        OmfDocument&          document,
        int const             docIndex,
        int const             moduleIndex,
        IndexRemapPlan const& plan
    ) {
        if ( ( moduleIndex < 0 ) || ( static_cast<std::size_t>( moduleIndex ) >= document.GetFile( ).GetModules( ).size( ) ) ) {
            return;
        }
        auto const recs { document.GetFile( ).GetModules( )[static_cast<std::size_t>( moduleIndex )].GetRecords( ) };
        for ( std::size_t r { }, limit { recs.size( ) }; r < limit; ++r ) {
            auto cloned { recs[r]->Clone( ) };
            int upd { };
            int dng { };
            if ( ProcessRecord( *cloned, plan.space, plan.oldToNew, true, upd, dng ) ) {
                RecordLocation const loc { docIndex, moduleIndex, static_cast<int>( r ), false, false };
                document.GetUndoStack( ).Push(
                    std::make_unique<ModifyRecordCommand>(
                        &document,
                        loc,
                        std::move( cloned ),
                        QStringLiteral( "Renumber %1 references" ).arg( GetIndexSpaceName( plan.space ) )
                    )
                );
            }
        }
    }

} // namespace OmfExplorer

