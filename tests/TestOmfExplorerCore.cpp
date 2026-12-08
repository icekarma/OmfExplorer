#include "TestOmfExplorerCore.h"

#include "core/IndexRenumberer.h"
#include "core/IntegrityValidator.h"
#include "core/LibArchiveOps.h"
#include "core/OmfDocument.h"
#include "core/OmfTypes.h"
#include "core/OmfWorkspace.h"
#include "core/RecordFactory.h"
#include "core/RecordSchema.h"
#include "core/ReportExporter.h"
#include "core/SymbolRenamer.h"
#include "core/UndoCommands.h"
#include "core/WorkspaceSymbolIndex.h"
#include "core/WorkspaceTreeModel.h"
#include "diff/OmfDiffEngine.h"
#include "disasm/X86Disassembler.h"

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

    // Verify _shared_func has 1 cross-file reference from consumer.obj and segment "_TEXT"
    bool foundShared { false };
    for ( auto const& e : index.GetDefinedSymbols( ) ) {
        if ( e.rawName == "_shared_func" ) {
            foundShared = true;
            QCOMPARE( static_cast<int>( e.definitions.size( ) ), 1 );
            QCOMPARE( e.definitions[0].segmentLabel,             QStringLiteral( "_TEXT" ) );
            QCOMPARE( static_cast<int>( e.references.size( ) ),  1 );
            QCOMPARE( e.references[0].location.documentIndex,    1 );
        }
    }
    QVERIFY( foundShared );

    // Verify SymbolCatalogModel exposes Segment right after Kind
    OmfExplorer::SymbolCatalogModel defModel( OmfExplorer::SymbolCatalogModel::Mode::Defined );
    defModel.SetEntries( index.GetDefinedSymbols( ) );
    QCOMPARE( defModel.columnCount( ), 6 );
    QCOMPARE( defModel.headerData( OmfExplorer::SymbolCatalogModel::ColKind,      Qt::Horizontal ).toString( ), QStringLiteral( "Kind"       ) );
    QCOMPARE( defModel.headerData( OmfExplorer::SymbolCatalogModel::ColSegment,   Qt::Horizontal ).toString( ), QStringLiteral( "Segment"    ) );
    QCOMPARE( defModel.headerData( OmfExplorer::SymbolCatalogModel::ColDefinedIn, Qt::Horizontal ).toString( ), QStringLiteral( "Defined In" ) );
    QCOMPARE( static_cast<int>( OmfExplorer::SymbolCatalogModel::ColSegment ), static_cast<int>( OmfExplorer::SymbolCatalogModel::ColKind ) + 1 );
    bool foundSharedRow { false };
    for ( int row { }; row < defModel.rowCount( ); ++row ) {
        if ( defModel.data( defModel.index( row, OmfExplorer::SymbolCatalogModel::ColSymbol ) ).toString( ) == QStringLiteral( "_shared_func" ) ) {
            QCOMPARE( defModel.data( defModel.index( row, OmfExplorer::SymbolCatalogModel::ColSegment ) ).toString( ), QStringLiteral( "_TEXT" ) );
            foundSharedRow = true;
        }
    }
    QVERIFY( foundSharedRow );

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
    QCOMPARE( segDec.expandedTypeName, QStringLiteral( "Segment Definition Record" ) );
    QCOMPARE( OmfExplorer::GetRecordTypeExpandedName( Omf::RecordType::Pubdef ), std::string_view { "Public Names Definition Record" } );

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

    // Verify demangling, code page, 0x hex formatting, and Qt pluralized byte counts
    QCOMPARE( OmfExplorer::FormatSymbolForDisplay( "?foo@@YAXXZ", settings ), QStringLiteral( "void __cdecl foo(void)" ) );
    QCOMPARE( OmfExplorer::DecodeToQString( "caf\x82", Omf::CodePage { Omf::CodePage::Kind::Cp437, 437u } ), QString::fromUtf8( "caf\xC3\xA9" ) );
    QCOMPARE( OmfExplorer::FormatHex32( 0xFEDCBA98u ), QStringLiteral( "0xFEDCBA98" ) );
    QCOMPARE( OmfExplorer::FormatHex16( 0x00ABu ),     QStringLiteral( "0x00AB"     ) );
    QCOMPARE( OmfExplorer::FormatHex8(  0x0Cu   ),     QStringLiteral( "0x0C"       ) );
    QCOMPARE( OmfExplorer::FormatByteCount( 0u ),      QStringLiteral( "0 bytes"    ) );
    QCOMPARE( OmfExplorer::FormatByteCount( 1u ),      QStringLiteral( "1 byte"     ) );
    QCOMPARE( OmfExplorer::FormatByteCount( 7u ),      QStringLiteral( "7 bytes"    ) );
    QVERIFY( segDec.subtitle.contains( QStringLiteral( "Checksum 0x" ) ) );
    QVERIFY( !segDec.subtitle.contains( QStringLiteral( "0X" ) ) );
    QVERIFY( !segDec.subtitle.contains( QStringLiteral( "Chksum" ) ) );
}

