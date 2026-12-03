#pragma once

#include "core/OmfTypes.h"
#include "core/OmfWorkspace.h"
#include "core/WorkspaceTreeModel.h"

#include <QMainWindow>
#include <QStringList>

class QAction;
class QComboBox;
class QDockWidget;
class QLabel;
class QLineEdit;
class QMenu;
class QSortFilterProxyModel;
class QTreeView;

namespace OmfExplorer {

    class HexDockWidget;
    class RecordInspectorWidget;
    class SymbolCatalogWidget;

    //=========================================================================
    // MainWindow - Dockable OMF Explorer IDE window
    //=========================================================================

    class MainWindow final:
        public QMainWindow
    {

        Q_OBJECT

    public:

        explicit MainWindow( QWidget* const parent = nullptr );
        ~MainWindow( ) override;

        void OpenFiles( QStringList const& filePaths );

    protected:

        void closeEvent( QCloseEvent* const event ) override;
        void dragEnterEvent( QDragEnterEvent* const event ) override;
        void dropEvent( QDropEvent* const event ) override;

    private:

        void _SetupMenusAndToolbar( );
        void _SetupDocks( );
        void _RestoreSettings( );
        void _SaveSettings( ) const;
        void _ResetDockLayout( );
        void _RebuildRecentFilesMenu( );
        void _AddRecentFile( QString const& filePath );
        void _UpdateStatusBar( );

        void _OnOpenFileDialog( );
        void _OnCloseCurrentDocument( );
        void _OnTreeSelectionChanged( );
        void _OnTreeContextMenu( QPoint const& pos );
        void _OnNavigateToLocation( RecordLocation const& loc );
        void _OnDisplaySettingsChanged( );
        void _OnAboutDialog( );

        OmfWorkspace*          _workspace        { nullptr };
        WorkspaceTreeModel*    _treeModel        { nullptr };
        QSortFilterProxyModel* _treeProxy        { nullptr };

        QDockWidget*           _explorerDock     { nullptr };
        QDockWidget*           _hexDock          { nullptr };
        QDockWidget*           _catalogDock      { nullptr };

        QTreeView*             _treeView         { nullptr };
        QLineEdit*             _treeFilterEdit   { nullptr };
        RecordInspectorWidget* _inspector        { nullptr };
        HexDockWidget*         _hexWidget        { nullptr };
        SymbolCatalogWidget*   _catalogWidget    { nullptr };

        QComboBox*             _codePageCombo    { nullptr };
        QComboBox*             _demangleCombo    { nullptr };
        QAction*               _flatModeAct      { nullptr };
        QAction*               _groupedModeAct   { nullptr };
        QAction*               _hexOffsetsAct    { nullptr };
        QAction*               _demRetTypeAct    { nullptr };
        QAction*               _demCallConvAct   { nullptr };
        QAction*               _demAccessAct     { nullptr };
        QAction*               _demMemModelAct   { nullptr };
        QMenu*                 _recentFilesMenu  { nullptr };
        QLabel*                _statusSummary    { nullptr };

        QStringList            _recentFiles;
        int                    _activeDocIndex   { -1 };

        static constexpr int kMaxRecentFiles { 10 };

    };

} // namespace OmfExplorer

