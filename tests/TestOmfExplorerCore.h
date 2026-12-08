#pragma once

#include <QObject>

class TestOmfExplorerCore final:
    public QObject
{

    Q_OBJECT

private slots:

    void TestWorkspaceOpenAndDedup( );
    void TestTreeModelFlatAndCategorized( );
    void TestSymbolCatalogCrossFileXRefs( );
    void TestRecordSchemaAndIteratedExpansion( );

    // Milestone 2 tests
    void TestUndoRedoAndMacros( );
    void TestRecordFactoryAll41Types( );
    void TestRecordSchemaEditingAndAttachedFixups( );
    void TestIndexRenumbererRemoveInsertMove( );
    void TestIntegrityValidatorDiagnostics( );
    void TestSaveRoundTripAndChecksumRepair( );

    // Milestone 3 tests
    void TestLibArchiveOpsAndModuleUndo( );
    void TestSymbolRenamerCrossFileAndUndo( );
    void TestReportExporterDumpAndCatalog( );

    // Milestone 4 tests
    void TestX86Disassembler16And32BitWithAnnotations( );
    void TestOmfDiffEngineOriginalAndTwoModules( );

};