void TestOmfExplorerCore::TestUndoRedoAndMacros( ) {
    Omf::OmfFile file;
    file.AddModule( MakeProviderModule( ) );
    std::vector<std::byte> const bytes { file.SerializeToMemory( ) };
    auto doc { OmfExplorer::OmfDocument::FromOmfFile( QStringLiteral( "undo.obj" ), Omf::OmfFile::LoadFromMemory( bytes ), bytes ) };

    QVERIFY( !doc->IsDirty( ) );
    auto& stack { doc->GetUndoStack( ) };
    QVERIFY( !stack.CanUndo( ) );
    QVERIFY( !stack.CanRedo( ) );

    // 1. ModifyRecordCommand
    OmfExplorer::RecordLocation const hdrLoc { 0, 0, 0, false, false };
    auto modHdr { doc->GetRecordAt( hdrLoc )->Clone( ) };
    modHdr->As<Omf::OmfHeaderRecord>( )->SetModuleName( "RENAMED.C" );
    stack.Push( std::make_unique<OmfExplorer::ModifyRecordCommand>( doc.get( ), hdrLoc, std::move( modHdr ), QStringLiteral( "Edit THEADR" ) ) );

    QVERIFY( doc->IsDirty( ) );
    QCOMPARE( doc->GetRecordAt( hdrLoc )->As<Omf::OmfHeaderRecord>( )->GetModuleName( ), std::string( "RENAMED.C" ) );

    // 2. InsertRecordCommand + MoveRecordCommand inside a macro
    std::size_t const origCount { doc->GetFile( ).GetModules( )[0].GetRecords( ).size( ) };
    stack.BeginMacro( QStringLiteral( "Insert & Move COMENT" ) );
    auto coment { std::make_unique<Omf::OmfComentRecord>( false, false, 0x00u, std::vector<std::byte> { std::byte { 'A' } } ) };
    stack.Push( std::make_unique<OmfExplorer::InsertRecordCommand>( doc.get( ), 0, 1, std::move( coment ), QStringLiteral( "Insert COMENT" ) ) );
    stack.Push( std::make_unique<OmfExplorer::MoveRecordCommand>( doc.get( ), 0, 1, 2, QStringLiteral( "Move COMENT" ) ) );
    stack.EndMacro( );

    QCOMPARE( doc->GetFile( ).GetModules( )[0].GetRecords( ).size( ), origCount + 1u );
    QCOMPARE( doc->GetFile( ).GetModules( )[0].GetRecords( )[2]->GetRecordType( ), Omf::RecordType::Coment );

    // 3. RemoveRecordCommand
    stack.Push( std::make_unique<OmfExplorer::RemoveRecordCommand>( doc.get( ), 0, 2, QStringLiteral( "Remove COMENT" ) ) );
    QCOMPARE( doc->GetFile( ).GetModules( )[0].GetRecords( ).size( ), origCount );

    // Undo Remove -> Undo Macro -> Undo Modify
    stack.Undo( );
    QCOMPARE( doc->GetFile( ).GetModules( )[0].GetRecords( ).size( ), origCount + 1u );
    QCOMPARE( doc->GetFile( ).GetModules( )[0].GetRecords( )[2]->GetRecordType( ), Omf::RecordType::Coment );

    stack.Undo( );
    QCOMPARE( doc->GetFile( ).GetModules( )[0].GetRecords( ).size( ), origCount );
    QCOMPARE( doc->GetFile( ).GetModules( )[0].GetRecords( )[1]->GetRecordType( ), Omf::RecordType::Lnames );

    stack.Undo( );
    QCOMPARE( doc->GetRecordAt( hdrLoc )->As<Omf::OmfHeaderRecord>( )->GetModuleName( ), std::string( "PROVIDER.C" ) );
    QVERIFY( stack.IsClean( ) );

    // Redo Modify + Macro
    stack.Redo( );
    QCOMPARE( doc->GetRecordAt( hdrLoc )->As<Omf::OmfHeaderRecord>( )->GetModuleName( ), std::string( "RENAMED.C" ) );
    stack.Redo( );
    QCOMPARE( doc->GetFile( ).GetModules( )[0].GetRecords( ).size( ), origCount + 1u );
    QCOMPARE( doc->GetFile( ).GetModules( )[0].GetRecords( )[2]->GetRecordType( ), Omf::RecordType::Coment );
}

void TestOmfExplorerCore::TestRecordFactoryAll41Types( ) {
    auto const& templates { OmfExplorer::RecordFactory::GetAllTemplates( ) };
    QVERIFY( templates.size( ) >= 40u );

    for ( auto const& tmpl : templates ) {
        auto rec16 { OmfExplorer::RecordFactory::CreateDefaultRecord( tmpl.opcode16 ) };
        QVERIFY2( rec16 != nullptr, qPrintable( tmpl.name ) );
        auto parsed16 { Omf::OmfFile::ParseRecord( tmpl.opcode16, rec16->GetRawPayload( ), rec16->ComputeChecksum( ), true, 0u ) };
        QVERIFY2( parsed16 != nullptr, qPrintable( tmpl.name ) );
        QCOMPARE( parsed16->GetRecordType( ), tmpl.opcode16 );

        if ( tmpl.supports32Bit ) {
            auto rec32 { OmfExplorer::RecordFactory::CreateDefaultRecord( tmpl.opcode32 ) };
            QVERIFY2( rec32 != nullptr, qPrintable( tmpl.name + QStringLiteral( "32" ) ) );
            auto parsed32 { Omf::OmfFile::ParseRecord( tmpl.opcode32, rec32->GetRawPayload( ), rec32->ComputeChecksum( ), true, 0u ) };
            QVERIFY2( parsed32 != nullptr, qPrintable( tmpl.name + QStringLiteral( "32" ) ) );
            QCOMPARE( parsed32->GetRecordType( ), tmpl.opcode32 );
        }
    }
}

void TestOmfExplorerCore::TestRecordSchemaEditingAndAttachedFixups( ) {
    Omf::OmfFile consumerFile;
    consumerFile.AddModule( MakeConsumerModule( ) );
    auto doc { OmfExplorer::OmfDocument::FromOmfFile( QStringLiteral( "consumer.obj" ), std::move( consumerFile ) ) };
    OmfExplorer::DisplaySettings settings;

    // 1. ApplyFieldEdit on THEADR module name (fields[1]; fields[0] is isLibraryHeader)
    OmfExplorer::RecordLocation const hdrLoc { 0, 0, 0, false, false };
    auto const decodedHdr { OmfExplorer::RecordSchema::DecodeRecord( *doc, hdrLoc, settings ) };
    QVERIFY( decodedHdr.fields.size( ) >= 2u );
    QCOMPARE( decodedHdr.fields[1].edit.fieldKey, QStringLiteral( "moduleName" ) );

    auto clonedHdr { doc->GetRecordAt( hdrLoc )->Clone( ) };
    QString err;
    QVERIFY2(
        OmfExplorer::RecordSchema::ApplyFieldEdit( *clonedHdr, decodedHdr.fields[1].edit, QStringLiteral( "NEWMOD.C" ), settings.codePage, &err ),
        qPrintable( err )
    );
    QCOMPARE( clonedHdr->As<Omf::OmfHeaderRecord>( )->GetModuleName( ), std::string( "NEWMOD.C" ) );

    // Unrepresentable Unicode character under CP437 must be rejected cleanly
    QString cpErr;
    QVERIFY( !OmfExplorer::RecordSchema::ApplyFieldEdit(
        *clonedHdr,
        decodedHdr.fields[1].edit,
        QString::fromUtf8( "\xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E" ), // Japanese kanji
        Omf::CodePage { Omf::CodePage::Kind::Cp437, 437u },
        &cpErr
    ) );
    QVERIFY( !cpErr.isEmpty( ) );

    // 2. Repeating list operations on LNAMES (record 1)
    OmfExplorer::RecordLocation const lnamesLoc { 0, 0, 1, false, false };
    auto clonedLnames { doc->GetRecordAt( lnamesLoc )->Clone( ) };
    QCOMPARE( static_cast<int>( clonedLnames->As<Omf::OmfLnamesRecord>( )->GetNames( ).size( ) ), 3 );
    QVERIFY( OmfExplorer::RecordSchema::AddListEntry( *clonedLnames, QStringLiteral( "names" ) ) );
    QCOMPARE( static_cast<int>( clonedLnames->As<Omf::OmfLnamesRecord>( )->GetNames( ).size( ) ), 4 );
    QVERIFY( OmfExplorer::RecordSchema::MoveListEntry( *clonedLnames, QStringLiteral( "names" ), 1, 2 ) );
    QCOMPARE( clonedLnames->As<Omf::OmfLnamesRecord>( )->GetNames( )[1], std::string( "CODE" ) );
    QCOMPARE( clonedLnames->As<Omf::OmfLnamesRecord>( )->GetNames( )[2], std::string( "_TEXT" ) );
    QVERIFY( OmfExplorer::RecordSchema::RemoveListEntry( *clonedLnames, QStringLiteral( "names" ), 3 ) );
    QCOMPARE( static_cast<int>( clonedLnames->As<Omf::OmfLnamesRecord>( )->GetNames( ).size( ) ), 3 );

    // 3. CollectAttachedFixups for LEDATA (record 4) -> followed by FIXUPP (record 5) with 2 fixup subrecords
    OmfExplorer::RecordLocation const ledataLoc { 0, 0, 4, false, false };
    auto const spans { OmfExplorer::RecordSchema::CollectAttachedFixups( *doc, ledataLoc, settings ) };
    QCOMPARE( static_cast<int>( spans.size( ) ), 2 );
    QCOMPARE( spans[0].byteOffset, std::size_t { 1u } );
    QCOMPARE( spans[0].byteLength, std::size_t { 2u } );
    QCOMPARE( spans[1].byteOffset, std::size_t { 4u } );
    QCOMPARE( spans[1].byteLength, std::size_t { 2u } );
    QCOMPARE( spans[0].fixuppLocation.recordIndex, 5 );
}

