#include "diff/OmfDiffEngine.h"

#include <cstddef>
#include <cstdint>

#include <algorithm>
#include <exception>
#include <map>
#include <span>
#include <utility>
#include <vector>

namespace OmfExplorer {

    namespace {

        struct RecordSnapshot {
            int                    index { -1 };
            Omf::RecordType        type  { Omf::RecordType::Theadr };
            QString                label;
            QString                summary;
            std::vector<std::byte> payload;
            DecodedRecord          decoded;
        };

        std::size_t CountDifferingBytes(
            std::span<std::byte const> const a,
            std::span<std::byte const> const b
        ) noexcept {
            std::size_t const minLen { std::min( a.size( ), b.size( ) ) };
            std::size_t const maxLen { std::max( a.size( ), b.size( ) ) };
            std::size_t       diffs  { maxLen - minLen };
            for ( std::size_t i { }; i < minLen; ++i ) {
                if ( a[i] != b[i] ) {
                    ++diffs;
                }
            }
            return diffs;
        }

        RecordSnapshot CaptureRecord(
            OmfDocument const&     doc,
            RecordLocation const&  loc,
            DisplaySettings const& settings
        ) {
            RecordSnapshot snap;
            snap.index = loc.recordIndex;
            Omf::OmfRecord const* const rec { doc.GetRecordAt( loc ) };
            if ( rec == nullptr ) {
                return snap;
            }
            snap.type = rec->GetRecordType( );
            std::string_view const sv { GetRecordTypeName( snap.type ) };
            snap.label = QStringLiteral( "[%1] %2" )
                .arg( loc.recordIndex )
                .arg( QString::fromLatin1( sv.data( ), static_cast<qsizetype>( sv.size( ) ) ) );

            auto const raw { rec->GetRawPayload( ) };
            snap.payload.assign( raw.begin( ), raw.end( ) );
            snap.decoded = RecordSchema::DecodeRecord( doc, loc, settings );
            snap.summary = FormatByteCount( snap.payload.size( ) );
            if ( !snap.decoded.fields.empty( ) && !snap.decoded.fields[0].value.isEmpty( ) ) {
                snap.summary = QStringLiteral( "%1 | %2" ).arg( snap.decoded.fields[0].value, snap.summary );
            }
            return snap;
        }

