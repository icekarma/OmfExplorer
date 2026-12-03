#include "TestOmfExplorerCore.h"

#include "core/OmfDocument.h"
#include "core/OmfTypes.h"
#include "core/OmfWorkspace.h"
#include "core/RecordSchema.h"
#include "core/WorkspaceSymbolIndex.h"
#include "core/WorkspaceTreeModel.h"

#include <omf/Omf.h>

#include <cstddef>
#include <cstdint>

#include <memory>
#include <string>
#include <vector>

#include <QTemporaryDir>
#include <QtTest>

namespace {

    Omf::OmfModule MakeProviderModule( ) {
        Omf::OmfModule mod;
        mod.AddRecord( std::make_unique<Omf::OmfHeaderRecord>( "PROVIDER.C", false ) );

        auto lnames { std::make_unique<Omf::OmfLnamesRecord>( false ) };
        lnames->AddName( "" );
        lnames->AddName( "_TEXT" );
        lnames->AddName( "CODE" );
        lnames->AddName( "DGROUP" );
        mod.AddRecord( std::move( lnames ) );

        auto segdef { std::make_unique<Omf::OmfSegdefRecord>( false ) };
        segdef->SetSegmentLength( 32u );
        segdef->SetSegmentNameIndex( Omf::NameIndex { 2u } );
        segdef->SetClassNameIndex( Omf::NameIndex { 3u } );
        mod.AddRecord( std::move( segdef ) );

        auto grpdef { std::make_unique<Omf::OmfGrpdefRecord>( Omf::NameIndex { 4u } ) };
        grpdef->AddComponent( Omf::OmfGrpdefRecord::Component { 0xFFu, Omf::SegmentIndex { 1u } } );
        mod.AddRecord( std::move( grpdef ) );

        auto pub { std::make_unique<Omf::OmfPubdefRecord>( Omf::RecordType::Pubdef ) };
        pub->SetBaseGroup( Omf::GroupIndex { 1u } );
        pub->SetBaseSegment( Omf::SegmentIndex { 1u } );
        pub->AddSymbol( Omf::OmfPubdefRecord::PublicSymbol { "_shared_func", 0x0000u, Omf::TypeIndex { 0u } } );
        pub->AddSymbol( Omf::OmfPubdefRecord::PublicSymbol { "?foo@@YAXXZ",  0x0010u, Omf::TypeIndex { 0u } } );
        mod.AddRecord( std::move( pub ) );

        auto lpub { std::make_unique<Omf::OmfPubdefRecord>( Omf::RecordType::Lpubdef ) };
        lpub->SetBaseSegment( Omf::SegmentIndex { 1u } );
        lpub->AddSymbol( Omf::OmfPubdefRecord::PublicSymbol { "_local_helper", 0x0018u, Omf::TypeIndex { 0u } } );
        mod.AddRecord( std::move( lpub ) );

        auto lidata { std::make_unique<Omf::OmfLidataRecord>( false ) };
        lidata->SetSegmentIndex( Omf::SegmentIndex { 1u } );
        lidata->SetDataOffset( 0u );
        Omf::OmfLidataRecord::IteratedDataBlock blk;
        blk.repeatCount = 4u;
        blk.content     = std::vector<std::byte> { std::byte { 0x90 }, std::byte { 0xCC } };
        lidata->SetBlocks( { blk } );
        mod.AddRecord( std::move( lidata ) );

        mod.AddRecord( std::make_unique<Omf::OmfModendRecord>( false ) );
        return mod;
    }