void TestOmfExplorerCore::TestIndexRenumbererRemoveInsertMove( ) {
    // Build a module with 2 SEGDEFs referenced by GRPDEF, PUBDEF, and LEDATA
    Omf::OmfModule mod;
    mod.AddRecord( std::make_unique<Omf::OmfHeaderRecord>( "REMAP.C", false ) );

    auto lnames { std::make_unique<Omf::OmfLnamesRecord>( false ) };
    lnames->AddName( "" );
    lnames->AddName( "_TEXT" );
    lnames->AddName( "_DATA" );
    lnames->AddName( "DGROUP" );
    mod.AddRecord( std::move( lnames ) ); // 1

    auto seg1 { std::make_unique<Omf::OmfSegdefRecord>( false ) };
    seg1->SetSegmentNameIndex( Omf::NameIndex { 2u } );
    seg1->SetSegmentLength( 16u );
    mod.AddRecord( std::move( seg1 ) ); // 2 -> SegmentIndex 1

    auto seg2 { std::make_unique<Omf::OmfSegdefRecord>( false ) };
    seg2->SetSegmentNameIndex( Omf::NameIndex { 3u } );
    seg2->SetSegmentLength( 32u );
    mod.AddRecord( std::move( seg2 ) ); // 3 -> SegmentIndex 2

    auto grp { std::make_unique<Omf::OmfGrpdefRecord>( Omf::NameIndex { 4u } ) };
    grp->AddComponent( Omf::OmfGrpdefRecord::Component { 0xFFu, Omf::SegmentIndex { 2u } } );
    mod.AddRecord( std::move( grp ) ); // 4

    auto led { std::make_unique<Omf::OmfLedataRecord>( Omf::SegmentIndex { 2u }, 0u, std::vector<std::byte> { std::byte { 0x42 } }, false ) };
    mod.AddRecord( std::move( led ) ); // 5

    mod.AddRecord( std::make_unique<Omf::OmfModendRecord>( false ) ); // 6

    Omf::OmfFile file;
    file.AddModule( std::move( mod ) );
    auto doc { OmfExplorer::OmfDocument::FromOmfFile( QStringLiteral( "remap.obj" ), std::move( file ) ) };

    // 1. Move SEGDEF #2 (record 3) before SEGDEF #1 (record 2): old Seg#2 becomes Seg#1
    auto const movePlan { OmfExplorer::IndexRenumberer::PlanForMove( doc->GetFile( ).GetModules( )[0], 3u, 2u ) };
    QVERIFY( movePlan.has_value( ) );
    QVERIFY( movePlan->HasAnyChanges( ) );
    QCOMPARE( movePlan->updatedRefCount, 2 ); // GRPDEF + LEDATA

    auto& stack { doc->GetUndoStack( ) };
    stack.BeginMacro( QStringLiteral( "Move SEGDEF + Renumber" ) );
    stack.Push( std::make_unique<OmfExplorer::MoveRecordCommand>( doc.get( ), 0, 3, 2, QStringLiteral( "Move SEGDEF" ) ) );
    OmfExplorer::IndexRenumberer::ApplyPlan( *doc, 0, 0, *movePlan );
    stack.EndMacro( );

    QCOMPARE( doc->GetFile( ).GetModules( )[0].GetRecords( )[4]->As<Omf::OmfGrpdefRecord>( )->GetComponents( )[0].segmentIndex.value, std::uint16_t { 1u } );
    QCOMPARE( doc->GetFile( ).GetModules( )[0].GetRecords( )[5]->As<Omf::OmfLedataRecord>( )->GetSegmentIndex( ).value, std::uint16_t { 1u } );

    // Undo restores Seg#2 cleanly
    stack.Undo( );
    QCOMPARE( doc->GetFile( ).GetModules( )[0].GetRecords( )[4]->As<Omf::OmfGrpdefRecord>( )->GetComponents( )[0].segmentIndex.value, std::uint16_t { 2u } );
    QCOMPARE( doc->GetFile( ).GetModules( )[0].GetRecords( )[5]->As<Omf::OmfLedataRecord>( )->GetSegmentIndex( ).value, std::uint16_t { 2u } );

    // 2. Insert a new SEGDEF at record 2 -> shifts old Seg#1 -> Seg#2, old Seg#2 -> Seg#3
    auto newSeg { std::make_unique<Omf::OmfSegdefRecord>( false ) };
    auto const insPlan { OmfExplorer::IndexRenumberer::PlanForInsert( doc->GetFile( ).GetModules( )[0], 2u, *newSeg ) };
    QVERIFY( insPlan.has_value( ) );
    QVERIFY( insPlan->HasAnyChanges( ) );

    stack.BeginMacro( QStringLiteral( "Insert SEGDEF + Renumber" ) );
    OmfExplorer::IndexRenumberer::ApplyPlan( *doc, 0, 0, *insPlan );
    stack.Push( std::make_unique<OmfExplorer::InsertRecordCommand>( doc.get( ), 0, 2, std::move( newSeg ), QStringLiteral( "Insert SEGDEF" ) ) );
    stack.EndMacro( );

    QCOMPARE( doc->GetFile( ).GetModules( )[0].GetRecords( )[6]->As<Omf::OmfLedataRecord>( )->GetSegmentIndex( ).value, std::uint16_t { 3u } );

    // 3. Remove the inserted SEGDEF at record 2 -> shifts Seg#3 back to Seg#2
    auto const remPlan { OmfExplorer::IndexRenumberer::PlanForRemove( doc->GetFile( ).GetModules( )[0], 2u ) };
    QVERIFY( remPlan.has_value( ) );
    QVERIFY( remPlan->HasAnyChanges( ) );

    stack.BeginMacro( QStringLiteral( "Remove SEGDEF + Renumber" ) );
    stack.Push( std::make_unique<OmfExplorer::RemoveRecordCommand>( doc.get( ), 0, 2, QStringLiteral( "Remove SEGDEF" ) ) );
    OmfExplorer::IndexRenumberer::ApplyPlan( *doc, 0, 0, *remPlan );
    stack.EndMacro( );

    QCOMPARE( doc->GetFile( ).GetModules( )[0].GetRecords( )[5]->As<Omf::OmfLedataRecord>( )->GetSegmentIndex( ).value, std::uint16_t { 2u } );
}