        // Aligns two record sequences by LCS on RecordType, then classifies paired rows as Unchanged vs. Modified.
        void AlignAndAppendSection(
            QString const&                    sectionName,
            std::vector<RecordSnapshot> const& leftList,
            std::vector<RecordSnapshot> const& rightList,
            OmfDiffResult&                    out
        ) {
            std::size_t const m { leftList.size( )  };
            std::size_t const n { rightList.size( ) };

            // Guard against huge quadratic DP tables (> 2000 x 2000); fall back to linear zip if gigantic
            if ( ( m * n ) > 4'000'000u ) {
                std::size_t const maxN { std::max( m, n ) };
                for ( std::size_t i { }; i < maxN; ++i ) {
                    RecordDiffRow row;
                    row.section = sectionName;
                    if ( ( i < m ) && ( i < n ) && ( leftList[i].type == rightList[i].type ) ) {
                        row.leftRecordIndex    = leftList[i].index;
                        row.rightRecordIndex   = rightList[i].index;
                        row.leftLabel          = leftList[i].label;
                        row.rightLabel         = rightList[i].label;
                        row.leftSummary        = leftList[i].summary;
                        row.rightSummary       = rightList[i].summary;
                        row.leftPayload        = leftList[i].payload;
                        row.rightPayload       = rightList[i].payload;
                        row.leftDecoded        = leftList[i].decoded;
                        row.rightDecoded       = rightList[i].decoded;
                        row.differingByteCount = CountDifferingBytes( row.leftPayload, row.rightPayload );
                        row.kind               = ( row.differingByteCount == 0u ) ? DiffKind::Unchanged : DiffKind::Modified;
                        if ( row.kind == DiffKind::Unchanged ) { ++out.unchangedCount; } else { ++out.modifiedCount; }
                        out.rows.push_back( std::move( row ) );
                    } else {
                        if ( i < m ) {
                            RecordDiffRow rem;
                            rem.section            = sectionName;
                            rem.kind               = DiffKind::Removed;
                            rem.leftRecordIndex    = leftList[i].index;
                            rem.leftLabel          = leftList[i].label;
                            rem.leftSummary        = leftList[i].summary;
                            rem.leftPayload        = leftList[i].payload;
                            rem.leftDecoded        = leftList[i].decoded;
                            rem.differingByteCount = rem.leftPayload.size( );
                            ++out.removedCount;
                            out.rows.push_back( std::move( rem ) );
                        }
                        if ( i < n ) {
                            RecordDiffRow add;
                            add.section            = sectionName;
                            add.kind               = DiffKind::Added;
                            add.rightRecordIndex   = rightList[i].index;
                            add.rightLabel         = rightList[i].label;
                            add.rightSummary       = rightList[i].summary;
                            add.rightPayload       = rightList[i].payload;
                            add.rightDecoded       = rightList[i].decoded;
                            add.differingByteCount = add.rightPayload.size( );
                            ++out.addedCount;
                            out.rows.push_back( std::move( add ) );
                        }
                    }
                }
                return;
            }

            // Weighted LCS: exact (type + payload) match gets score 3, same RecordType gets score 2
            std::vector<std::uint32_t> dp( ( m + 1u ) * ( n + 1u ), 0u );
            auto at = [&]( std::size_t const i, std::size_t const j ) -> std::uint32_t& {
                return dp[i * ( n + 1u ) + j];
            };

            for ( std::size_t i { m }; i-- > 0u; ) {
                for ( std::size_t j { n }; j-- > 0u; ) {
                    std::uint32_t best { std::max( at( i + 1u, j ), at( i, j + 1u ) ) };
                    if ( leftList[i].type == rightList[j].type ) {
                        std::uint32_t const weight { ( leftList[i].payload == rightList[j].payload ) ? 3u : 2u };
                        best = std::max( best, at( i + 1u, j + 1u ) + weight );
                    }
                    at( i, j ) = best;
                }
            }

            std::size_t i { 0u };
            std::size_t j { 0u };
            while ( ( i < m ) || ( j < n ) ) {
                if ( ( i < m ) && ( j < n ) && ( leftList[i].type == rightList[j].type ) ) {
                    std::uint32_t const weight { ( leftList[i].payload == rightList[j].payload ) ? 3u : 2u };
                    if ( at( i, j ) == ( at( i + 1u, j + 1u ) + weight ) ) {
                        RecordDiffRow row;
                        row.section            = sectionName;
                        row.leftRecordIndex    = leftList[i].index;
                        row.rightRecordIndex   = rightList[j].index;
                        row.leftLabel          = leftList[i].label;
                        row.rightLabel         = rightList[j].label;
                        row.leftSummary        = leftList[i].summary;
                        row.rightSummary       = rightList[j].summary;
                        row.leftPayload        = leftList[i].payload;
                        row.rightPayload       = rightList[j].payload;
                        row.leftDecoded        = leftList[i].decoded;
                        row.rightDecoded       = rightList[j].decoded;
                        row.differingByteCount = CountDifferingBytes( row.leftPayload, row.rightPayload );
                        row.kind               = ( row.differingByteCount == 0u ) ? DiffKind::Unchanged : DiffKind::Modified;
                        if ( row.kind == DiffKind::Unchanged ) { ++out.unchangedCount; } else { ++out.modifiedCount; }
                        out.rows.push_back( std::move( row ) );
                        ++i;
                        ++j;
                        continue;
                    }
                }
                if ( ( i < m ) && ( ( j == n ) || ( at( i + 1u, j ) >= at( i, j + 1u ) ) ) ) {
                    RecordDiffRow rem;
                    rem.section            = sectionName;
                    rem.kind               = DiffKind::Removed;
                    rem.leftRecordIndex    = leftList[i].index;
                    rem.leftLabel          = leftList[i].label;
                    rem.leftSummary        = leftList[i].summary;
                    rem.leftPayload        = leftList[i].payload;
                    rem.leftDecoded        = leftList[i].decoded;
                    rem.differingByteCount = rem.leftPayload.size( );
                    ++out.removedCount;
                    out.rows.push_back( std::move( rem ) );
                    ++i;
                } else {
                    RecordDiffRow add;
                    add.section            = sectionName;
                    add.kind               = DiffKind::Added;
                    add.rightRecordIndex   = rightList[j].index;
                    add.rightLabel         = rightList[j].label;
                    add.rightSummary       = rightList[j].summary;
                    add.rightPayload       = rightList[j].payload;
                    add.rightDecoded       = rightList[j].decoded;
                    add.differingByteCount = add.rightPayload.size( );
                    ++out.addedCount;
                    out.rows.push_back( std::move( add ) );
                    ++j;
                }
            }
        }

