#pragma once

#include "core/IndexRenumberer.h"
#include "core/OmfTypes.h"
#include "core/OmfWorkspace.h"
#include "core/WorkspaceTreeModel.h"

#include <optional>
#include <string_view>

#include <QByteArray>
#include <QMainWindow>
#include <QStringList>

class QAction;
class QActionGroup;
class QComboBox;
class QDockWidget;
class QLabel;
class QLineEdit;
class QMenu;
class QSortFilterProxyModel;
class QTreeView;

namespace OmfExplorer {

    class DiagnosticsWidget;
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

        enum class RenumberDecision:
            std::uint8_t
        {
            AutoRenumber,
            LeaveRaw,
            Cancel
        };

        void _SetupMenusAndToolbar( );
        void _SetupDocks( );
        void _RestoreSettings( );
        void _SaveSettings( ) const;
        void _ResetDockLayout( );
        void _RebuildRecentFilesMenu( );
        void _AddRecentFile( QString const& filePath );
        void _UpdateStatusBar( );
        void _UpdateWindowTitle( );
        void _UpdateActionStates( );

        bool             _ConfirmSaveBeforeClose( int const docIndex );
        bool             _SaveDocument( int const docIndex, bool const forceSaveAs );
        RenumberDecision _AskIndexRenumbering( IndexRemapPlan const& plan );
        RecordLocation   _GetSelectedRecordLocation( ) const;
        bool             _ResolveTargetModule( int& outDocIndex, int& outModuleIndex, RecordLocation& outSelectedLoc ) const;

        void _OnNewObjDialog( );
        void _OnNewLibDialog( );
        void _OnOpenFileDialog( );
        void _OnSaveActiveDocument( );
        void _OnSaveActiveDocumentAs( );
        void _OnSaveAllDocuments( );
        void _OnExportDumpDialog( );
        void _OnExportCatalogDialog( );
        void _OnCloseCurrentDocument( );
        void _OnCloseAllDocuments( );

        void _OnUndo( );
        void _OnRedo( );
        void _OnAddRecord( );
        void _OnDuplicateRecord( );
        void _OnDeleteRecord( );
        void _OnMoveRecord( int const delta );

        void _OnImportModules( );
        void _OnReplaceModule( );
        void _OnRemoveModule( );
        void _OnMoveModule( int const delta );
        void _OnExtractModule( );
        void _OnExplodeArchive( );

        void _OnRenameSymbol( QByteArray const& initialRawName = { } );
        void _OnDiffAgainstOriginal( );
        void _OnCompareFilesOrModules( );
        void _OnRepairAllChecksums( );

        void _OnTreeSelectionChanged( );
        void _OnTreeContextMenu( QPoint const& pos );
        void _OnNavigateToLocation( RecordLocation const& loc );
        void _OnNavigateToModule( int const docIndex, int const moduleIndex );
        void _OnRecordModified( RecordLocation const& loc );
        void _OnDisplaySettingsChanged( );
        void _OnAboutDialog( );

        OmfWorkspace*          _workspace        { nullptr };
        WorkspaceTreeModel*    _treeModel        { nullptr };
        QSortFilterProxyModel* _treeProxy        { nullptr };

        QDockWidget*           _explorerDock     { nullptr };
        QDockWidget*           _hexDock          { nullptr };
        QDockWidget*           _diagnosticsDock  { nullptr };
        QDockWidget*           _catalogDock      { nullptr };

        QTreeView*             _treeView         { nullptr };
        QLineEdit*             _treeFilterEdit   { nullptr };
        RecordInspectorWidget* _inspector        { nullptr };
        HexDockWidget*         _hexWidget        { nullptr };
        DiagnosticsWidget*     _diagnosticsWidget { nullptr };
        SymbolCatalogWidget*   _catalogWidget    { nullptr };

        QComboBox*             _codePageCombo    { nullptr };
        QComboBox*             _demangleCombo    { nullptr };
        QAction*               _saveAct          { nullptr };
        QAction*               _saveAsAct        { nullptr };
        QAction*               _saveAllAct       { nullptr };
        QAction*               _exportDumpAct    { nullptr };
        QAction*               _exportCatalogAct { nullptr };
        QAction*               _undoAct          { nullptr };
        QAction*               _redoAct          { nullptr };
        QAction*               _addRecordAct     { nullptr };
        QAction*               _dupRecordAct     { nullptr };
        QAction*               _delRecordAct     { nullptr };
        QAction*               _moveUpAct        { nullptr };
        QAction*               _moveDownAct      { nullptr };
        QAction*               _importModAct     { nullptr };
        QAction*               _replaceModAct    { nullptr };
        QAction*               _removeModAct     { nullptr };
        QAction*               _moveModUpAct     { nullptr };
        QAction*               _moveModDownAct   { nullptr };
        QAction*               _extractModAct    { nullptr };
        QAction*               _explodeLibAct    { nullptr };
        QAction*               _renameSymAct     { nullptr };
        QAction*               _diffOrigAct      { nullptr };
        QAction*               _compareFilesAct  { nullptr };
        QAction*               _repairChksumAct  { nullptr };
        QAction*               _flatModeAct      { nullptr };
        QAction*               _groupedModeAct   { nullptr };
        QAction*               _hexOffsetsAct    { nullptr };
        QAction*               _demRetTypeAct    { nullptr };
        QAction*               _demCallConvAct   { nullptr };
        QAction*               _demAccessAct     { nullptr };
        QAction*               _demMemModelAct   { nullptr };
        QActionGroup*          _savePolicyGroup  { nullptr };
        QMenu*                 _recentFilesMenu  { nullptr };
        QLabel*                _statusSummary    { nullptr };

        QStringList            _recentFiles;
        int                    _activeDocIndex   { -1 };
        std::optional<bool>    _sessionAutoRenumber;

        static constexpr int kMaxRecentFiles { 10 };

    };

} // namespace OmfExplorer