void TestOmfExplorerCore::TestIntegrityValidatorDiagnostics( ) {
    // Construct a deliberately broken module to trigger MOD001, MOD002, FIX001, IDX001, IDX002, ORD001
    Omf::OmfModule broken;
    // Missing THEADR/LHEADR -> MOD001
    // Orphaned FIXUPP with a FixupSubrecord (not preceded by LEDATA/LIDATA/COMDAT) -> FIX001
    auto orphanFixupp { std::make_unique<Omf::OmfFixuppRecord>( false ) };
    Omf::OmfFixuppRecord::FixupSubrecord orphanSub;
    orphanSub.location                    = Omf::FixupLocationType::Offset16;
    orphanSub.dataRecordOffset            = 0u;
    orphanSub.target.frameMethodOrThread  = static_cast<std::uint8_t>( Omf::FrameMethod::TargetSeg );
    orphanSub.target.targetMethodOrThread = static_cast<std::uint8_t>( Omf::TargetMethod::SegmentNoDisp );
    orphanSub.target.targetDatum          = 1u; // also forward-references SEGDEF #1 -> ORD001
    orphanFixupp->AddSubrecord( orphanSub );
    broken.AddRecord( std::move( orphanFixupp ) );
    // SEGDEF referencing NameIndex #99 (out of range) -> IDX001
    auto badSeg { std::make_unique<Omf::OmfSegdefRecord>( false ) };
    badSeg->SetSegmentNameIndex( Omf::NameIndex { 99u } );
    broken.AddRecord( std::move( badSeg ) );
    // LEDATA referencing SegmentIndex #5 (out of range) -> IDX002
    broken.AddRecord( std::make_unique<Omf::OmfLedataRecord>( Omf::SegmentIndex { 5u }, 0u, std::vector<std::byte> { std::byte { 0x90 } }, false ) );
    // Missing MODEND -> MOD002

    Omf::OmfFile file;
    file.AddModule( std::move( broken ) );
    auto doc { OmfExplorer::OmfDocument::FromOmfFile( QStringLiteral( "broken.obj" ), std::move( file ) ) };

    OmfExplorer::DisplaySettings settings;
    auto const diags { OmfExplorer::IntegrityValidator::ValidateDocument( *doc, 0, settings ) };

    auto hasCode = [&]( QString const& code ) -> bool {
        for ( auto const& d : diags ) {
            if ( d.code == code ) {
                return true;
            }
        }
        return false;
    };

    QVERIFY( hasCode( QStringLiteral( "MOD001" ) ) );
    QVERIFY( hasCode( QStringLiteral( "MOD002" ) ) );
    QVERIFY( hasCode( QStringLiteral( "FIX001" ) ) );
    QVERIFY( hasCode( QStringLiteral( "IDX001" ) ) );
    QVERIFY( hasCode( QStringLiteral( "IDX002" ) ) );
    QVERIFY( hasCode( QStringLiteral( "ORD001" ) ) );

    // Verify clean module produces 0 diagnostics
    Omf::OmfFile cleanFile;
    cleanFile.AddModule( MakeProviderModule( ) );
    std::vector<std::byte> const cleanBytes { cleanFile.SerializeToMemory( ) };
    auto cleanDoc { OmfExplorer::OmfDocument::FromOmfFile( QStringLiteral( "clean.obj" ), Omf::OmfFile::LoadFromMemory( cleanBytes ), cleanBytes ) };
    auto const cleanDiags { OmfExplorer::IntegrityValidator::ValidateDocument( *cleanDoc, 0, settings ) };
    QCOMPARE( static_cast<int>( cleanDiags.size( ) ), 0 );
}

void TestOmfExplorerCore::TestSaveRoundTripAndChecksumRepair( ) {
    QTemporaryDir tempDir;
    QVERIFY( tempDir.isValid( ) );

    // Create a .LIB with 1 module, corrupt one record's checksum byte in raw file, load with WarnCallback
    Omf::OmfFile lib { Omf::OmfFile::CreateEmptyLib( 32u, true ) };
    lib.AddModule( MakeProviderModule( ) );
    std::vector<std::byte> bytes { lib.SerializeToMemory( ) };

    // Corrupt THEADR checksum byte (THEADR starts at offset 32: [0x80][lenLo][lenHi][payload...][checksum])
    std::uint16_t const theadrLen {
        static_cast<std::uint16_t>(
            static_cast<std::uint8_t>( bytes[33] ) |
            ( static_cast<std::uint8_t>( bytes[34] ) << 8 )
        )
    };
    std::size_t const chksumPos { 32u + 3u + static_cast<std::size_t>( theadrLen ) - 1u };
    bytes[chksumPos] = static_cast<std::byte>( static_cast<std::uint8_t>( bytes[chksumPos] ) ^ 0x55u );

    QString const libPath { tempDir.filePath( QStringLiteral( "corrupt.lib" ) ) };
    {
        QFile f( libPath );
        QVERIFY( f.open( QIODevice::WriteOnly ) );
        QCOMPARE( f.write( reinterpret_cast<char const*>( bytes.data( ) ), static_cast<qint64>( bytes.size( ) ) ), static_cast<qint64>( bytes.size( ) ) );
    }

    auto doc { OmfExplorer::OmfDocument::LoadFromFile( libPath, Omf::ChecksumValidation::WarnCallback ) };
    QVERIFY( !doc->GetLoadChecksumWarnings( ).empty( ) );

    // IntegrityValidator must report CHK001
    OmfExplorer::DisplaySettings settings;
    auto const diagsBefore { OmfExplorer::IntegrityValidator::ValidateDocument( *doc, 0, settings ) };
    bool foundChk001 { false };
    for ( auto const& d : diagsBefore ) {
        if ( d.code == QStringLiteral( "CHK001" ) ) {
            foundChk001 = true;
            break;
        }
    }
    QVERIFY( foundChk001 );

    // Edit PUBDEF symbol name via UndoStack and save with ChecksumPolicy::RepairAll
    OmfExplorer::RecordLocation const pubLoc { 0, 0, 4, false, false };
    auto pubClone { doc->GetRecordAt( pubLoc )->Clone( ) };
    auto syms { pubClone->As<Omf::OmfPubdefRecord>( )->GetSymbols( ) };
    syms[0].name = "_renamed_export";
    pubClone->As<Omf::OmfPubdefRecord>( )->SetSymbols( std::move( syms ) );
    doc->GetUndoStack( ).Push( std::make_unique<OmfExplorer::ModifyRecordCommand>( doc.get( ), pubLoc, std::move( pubClone ), QStringLiteral( "Rename PUBDEF" ) ) );
    QVERIFY( doc->IsDirty( ) );

    QString const savedPath { tempDir.filePath( QStringLiteral( "repaired.lib" ) ) };
    doc->SaveToFile( savedPath, Omf::ChecksumPolicy::RepairAll );
    QVERIFY( !doc->IsDirty( ) );
    QVERIFY( doc->GetLoadChecksumWarnings( ).empty( ) );

    // Reloaded .LIB must have 0 diagnostics AND rebuilt hashed dictionary containing _renamed_export
    auto const diagsAfter { OmfExplorer::IntegrityValidator::ValidateDocument( *doc, 0, settings ) };
    QCOMPARE( static_cast<int>( diagsAfter.size( ) ), 0 );

    auto const lookup { Omf::OmfFile::LookupMsLibDictionary( doc->GetFile( ).GetTrailingLibraryDictionary( ), "_renamed_export" ) };
    QVERIFY( lookup.has_value( ) );
}