        std::vector<RecordSnapshot> CaptureModuleRecords(
            OmfDocument const&     doc,
            int const              modIdx,
            DisplaySettings const& settings
        ) {
            std::vector<RecordSnapshot> out;
            auto const& mods { doc.GetFile( ).GetModules( ) };
            if ( ( modIdx < 0 ) || ( static_cast<std::size_t>( modIdx ) >= mods.size( ) ) ) {
                return out;
            }
            auto const recs { mods[static_cast<std::size_t>( modIdx )].GetRecords( ) };
            out.reserve( recs.size( ) );
            for ( std::size_t r { }, limit { recs.size( ) }; r < limit; ++r ) {
                out.push_back( CaptureRecord( doc, RecordLocation { 0, modIdx, static_cast<int>( r ), false, false }, settings ) );
            }
            return out;
        }

        void FlattenDecodedFields(
            std::vector<DecodedField> const&          fields,
            QString const&                            prefix,
            std::vector<std::pair<QString, QString>>& out
        ) {
            for ( DecodedField const& f : fields ) {
                QString const seg {
                    ( f.edit.isListItem && ( f.edit.itemIndex >= 0 ) )
                        ? QStringLiteral( "[%1]" ).arg( f.edit.itemIndex )
                        : f.name
                };
                QString const path { prefix.isEmpty( ) ? seg : ( prefix + QStringLiteral( " / " ) + seg ) };
                QString       val  { f.value };
                if ( f.edit.isListItem && ( f.name != seg ) ) {
                    val = val.isEmpty( ) ? f.name : QStringLiteral( "%1 | %2" ).arg( f.name, val );
                }
                if ( !f.detail.isEmpty( ) ) {
                    val = val.isEmpty( ) ? f.detail : QStringLiteral( "%1 (%2)" ).arg( val, f.detail );
                }
                out.emplace_back( path, val );
                if ( !f.children.empty( ) ) {
                    FlattenDecodedFields( f.children, path, out );
                }
            }
        }

    } // anonymous namespace

    OmfDiffResult OmfDiffEngine::DiffAgainstOriginal(
        OmfDocument const&     document,
        DisplaySettings const& settings
    ) {
        OmfDiffResult res;
        res.leftTitle  = document.GetDisplayName( ) + QStringLiteral( " (Original On-Disk)" );
        res.rightTitle = document.GetDisplayName( ) + QStringLiteral( " (Current In-Memory)" );

        auto const origBytes { document.GetOriginalBytes( ) };
        if ( origBytes.empty( ) ) {
            res.errorMessage = QStringLiteral( "This document has no on-disk original snapshot to diff against (save the file first)." );
            return res;
        }

        try {
            Omf::OmfLoadOptions opts;
            opts.checksumValidation = Omf::ChecksumValidation::Ignore;
            Omf::OmfFile baselineFile { Omf::OmfFile::LoadFromMemory( origBytes, opts ) };
            std::vector<std::byte> copyBytes( origBytes.begin( ), origBytes.end( ) );
            auto baselineDoc { OmfDocument::FromOmfFile( res.leftTitle, std::move( baselineFile ), std::move( copyBytes ) ) };
            res = DiffDocuments( *baselineDoc, document, settings );
            res.leftTitle  = document.GetDisplayName( ) + QStringLiteral( " (Original On-Disk)" );
            res.rightTitle = document.GetDisplayName( ) + QStringLiteral( " (Current In-Memory)" );
            return res;
        } catch ( std::exception const& ex ) {
            res.errorMessage = QStringLiteral( "Failed to parse original snapshot: %1" ).arg( QString::fromUtf8( ex.what( ) ) );
            return res;
        }
    }