    Omf::OmfModule MakeConsumerModule( ) {
        Omf::OmfModule mod;
        mod.AddRecord( std::make_unique<Omf::OmfHeaderRecord>( "CONSUMER.C", false ) );

        auto lnames { std::make_unique<Omf::OmfLnamesRecord>( false ) };
        lnames->AddName( "" );
        lnames->AddName( "_TEXT" );
        lnames->AddName( "CODE" );
        mod.AddRecord( std::move( lnames ) );

        auto segdef { std::make_unique<Omf::OmfSegdefRecord>( false ) };
        segdef->SetSegmentLength( 16u );
        segdef->SetSegmentNameIndex( Omf::NameIndex { 2u } );
        segdef->SetClassNameIndex( Omf::NameIndex { 3u } );
        mod.AddRecord( std::move( segdef ) );

        auto ext { std::make_unique<Omf::OmfExtdefRecord>( Omf::RecordType::Extdef ) };
        ext->AddSymbol( Omf::OmfExtdefRecord::ExternalSymbol { "_shared_func",  Omf::TypeIndex { 0u } } );
        ext->AddSymbol( Omf::OmfExtdefRecord::ExternalSymbol { "_missing_ext",  Omf::TypeIndex { 0u } } );
        ext->AddSymbol( Omf::OmfExtdefRecord::ExternalSymbol { "_unused_ext",   Omf::TypeIndex { 0u } } );
        mod.AddRecord( std::move( ext ) );

        auto ledata { std::make_unique<Omf::OmfLedataRecord>(
            Omf::SegmentIndex { 1u },
            0u,
            std::vector<std::byte> { std::byte { 0xE8 }, std::byte { 0x00 }, std::byte { 0x00 }, std::byte { 0xE8 }, std::byte { 0x00 }, std::byte { 0x00 } },
            false
        ) };
        mod.AddRecord( std::move( ledata ) );

        auto fixupp { std::make_unique<Omf::OmfFixuppRecord>( false ) };
        Omf::OmfFixuppRecord::FixupSubrecord f1;
        f1.isSegmentRelative           = false;
        f1.location                    = Omf::FixupLocationType::Offset16;
        f1.dataRecordOffset            = 1u;
        f1.target.frameMethodOrThread  = static_cast<std::uint8_t>( Omf::FrameMethod::TargetSeg );
        f1.target.targetMethodOrThread = static_cast<std::uint8_t>( Omf::TargetMethod::ExternalNoDisp );
        f1.target.targetDatum          = 1u; // _shared_func
        fixupp->AddSubrecord( f1 );

        Omf::OmfFixuppRecord::FixupSubrecord f2;
        f2.isSegmentRelative           = false;
        f2.location                    = Omf::FixupLocationType::Offset16;
        f2.dataRecordOffset            = 4u;
        f2.target.frameMethodOrThread  = static_cast<std::uint8_t>( Omf::FrameMethod::TargetSeg );
        f2.target.targetMethodOrThread = static_cast<std::uint8_t>( Omf::TargetMethod::ExternalNoDisp );
        f2.target.targetDatum          = 2u; // _missing_ext
        fixupp->AddSubrecord( f2 );
        mod.AddRecord( std::move( fixupp ) );

        mod.AddRecord( std::make_unique<Omf::OmfModendRecord>( false ) );
        return mod;
    }

} // anonymous namespace

void TestOmfExplorerCore::TestWorkspaceOpenAndDedup( ) {
    QTemporaryDir tempDir;
    QVERIFY( tempDir.isValid( ) );

    Omf::OmfFile obj { Omf::OmfFile::CreateEmptyObj( "HELLO.OBJ" ) };
    QString const objPath { tempDir.filePath( QStringLiteral( "hello.obj" ) ) };
    obj.SaveToFile( objPath.toStdWString( ) );

    OmfExplorer::OmfWorkspace ws;
    QString err;
    int const idx1 { ws.OpenFile( objPath, &err ) };
    QVERIFY2( idx1 == 0, qPrintable( err ) );
    QCOMPARE( ws.GetDocumentCount( ), 1 );

    // Opening the same file again must return existing index without duplicating
    int const idx2 { ws.OpenFile( objPath, &err ) };
    QCOMPARE( idx2, 0 );
    QCOMPARE( ws.GetDocumentCount( ), 1 );

    QVERIFY( ws.CloseDocument( 0 ) );
    QCOMPARE( ws.GetDocumentCount( ), 0 );
}