void TestOmfExplorerCore::TestLibArchiveOpsAndModuleUndo( ) {
    // 1. Filename sanitization & collision disambiguation (matching omfexplode)
    QCOMPARE( OmfExplorer::LibArchiveOps::SanitizeModuleStem( "C:\\PROJ\\SRC\\VIDEO\\VIDEO.C", 1u, false ), QStringLiteral( "video" ) );
    QCOMPARE( OmfExplorer::LibArchiveOps::SanitizeModuleStem( "src/mthread/MThread.ASM", 2u, true ), QStringLiteral( "MThread" ) );
    QCOMPARE( OmfExplorer::LibArchiveOps::SanitizeModuleStem( "C:\\SRC\\CON.C", 3u, false ), QStringLiteral( "con_" ) );
    QCOMPARE( OmfExplorer::LibArchiveOps::SanitizeModuleStem( "LPT1.ASM", 4u, false ), QStringLiteral( "lpt1_" ) );
    QCOMPARE( OmfExplorer::LibArchiveOps::SanitizeModuleStem( "", 5u, false ), QStringLiteral( "module_005" ) );

    QSet<QString> used;
    QCOMPARE( OmfExplorer::LibArchiveOps::DisambiguateObjFileName( QStringLiteral( "foo" ), used ), QStringLiteral( "foo.obj" ) );
    QCOMPARE( OmfExplorer::LibArchiveOps::DisambiguateObjFileName( QStringLiteral( "FOO" ), used ), QStringLiteral( "FOO_2.obj" ) );
    QCOMPARE( OmfExplorer::LibArchiveOps::DisambiguateObjFileName( QStringLiteral( "foo" ), used ), QStringLiteral( "foo_3.obj" ) );

    // 2. Undoable Insert / Move / Replace / Remove module commands on MS .LIB
    Omf::OmfFile lib { Omf::OmfFile::CreateEmptyLib( 32u, true ) };
    auto doc { OmfExplorer::OmfDocument::FromOmfFile( QStringLiteral( "archive.lib" ), std::move( lib ) ) };
    auto& stack { doc->GetUndoStack( ) };

    stack.Push( std::make_unique<OmfExplorer::InsertModuleCommand>( doc.get( ), 0, MakeProviderModule( ), QStringLiteral( "Insert Provider" ) ) );
    stack.Push( std::make_unique<OmfExplorer::InsertModuleCommand>( doc.get( ), 1, MakeConsumerModule( ), QStringLiteral( "Insert Consumer" ) ) );
    QCOMPARE( static_cast<int>( doc->GetFile( ).GetModules( ).size( ) ), 2 );
    QVERIFY( Omf::OmfFile::LookupMsLibDictionary( doc->GetFile( ).GetTrailingLibraryDictionary( ), "_shared_func" ).has_value( ) );

    // Move Consumer before Provider
    stack.Push( std::make_unique<OmfExplorer::MoveModuleCommand>( doc.get( ), 1, 0, QStringLiteral( "Move Module Up" ) ) );
    QCOMPARE( doc->GetFile( ).GetModules( )[0].GetModuleName( ).value_or( "" ), std::string_view { "CONSUMER.C" } );
    QCOMPARE( doc->GetFile( ).GetModules( )[1].GetModuleName( ).value_or( "" ), std::string_view { "PROVIDER.C" } );

    // Replace module 0 with a fresh empty obj module
    Omf::OmfFile replFile { Omf::OmfFile::CreateEmptyObj( "REPLACED.C" ) };
    stack.Push( std::make_unique<OmfExplorer::ReplaceModuleCommand>( doc.get( ), 0, replFile.GetModules( )[0].Clone( ), QStringLiteral( "Replace Module" ) ) );
    QCOMPARE( doc->GetFile( ).GetModules( )[0].GetModuleName( ).value_or( "" ), std::string_view { "REPLACED.C" } );

    // Remove module 1 (PROVIDER.C) -> dictionary no longer contains _shared_func
    stack.Push( std::make_unique<OmfExplorer::RemoveModuleCommand>( doc.get( ), 1, QStringLiteral( "Remove Provider" ) ) );
    QCOMPARE( static_cast<int>( doc->GetFile( ).GetModules( ).size( ) ), 1 );
    QVERIFY( !Omf::OmfFile::LookupMsLibDictionary( doc->GetFile( ).GetTrailingLibraryDictionary( ), "_shared_func" ).has_value( ) );

    // Undo Remove -> Undo Replace -> Undo Move
    stack.Undo( );
    QCOMPARE( static_cast<int>( doc->GetFile( ).GetModules( ).size( ) ), 2 );
    QVERIFY( Omf::OmfFile::LookupMsLibDictionary( doc->GetFile( ).GetTrailingLibraryDictionary( ), "_shared_func" ).has_value( ) );
    stack.Undo( );
    QCOMPARE( doc->GetFile( ).GetModules( )[0].GetModuleName( ).value_or( "" ), std::string_view { "CONSUMER.C" } );
    stack.Undo( );
    QCOMPARE( doc->GetFile( ).GetModules( )[0].GetModuleName( ).value_or( "" ), std::string_view { "PROVIDER.C" } );

    // 3. Extract single module & Explode entire archive to temp dir
    QTemporaryDir tempDir;
    QVERIFY( tempDir.isValid( ) );
    QString const singlePath { tempDir.filePath( QStringLiteral( "single.obj" ) ) };
    QString err;
    QVERIFY2( OmfExplorer::LibArchiveOps::ExtractModuleToFile( doc->GetFile( ).GetModules( )[0], singlePath, Omf::ChecksumPolicy::AlwaysCompute, &err ), qPrintable( err ) );

    auto reloadedMods { OmfExplorer::LibArchiveOps::LoadModulesFromFile( singlePath, Omf::ChecksumValidation::ThrowException, &err ) };
    QCOMPARE( static_cast<int>( reloadedMods.size( ) ), 1 );
    QCOMPARE( reloadedMods[0].GetModuleName( ).value_or( "" ), std::string_view { "PROVIDER.C" } );

    QString const explodeDir { tempDir.filePath( QStringLiteral( "exploded" ) ) };
    std::vector<QString> written;
    QVERIFY2( OmfExplorer::LibArchiveOps::ExplodeArchiveToDirectory( *doc, explodeDir, false, &written, &err ), qPrintable( err ) );
    QCOMPARE( static_cast<int>( written.size( ) ), 2 );
    QVERIFY( QFileInfo::exists( written[0] ) );
    QVERIFY( QFileInfo::exists( written[1] ) );
}