    OmfDiffResult OmfDiffEngine::DiffDocuments(
        OmfDocument const&     leftDoc,
        OmfDocument const&     rightDoc,
        DisplaySettings const& settings
    ) {
        OmfDiffResult out;
        out.leftTitle  = leftDoc.GetDisplayName( );
        out.rightTitle = rightDoc.GetDisplayName( );

        // 1. Leading records
        {
            std::vector<RecordSnapshot> lLead;
            std::vector<RecordSnapshot> rLead;
            auto const lSpan { leftDoc.GetFile( ).GetLeadingRecords( )  };
            auto const rSpan { rightDoc.GetFile( ).GetLeadingRecords( ) };
            for ( std::size_t i { }, lim { lSpan.size( ) }; i < lim; ++i ) {
                lLead.push_back( CaptureRecord( leftDoc, RecordLocation { 0, -1, static_cast<int>( i ), true, false }, settings ) );
            }
            for ( std::size_t i { }, lim { rSpan.size( ) }; i < lim; ++i ) {
                rLead.push_back( CaptureRecord( rightDoc, RecordLocation { 0, -1, static_cast<int>( i ), true, false }, settings ) );
            }
            if ( !lLead.empty( ) || !rLead.empty( ) ) {
                AlignAndAppendSection( QStringLiteral( "Leading Records" ), lLead, rLead, out );
            }
        }

        // 2. Modules (aligned by index)
        auto const& lMods    { leftDoc.GetFile( ).GetModules( )  };
        auto const& rMods    { rightDoc.GetFile( ).GetModules( ) };
        std::size_t const maxMods { std::max( lMods.size( ), rMods.size( ) ) };
        for ( std::size_t m { }; m < maxMods; ++m ) {
            QString const lName { ( m < lMods.size( ) ) ? ResolveModuleDisplayName( lMods[m], m, settings.codePage ) : QString { } };
            QString const rName { ( m < rMods.size( ) ) ? ResolveModuleDisplayName( rMods[m], m, settings.codePage ) : QString { } };
            QString const secName {
                ( !lName.isEmpty( ) && !rName.isEmpty( ) && ( lName != rName ) )
                    ? QStringLiteral( "Module #%1: %2 vs %3" ).arg( m ).arg( lName, rName )
                    : QStringLiteral( "Module #%1: %2" ).arg( m ).arg( !lName.isEmpty( ) ? lName : rName )
            };
            auto const lRecs { ( m < lMods.size( ) ) ? CaptureModuleRecords( leftDoc,  static_cast<int>( m ), settings ) : std::vector<RecordSnapshot> { } };
            auto const rRecs { ( m < rMods.size( ) ) ? CaptureModuleRecords( rightDoc, static_cast<int>( m ), settings ) : std::vector<RecordSnapshot> { } };
            AlignAndAppendSection( secName, lRecs, rRecs, out );
        }

        // 3. Trailing records
        {
            std::vector<RecordSnapshot> lTrail;
            std::vector<RecordSnapshot> rTrail;
            auto const lSpan { leftDoc.GetFile( ).GetTrailingRecords( )  };
            auto const rSpan { rightDoc.GetFile( ).GetTrailingRecords( ) };
            for ( std::size_t i { }, lim { lSpan.size( ) }; i < lim; ++i ) {
                lTrail.push_back( CaptureRecord( leftDoc, RecordLocation { 0, -1, static_cast<int>( i ), false, true }, settings ) );
            }
            for ( std::size_t i { }, lim { rSpan.size( ) }; i < lim; ++i ) {
                rTrail.push_back( CaptureRecord( rightDoc, RecordLocation { 0, -1, static_cast<int>( i ), false, true }, settings ) );
            }
            if ( !lTrail.empty( ) || !rTrail.empty( ) ) {
                AlignAndAppendSection( QStringLiteral( "Trailing Records" ), lTrail, rTrail, out );
            }
        }

        // 4. MS-DOS .LIB Hashed Dictionary (if present on either side)
        auto const lDict { leftDoc.GetFile( ).GetTrailingLibraryDictionary( )  };
        auto const rDict { rightDoc.GetFile( ).GetTrailingLibraryDictionary( ) };
        if ( !lDict.empty( ) || !rDict.empty( ) ) {
            RecordDiffRow row;
            row.section            = QStringLiteral( "MS-DOS .LIB Dictionary" );
            row.leftLabel          = lDict.empty( ) ? QString { } : QStringLiteral( "Hashed Dictionary" );
            row.rightLabel         = rDict.empty( ) ? QString { } : QStringLiteral( "Hashed Dictionary" );
            row.leftSummary        = lDict.empty( ) ? QString { } : FormatByteCount( lDict.size( ) );
            row.rightSummary       = rDict.empty( ) ? QString { } : FormatByteCount( rDict.size( ) );
            row.leftPayload.assign(  lDict.begin( ), lDict.end( ) );
            row.rightPayload.assign( rDict.begin( ), rDict.end( ) );
            if ( !lDict.empty( ) ) { row.leftDecoded  = RecordSchema::DecodeMsLibDictionary( leftDoc,  0, settings ); }
            if ( !rDict.empty( ) ) { row.rightDecoded = RecordSchema::DecodeMsLibDictionary( rightDoc, 0, settings ); }
            row.differingByteCount = CountDifferingBytes( lDict, rDict );
            if ( lDict.empty( ) ) {
                row.kind = DiffKind::Added;
                ++out.addedCount;
            } else if ( rDict.empty( ) ) {
                row.kind = DiffKind::Removed;
                ++out.removedCount;
            } else if ( row.differingByteCount == 0u ) {
                row.kind = DiffKind::Unchanged;
                ++out.unchangedCount;
            } else {
                row.kind = DiffKind::Modified;
                ++out.modifiedCount;
            }
            out.rows.push_back( std::move( row ) );
        }

        return out;
    }

