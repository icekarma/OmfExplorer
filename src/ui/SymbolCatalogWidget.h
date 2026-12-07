#pragma once

#include "core/OmfTypes.h"
#include "core/OmfWorkspace.h"
#include "core/WorkspaceSymbolIndex.h"

#include <QByteArray>
#include <QWidget>

class QCheckBox;
class QLabel;
class QLineEdit;
class QSortFilterProxyModel;
class QTabWidget;
class QTableView;

namespace OmfExplorer {

    //=========================================================================
    // SymbolCatalogWidget - Workspace-wide Defined & Unresolved Symbols dock
    //=========================================================================

    class SymbolCatalogWidget final:
        public QWidget
    {

        Q_OBJECT

    public:

        explicit SymbolCatalogWidget( OmfWorkspace* const workspace, QWidget* const parent = nullptr );

        void RebuildCatalog( );

    signals:

        void NavigateToLocation( RecordLocation location );
        void RequestRenameSymbol( QByteArray rawName );

    private:

        void _OnDefinedActivated( QModelIndex const& proxyIndex );
        void _OnUnresolvedActivated( QModelIndex const& proxyIndex );
        void _OnTableContextMenu( QTableView* const view, QSortFilterProxyModel* const proxy, SymbolCatalogModel* const model, QPoint const& pos );

        OmfWorkspace*          _workspace              { nullptr };
        WorkspaceSymbolIndex   _symbolIndex;
        SymbolIndexOptions     _options;

        QLineEdit*             _filterEdit             { nullptr };
        QCheckBox*             _excludeLocalsCheck     { nullptr };
        QCheckBox*             _showUnrefExternsCheck  { nullptr };
        QLabel*                _summaryLabel           { nullptr };
        QTabWidget*            _tabs                   { nullptr };

        SymbolCatalogModel*    _definedModel           { nullptr };
        SymbolCatalogModel*    _unresolvedModel        { nullptr };
        QSortFilterProxyModel* _definedProxy           { nullptr };
        QSortFilterProxyModel* _unresolvedProxy        { nullptr };
        QTableView*            _definedView            { nullptr };
        QTableView*            _unresolvedView         { nullptr };

    };

} // namespace OmfExplorer