void TestOmfExplorerCore::TestSymbolRenamerCrossFileAndUndo( ) {
    Omf::OmfFile providerLib { Omf::OmfFile::CreateEmptyLib( 32u, true ) };
    providerLib.AddModule( MakeProviderModule( ) );
    providerLib.RebuildLibraryLayout( );

    Omf::OmfFile consumerObj;
    consumerObj.AddModule( MakeConsumerModule( ) );

    OmfExplorer::OmfWorkspace ws;
    ws.AddDocument( OmfExplorer::OmfDocument::FromOmfFile( QStringLiteral( "provider.lib" ), std::move( providerLib ) ) );
    ws.AddDocument( OmfExplorer::OmfDocument::FromOmfFile( QStringLiteral( "consumer.obj" ), std::move( consumerObj ) ) );

    Omf::CodePage const cp { Omf::CodePage::Kind::Cp437, 437u };

    // 1. Validation: reject unrepresentable Unicode & >255 bytes
    auto const badCpPlan { OmfExplorer::SymbolRenamer::PlanRename( ws, OmfExplorer::RenameScope::AllOpenFiles, 0, 0, "_shared_func", QString::fromUtf8( "\xE6\x97\xA5" ), cp ) };
    QVERIFY( !badCpPlan.IsValid( ) );
    auto const tooLongPlan { OmfExplorer::SymbolRenamer::PlanRename( ws, OmfExplorer::RenameScope::AllOpenFiles, 0, 0, "_shared_func", QString( 260, QLatin1Char( 'A' ) ), cp ) };
    QVERIFY( !tooLongPlan.IsValid( ) );

    // 2. Plan & apply cross-file rename of _shared_func -> _renamed_shared
    auto const plan { OmfExplorer::SymbolRenamer::PlanRename( ws, OmfExplorer::RenameScope::AllOpenFiles, 0, 0, "_shared_func", QStringLiteral( "_renamed_shared" ), cp ) };
    QVERIFY2( plan.IsValid( ), qPrintable( plan.validationError ) );
    QCOMPARE( static_cast<int>( plan.hits.size( ) ), 2 ); // PUBDEF in provider.lib + EXTDEF in consumer.obj
    QCOMPARE( plan.GetAffectedDocumentCount( ), 2 );
    QCOMPARE( plan.msLibFilesToRebuild.size( ), 1 );

    int const modRecs { OmfExplorer::SymbolRenamer::ApplyPlan( ws, plan ) };
    QCOMPARE( modRecs, 2 );

    // Verify both documents updated + provider.lib dictionary rebuilt
    QCOMPARE( ws.GetDocument( 0 )->GetFile( ).GetModules( )[0].GetRecords( )[4]->As<Omf::OmfPubdefRecord>( )->GetSymbols( )[0].name, std::string( "_renamed_shared" ) );
    QCOMPARE( ws.GetDocument( 1 )->GetFile( ).GetModules( )[0].GetRecords( )[3]->As<Omf::OmfExtdefRecord>( )->GetSymbols( )[0].name, std::string( "_renamed_shared" ) );
    QVERIFY( Omf::OmfFile::LookupMsLibDictionary( ws.GetDocument( 0 )->GetFile( ).GetTrailingLibraryDictionary( ), "_renamed_shared" ).has_value( ) );

    // Undo on each document restores original symbol names
    ws.GetDocument( 0 )->GetUndoStack( ).Undo( );
    ws.GetDocument( 1 )->GetUndoStack( ).Undo( );
    QCOMPARE( ws.GetDocument( 0 )->GetFile( ).GetModules( )[0].GetRecords( )[4]->As<Omf::OmfPubdefRecord>( )->GetSymbols( )[0].name, std::string( "_shared_func" ) );
    QCOMPARE( ws.GetDocument( 1 )->GetFile( ).GetModules( )[0].GetRecords( )[3]->As<Omf::OmfExtdefRecord>( )->GetSymbols( )[0].name, std::string( "_shared_func" ) );
}