    OmfDiffResult OmfDiffEngine::DiffModules(
        OmfDocument const&     leftDoc,
        int const              leftModuleIndex,
        OmfDocument const&     rightDoc,
        int const              rightModuleIndex,
        DisplaySettings const& settings
    ) {
        OmfDiffResult out;
        auto const& lMods { leftDoc.GetFile( ).GetModules( )  };
        auto const& rMods { rightDoc.GetFile( ).GetModules( ) };

        if ( ( leftModuleIndex < 0 ) || ( static_cast<std::size_t>( leftModuleIndex ) >= lMods.size( ) ) ||
             ( rightModuleIndex < 0 ) || ( static_cast<std::size_t>( rightModuleIndex ) >= rMods.size( ) ) )
        {
            out.errorMessage = QStringLiteral( "Selected module index is out of range." );
            return out;
        }

        QString const lModName { ResolveModuleDisplayName( lMods[static_cast<std::size_t>( leftModuleIndex )],  static_cast<std::size_t>( leftModuleIndex ),  settings.codePage ) };
        QString const rModName { ResolveModuleDisplayName( rMods[static_cast<std::size_t>( rightModuleIndex )], static_cast<std::size_t>( rightModuleIndex ), settings.codePage ) };
        out.leftTitle  = QStringLiteral( "%1 :: %2" ).arg( leftDoc.GetDisplayName( ),  lModName );
        out.rightTitle = QStringLiteral( "%1 :: %2" ).arg( rightDoc.GetDisplayName( ), rModName );

        auto const lRecs { CaptureModuleRecords( leftDoc,  leftModuleIndex,  settings ) };
        auto const rRecs { CaptureModuleRecords( rightDoc, rightModuleIndex, settings ) };
        AlignAndAppendSection( QStringLiteral( "%1 vs %2" ).arg( lModName, rModName ), lRecs, rRecs, out );
        return out;
    }

    std::vector<FieldDiffRow> OmfDiffEngine::BuildFieldDiff(
        DecodedRecord const& leftDecoded,
        DecodedRecord const& rightDecoded
    ) {
        std::vector<std::pair<QString, QString>> leftFlat;
        std::vector<std::pair<QString, QString>> rightFlat;
        FlattenDecodedFields( leftDecoded.fields,  { }, leftFlat  );
        FlattenDecodedFields( rightDecoded.fields, { }, rightFlat );

        std::map<QString, QString> rightMap;
        for ( auto const& [k, v] : rightFlat ) {
            rightMap[k] = v;
        }

        std::vector<FieldDiffRow> rows;
        std::map<QString, bool>   seen;
        for ( auto const& [k, lVal] : leftFlat ) {
            seen[k] = true;
            auto const it { rightMap.find( k ) };
            if ( it == rightMap.end( ) ) {
                rows.push_back( FieldDiffRow { DiffKind::Removed, k, lVal, QString { } } );
            } else if ( lVal == it->second ) {
                rows.push_back( FieldDiffRow { DiffKind::Unchanged, k, lVal, it->second } );
            } else {
                rows.push_back( FieldDiffRow { DiffKind::Modified, k, lVal, it->second } );
            }
        }
        for ( auto const& [k, rVal] : rightFlat ) {
            if ( !seen.contains( k ) ) {
                rows.push_back( FieldDiffRow { DiffKind::Added, k, QString { }, rVal } );
            }
        }
        return rows;
    }

} // namespace OmfExplorer