void TestOmfExplorerCore::TestTreeModelFlatAndCategorized( ) {
    Omf::OmfFile lib { Omf::OmfFile::CreateEmptyLib( 32u, true ) };
    lib.AddModule( MakeProviderModule( ) );
    std::vector<std::byte> const bytes { lib.SerializeToMemory( ) };

    OmfExplorer::OmfWorkspace ws;
    ws.AddDocument( OmfExplorer::OmfDocument::FromOmfFile( QStringLiteral( "sample.lib" ), Omf::OmfFile::LoadFromMemory( bytes ), bytes ) );

    OmfExplorer::WorkspaceTreeModel model( &ws );
    QCOMPARE( model.rowCount( ), 1 );

    QModelIndex const docIdx { model.index( 0, 0 ) };
    // Leading MsLibHeader + 1 Module + Trailing MsLibEnd + MsLibDictionary = 4 children
    QCOMPARE( model.rowCount( docIdx ), 4 );

    QModelIndex const modIdx { model.FindIndexForModule( 0, 0 ) };
    QVERIFY( modIdx.isValid( ) );
    QCOMPARE( model.rowCount( modIdx ), 8 );

    // FindIndexForLocation must locate SEGDEF (#2 in module 0) in both Flat and Categorized modes
    OmfExplorer::RecordLocation const segLoc { 0, 0, 2, false, false };
    QModelIndex const flatSegIdx { model.FindIndexForLocation( segLoc ) };
    QVERIFY( flatSegIdx.isValid( ) );
    QVERIFY( flatSegIdx.data( Qt::DisplayRole ).toString( ).contains( QStringLiteral( "SEGDEF" ) ) );

    model.SetViewMode( OmfExplorer::TreeViewMode::Categorized );
    QModelIndex const catSegIdx { model.FindIndexForLocation( segLoc ) };
    QVERIFY( catSegIdx.isValid( ) );
    QVERIFY( catSegIdx.parent( ).isValid( ) );
    QCOMPARE( catSegIdx.parent( ).data( Qt::DisplayRole ).toString( ), QStringLiteral( "Segments" ) );
}

void TestOmfExplorerCore::TestSymbolCatalogCrossFileXRefs( ) {
    Omf::OmfFile providerFile;
    providerFile.AddModule( MakeProviderModule( ) );
    Omf::OmfFile consumerFile;
    consumerFile.AddModule( MakeConsumerModule( ) );

    OmfExplorer::OmfWorkspace ws;
    ws.AddDocument( OmfExplorer::OmfDocument::FromOmfFile( QStringLiteral( "provider.obj" ), std::move( providerFile ) ) );
    ws.AddDocument( OmfExplorer::OmfDocument::FromOmfFile( QStringLiteral( "consumer.obj" ), std::move( consumerFile ) ) );

    OmfExplorer::WorkspaceSymbolIndex index;
    OmfExplorer::SymbolIndexOptions   opts;
    index.Rebuild( ws, opts );

    // Defined: _shared_func, ?foo@@YAXXZ, _local_helper
    QCOMPARE( static_cast<int>( index.GetDefinedSymbols( ).size( ) ), 3 );
    // Unresolved: _missing_ext (only; _unused_ext is unreferenced by FIXUPP)
    QCOMPARE( static_cast<int>( index.GetUnresolvedExterns( ).size( ) ), 1 );
    QCOMPARE( index.GetUnresolvedExterns( )[0].rawName, std::string( "_missing_ext" ) );

    // Verify _shared_func has 1 cross-file reference from consumer.obj
    bool foundShared { false };
    for ( auto const& e : index.GetDefinedSymbols( ) ) {
        if ( e.rawName == "_shared_func" ) {
            foundShared = true;
            QCOMPARE( static_cast<int>( e.definitions.size( ) ), 1 );
            QCOMPARE( static_cast<int>( e.references.size( ) ),  1 );
            QCOMPARE( e.references[0].location.documentIndex,    1 );
        }
    }
    QVERIFY( foundShared );

    // Exclude locals removes _local_helper; showUnreferencedExterns adds _unused_ext
    opts.excludeLocals           = true;
    opts.showUnreferencedExterns = true;
    index.Rebuild( ws, opts );
    QCOMPARE( static_cast<int>( index.GetDefinedSymbols( ).size( ) ),    2 );
    QCOMPARE( static_cast<int>( index.GetUnresolvedExterns( ).size( ) ), 2 );
}