void TestOmfExplorerCore::TestReportExporterDumpAndCatalog( ) {
    Omf::OmfFile providerFile;
    providerFile.AddModule( MakeProviderModule( ) );
    Omf::OmfFile consumerFile;
    consumerFile.AddModule( MakeConsumerModule( ) );

    OmfExplorer::OmfWorkspace ws;
    ws.AddDocument( OmfExplorer::OmfDocument::FromOmfFile( QStringLiteral( "provider.obj" ), std::move( providerFile ) ) );
    ws.AddDocument( OmfExplorer::OmfDocument::FromOmfFile( QStringLiteral( "consumer.obj" ), std::move( consumerFile ) ) );

    // 1. Export record dump with raw hex + LIDATA expansion
    OmfExplorer::DumpExportOptions dumpOpts;
    dumpOpts.verbose        = true;
    dumpOpts.includeRawHex  = true;
    dumpOpts.expandIterated = true;
    QString const dumpText { OmfExplorer::ReportExporter::ExportDocumentDump( *ws.GetDocument( 0 ), 0, dumpOpts ) };
    QVERIFY( dumpText.contains( QStringLiteral( "OMF Dump: provider.obj" ) ) );
    QVERIFY( dumpText.contains( QStringLiteral( "SEGDEF" ) ) );
    QVERIFY( dumpText.contains( QStringLiteral( "Expanded LIDATA (8 bytes):" ) ) );
    QVERIFY( dumpText.contains( QStringLiteral( "Checksum 0x" ) ) );
    QVERIFY( !dumpText.contains( QStringLiteral( "0X" ) ) );
    QVERIFY( !dumpText.contains( QStringLiteral( "Chksum" ) ) );
    QVERIFY( dumpText.contains( QStringLiteral( "90 CC 90 CC" ) ) );

    // 2. Export symbol catalog in PlainText, CSV, and Markdown
    OmfExplorer::CatalogExportOptions catOpts;
    catOpts.format = OmfExplorer::CatalogExportFormat::PlainText;
    QString const txt { OmfExplorer::ReportExporter::ExportSymbolCatalog( ws, catOpts ) };
    QVERIFY( txt.contains( QStringLiteral( "_shared_func" ) ) );
    QVERIFY( txt.contains( QStringLiteral( "_missing_ext" ) ) );

    catOpts.format = OmfExplorer::CatalogExportFormat::Csv;
    QString const csv { OmfExplorer::ReportExporter::ExportSymbolCatalog( ws, catOpts ) };
    QVERIFY( csv.startsWith( QStringLiteral( "Section,Symbol,RawName,Kind,DefinedIn,RefCount,ReferencedBy\n" ) ) );
    QVERIFY( csv.contains( QStringLiteral( "Defined,_shared_func" ) ) );
    QVERIFY( csv.contains( QStringLiteral( "Unresolved,_missing_ext" ) ) );

    catOpts.format = OmfExplorer::CatalogExportFormat::Markdown;
    QString const md { OmfExplorer::ReportExporter::ExportSymbolCatalog( ws, catOpts ) };
    QVERIFY( md.contains( QStringLiteral( "## Defined Symbols" ) ) );
    QVERIFY( md.contains( QStringLiteral( "## Unresolved Externals" ) ) );
    QVERIFY( md.contains( QStringLiteral( "| `_shared_func` |" ) ) );

    // 3. WriteTextToFile
    QTemporaryDir tempDir;
    QVERIFY( tempDir.isValid( ) );
    QString const outPath { tempDir.filePath( QStringLiteral( "catalog.md" ) ) };
    QString err;
    QVERIFY2( OmfExplorer::ReportExporter::WriteTextToFile( outPath, md, &err ), qPrintable( err ) );
    QFile f( outPath );
    QVERIFY( f.open( QIODevice::ReadOnly | QIODevice::Text ) );
    QCOMPARE( QString::fromUtf8( f.readAll( ) ), md );
}

void TestOmfExplorerCore::TestX86Disassembler16And32BitWithAnnotations( ) {
    // 1. 16-bit USE16 module with PUBDEF label, LINNUM line number, LEDATA code, and FIXUPP
    Omf::OmfModule mod16;
    mod16.AddRecord( std::make_unique<Omf::OmfHeaderRecord>( "CODE16.ASM", false ) );

    auto lnames16 { std::make_unique<Omf::OmfLnamesRecord>( false ) };
    lnames16->AddName( "" );
    lnames16->AddName( "_TEXT" );
    lnames16->AddName( "CODE" );
    mod16.AddRecord( std::move( lnames16 ) );

    auto seg16 { std::make_unique<Omf::OmfSegdefRecord>( false ) };
    seg16->SetSegmentNameIndex( Omf::NameIndex { 2u } );
    seg16->SetClassNameIndex( Omf::NameIndex { 3u } );
    seg16->SetSegmentLength( 4u );
    seg16->SetUse32( false );
    mod16.AddRecord( std::move( seg16 ) ); // record 2

    auto ext16 { std::make_unique<Omf::OmfExtdefRecord>( Omf::RecordType::Extdef ) };
    ext16->AddSymbol( Omf::OmfExtdefRecord::ExternalSymbol { "_printf", Omf::TypeIndex { 0u } } );
    mod16.AddRecord( std::move( ext16 ) ); // record 3

    auto pub16 { std::make_unique<Omf::OmfPubdefRecord>( Omf::RecordType::Pubdef ) };
    pub16->SetBaseSegment( Omf::SegmentIndex { 1u } );
    pub16->AddSymbol( Omf::OmfPubdefRecord::PublicSymbol { "_entry16", 0u, Omf::TypeIndex { 0u } } );
    mod16.AddRecord( std::move( pub16 ) ); // record 4

    auto lin16 { std::make_unique<Omf::OmfLinnumRecord>( false ) };
    lin16->SetBaseSegment( Omf::SegmentIndex { 1u } );
    lin16->AddEntry( Omf::OmfLinnumRecord::LineNumberEntry { 42u, 0u } );
    mod16.AddRecord( std::move( lin16 ) ); // record 5

    // 16-bit x86: E8 00 00 (call near rel16) + C3 (ret)
    mod16.AddRecord( std::make_unique<Omf::OmfLedataRecord>(
        Omf::SegmentIndex { 1u },
        0u,
        std::vector<std::byte> { std::byte { 0xE8 }, std::byte { 0x00 }, std::byte { 0x00 }, std::byte { 0xC3 } },
        false
    ) ); // record 6

    auto fix16 { std::make_unique<Omf::OmfFixuppRecord>( false ) };
    Omf::OmfFixuppRecord::FixupSubrecord fs;
    fs.isSegmentRelative           = false;
    fs.location                    = Omf::FixupLocationType::Offset16;
    fs.dataRecordOffset            = 1u;
    fs.target.frameMethodOrThread  = static_cast<std::uint8_t>( Omf::FrameMethod::TargetSeg );
    fs.target.targetMethodOrThread = static_cast<std::uint8_t>( Omf::TargetMethod::ExternalNoDisp );
    fs.target.targetDatum          = 1u; // _printf
    fix16->AddSubrecord( fs );
    mod16.AddRecord( std::move( fix16 ) ); // record 7

    mod16.AddRecord( std::make_unique<Omf::OmfModendRecord>( false ) );

    Omf::OmfFile file16;
    file16.AddModule( std::move( mod16 ) );
    auto doc16 { OmfExplorer::OmfDocument::FromOmfFile( QStringLiteral( "code16.obj" ), std::move( file16 ) ) };

    OmfExplorer::DisasmOptions opts;
    auto const res16 { OmfExplorer::X86Disassembler::Disassemble( *doc16, OmfExplorer::RecordLocation { 0, 0, 6, false, false }, opts ) };
    QVERIFY( !res16.resolved32Bit );
    QCOMPARE( static_cast<int>( res16.instructions.size( ) ), 2 );
    QVERIFY( res16.instructions[0].text.startsWith( QStringLiteral( "call" ), Qt::CaseInsensitive ) );
    QCOMPARE( res16.instructions[0].length, std::uint8_t { 3u } );
    QVERIFY( res16.instructions[0].labels.contains( QStringLiteral( "_entry16" ) ) );
    QCOMPARE( static_cast<int>( res16.instructions[0].lineNumbers.size( ) ), 1 );
    QCOMPARE( res16.instructions[0].lineNumbers[0], std::uint16_t { 42u } );
    QCOMPARE( static_cast<int>( res16.instructions[0].fixups.size( ) ), 1 );
    QVERIFY( res16.instructions[0].fixups[0].targetSummary.contains( QStringLiteral( "_printf" ) ) );
    QCOMPARE( res16.instructions[1].text.toLower( ), QStringLiteral( "ret" ) );

    QString const formatted { OmfExplorer::X86Disassembler::FormatAsText( res16, true, true ) };
    QVERIFY( formatted.contains( QStringLiteral( "; Line 42" ) ) );
    QVERIFY( formatted.contains( QStringLiteral( "_entry16:" ) ) );
    QVERIFY( formatted.contains( QStringLiteral( "_printf" ) ) );

    // 2. 32-bit USE32 module disassembled via SEGDEF (whole-segment mode)
    Omf::OmfModule mod32;
    mod32.AddRecord( std::make_unique<Omf::OmfHeaderRecord>( "CODE32.C", false ) );
    auto lnames32 { std::make_unique<Omf::OmfLnamesRecord>( false ) };
    lnames32->AddName( "" );
    lnames32->AddName( "FLAT_TEXT" );
    mod32.AddRecord( std::move( lnames32 ) );

    auto seg32 { std::make_unique<Omf::OmfSegdefRecord>( true ) };
    seg32->SetSegmentNameIndex( Omf::NameIndex { 2u } );
    seg32->SetSegmentLength( 8u );
    seg32->SetUse32( true );
    mod32.AddRecord( std::move( seg32 ) ); // record 2

    // 32-bit x86 prologue/epilogue: push ebp; mov ebp, esp; sub esp, 0x10; leave; ret
    mod32.AddRecord( std::make_unique<Omf::OmfLedataRecord>(
        Omf::SegmentIndex { 1u },
        0u,
        std::vector<std::byte> {
            std::byte { 0x55 },
            std::byte { 0x89 }, std::byte { 0xE5 },
            std::byte { 0x83 }, std::byte { 0xEC }, std::byte { 0x10 },
            std::byte { 0xC9 },
            std::byte { 0xC3 }
        },
        true
    ) );
    mod32.AddRecord( std::make_unique<Omf::OmfModendRecord>( true ) );

    Omf::OmfFile file32;
    file32.AddModule( std::move( mod32 ) );
    auto doc32 { OmfExplorer::OmfDocument::FromOmfFile( QStringLiteral( "code32.obj" ), std::move( file32 ) ) };

    opts.syntax = OmfExplorer::DisasmSyntax::Masm;
    auto const res32 { OmfExplorer::X86Disassembler::Disassemble( *doc32, OmfExplorer::RecordLocation { 0, 0, 2, false, false }, opts ) };
    QVERIFY( res32.resolved32Bit );
    QCOMPARE( static_cast<int>( res32.instructions.size( ) ), 5 );
    QCOMPARE( res32.instructions[0].text.toLower( ), QStringLiteral( "push ebp" ) );
    QCOMPARE( res32.instructions[1].text.toLower( ), QStringLiteral( "mov ebp, esp" ) );
    QCOMPARE( res32.instructions[4].text.toLower( ), QStringLiteral( "ret" ) );
}

