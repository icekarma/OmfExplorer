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

};