void TestOmfExplorerCore::TestRecordSchemaAndIteratedExpansion( ) {
    Omf::OmfFile lib { Omf::OmfFile::CreateEmptyLib( 32u, true ) };
    lib.AddModule( MakeProviderModule( ) );
    std::vector<std::byte> const bytes { lib.SerializeToMemory( ) };

    auto doc { OmfExplorer::OmfDocument::FromOmfFile( QStringLiteral( "provider.lib" ), Omf::OmfFile::LoadFromMemory( bytes ), bytes ) };
    OmfExplorer::DisplaySettings settings;

    // Decode SEGDEF (record 2 in module 0) and verify Segment Name links to LNAMES (record 1)
    OmfExplorer::RecordLocation const segLoc { 0, 0, 2, false, false };
    OmfExplorer::DecodedRecord const  segDec { OmfExplorer::RecordSchema::DecodeRecord( *doc, segLoc, settings ) };
    QVERIFY( segDec.title.contains( QStringLiteral( "SEGDEF" ) ) );

    bool foundNameLink { false };
    for ( auto const& field : segDec.fields ) {
        if ( field.name == QStringLiteral( "Segment Name" ) ) {
            QVERIFY( field.value.contains( QStringLiteral( "_TEXT" ) ) );
            QVERIFY( field.linkTarget.has_value( ) );
            QCOMPARE( field.linkTarget->recordIndex, 1 );
            foundNameLink = true;
        }
    }
    QVERIFY( foundNameLink );

    // Decode LIDATA (record 6) and verify ExpandIteratedBlocks yields 4 x {0x90, 0xCC} = 8 bytes
    auto const* lid { doc->GetRecordAt( OmfExplorer::RecordLocation { 0, 0, 6, false, false } )->As<Omf::OmfLidataRecord>( ) };
    QVERIFY( lid != nullptr );
    auto const exp { OmfExplorer::ExpandIteratedBlocks( lid->GetBlocks( ) ) };
    QVERIFY( !exp.truncated );
    QCOMPARE( static_cast<int>( exp.bytes.size( ) ), 8 );
    QCOMPARE( exp.bytes[0], std::byte { 0x90 } );
    QCOMPARE( exp.bytes[1], std::byte { 0xCC } );

    // Decode MS-DOS .LIB Hashed Dictionary and verify entries link back to module 0
    OmfExplorer::DecodedRecord const dictDec { OmfExplorer::RecordSchema::DecodeMsLibDictionary( *doc, 0, settings ) };
    QCOMPARE( static_cast<int>( dictDec.fields.size( ) ), 1 );
    QCOMPARE( static_cast<int>( dictDec.fields[0].children.size( ) ), 2 ); // _shared_func & ?foo@@YAXXZ
    QVERIFY( dictDec.fields[0].children[0].linkTarget.has_value( ) );
    QCOMPARE( dictDec.fields[0].children[0].linkTarget->moduleIndex, 0 );

    // Verify demangling + code page formatting
    QCOMPARE( OmfExplorer::FormatSymbolForDisplay( "?foo@@YAXXZ", settings ), QStringLiteral( "void __cdecl foo(void)" ) );
    QCOMPARE( OmfExplorer::DecodeToQString( "caf\x82", Omf::CodePage { Omf::CodePage::Kind::Cp437, 437u } ), QString::fromUtf8( "caf\xC3\xA9" ) );
}

QTEST_GUILESS_MAIN( TestOmfExplorerCore )