void TestOmfExplorerCore::TestOmfDiffEngineOriginalAndTwoModules( ) {
    Omf::OmfFile origFile;
    origFile.AddModule( MakeProviderModule( ) );
    std::vector<std::byte> const origBytes { origFile.SerializeToMemory( ) };
    auto doc { OmfExplorer::OmfDocument::FromOmfFile( QStringLiteral( "diff.obj" ), Omf::OmfFile::LoadFromMemory( origBytes ), origBytes ) };

    OmfExplorer::DisplaySettings settings;

    // 1. Unmodified document must have 0 differences vs. original
    auto const cleanDiff { OmfExplorer::OmfDiffEngine::DiffAgainstOriginal( *doc, settings ) };
    QVERIFY( !cleanDiff.HasError( ) );
    QVERIFY( !cleanDiff.HasDifferences( ) );
    QCOMPARE( cleanDiff.unchangedCount, 8 );

    // 2. Modify PUBDEF (record 4) and insert a COMENT at record 1
    OmfExplorer::RecordLocation const pubLoc { 0, 0, 4, false, false };
    auto pubClone { doc->GetRecordAt( pubLoc )->Clone( ) };
    auto syms { pubClone->As<Omf::OmfPubdefRecord>( )->GetSymbols( ) };
    syms[0].name = "_diffed_func";
    pubClone->As<Omf::OmfPubdefRecord>( )->SetSymbols( std::move( syms ) );
    doc->GetUndoStack( ).Push( std::make_unique<OmfExplorer::ModifyRecordCommand>( doc.get( ), pubLoc, std::move( pubClone ), QStringLiteral( "Edit PUBDEF" ) ) );
    doc->GetUndoStack( ).Push( std::make_unique<OmfExplorer::InsertRecordCommand>(
        doc.get( ),
        0,
        1,
        std::make_unique<Omf::OmfComentRecord>( false, false, 0x00u, std::vector<std::byte> { std::byte { 'X' } } ),
        QStringLiteral( "Add COMENT" )
    ) );

    auto const editedDiff { OmfExplorer::OmfDiffEngine::DiffAgainstOriginal( *doc, settings ) };
    QVERIFY( !editedDiff.HasError( ) );
    QVERIFY( editedDiff.HasDifferences( ) );
    QCOMPARE( editedDiff.addedCount,    1 );
    QCOMPARE( editedDiff.modifiedCount, 1 );
    QCOMPARE( editedDiff.removedCount,  0 );

    // Verify field-level diff catches the renamed symbol inside the Modified PUBDEF row
    bool foundPubFieldDiff { false };
    for ( auto const& row : editedDiff.rows ) {
        if ( row.kind == OmfExplorer::DiffKind::Modified ) {
            QVERIFY( row.differingByteCount > 0u );
            auto const fieldDiffs { OmfExplorer::OmfDiffEngine::BuildFieldDiff( row.leftDecoded, row.rightDecoded ) };
            for ( auto const& fd : fieldDiffs ) {
                if ( ( fd.kind == OmfExplorer::DiffKind::Modified ) && fd.rightValue.contains( QStringLiteral( "_diffed_func" ) ) ) {
                    foundPubFieldDiff = true;
                }
            }
        }
    }
    QVERIFY( foundPubFieldDiff );

    // 3. Compare two distinct modules (Provider vs. Consumer)
    Omf::OmfFile twoModFile;
    twoModFile.AddModule( MakeProviderModule( ) );
    twoModFile.AddModule( MakeConsumerModule( ) );
    auto twoDoc { OmfExplorer::OmfDocument::FromOmfFile( QStringLiteral( "two.lib" ), std::move( twoModFile ) ) };
    auto const modDiff { OmfExplorer::OmfDiffEngine::DiffModules( *twoDoc, 0, *twoDoc, 1, settings ) };
    QVERIFY( !modDiff.HasError( ) );
    QVERIFY( modDiff.HasDifferences( ) );
}

QTEST_GUILESS_MAIN( TestOmfExplorerCore )
