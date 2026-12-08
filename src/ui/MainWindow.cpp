#include "ui/MainWindow.h"

#include "core/LibArchiveOps.h"
#include "core/RecordFactory.h"
#include "core/RecordSchema.h"
#include "core/SymbolRenamer.h"
#include "core/UndoCommands.h"
#include "ui/AddRecordDialog.h"
#include "ui/DiagnosticsWidget.h"
#include "ui/DiffDialog.h"
#include "ui/ExportDialogs.h"
#include "ui/HexViewWidget.h"
#include "ui/NewLibDialog.h"
#include "ui/RecordInspectorWidget.h"
#include "ui/SymbolCatalogWidget.h"
#include "ui/SymbolRenameDialog.h"

#include <algorithm>
#include <exception>

#include <QAction>
#include <QActionGroup>
#include <QCheckBox>
#include <QCloseEvent>
#include <QComboBox>
#include <QDir>
#include <QDockWidget>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QItemSelectionModel>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QPushButton>
#include <QSettings>
#include <QShortcut>
#include <QSortFilterProxyModel>
#include <QStatusBar>
#include <QToolBar>
#include <QTreeView>
#include <QUrl>
#include <QVBoxLayout>
#include <QWidget>

namespace OmfExplorer {

    MainWindow::MainWindow( QWidget* const parent ):
        QMainWindow { parent }
    {
        setWindowTitle( QStringLiteral( "OMF Explorer" ) );
        resize( 1440, 920 );
        setAcceptDrops( true );
        setDockNestingEnabled( true );

        _workspace = new OmfWorkspace( this );
        _treeModel = new WorkspaceTreeModel( _workspace, this );
        _treeProxy = new QSortFilterProxyModel( this );
        _treeProxy->setSourceModel( _treeModel );
        _treeProxy->setFilterCaseSensitivity( Qt::CaseInsensitive );
        _treeProxy->setFilterKeyColumn( -1 );
        _treeProxy->setRecursiveFilteringEnabled( true );

        _inspector = new RecordInspectorWidget( _workspace, this );
        setCentralWidget( _inspector );

        _SetupDocks( );
        _SetupMenusAndToolbar( );

        _statusSummary = new QLabel( QStringLiteral( "Ready" ), this );
        statusBar( )->addPermanentWidget( _statusSummary );

        connect( _inspector,         &RecordInspectorWidget::NavigateToLocation,          this,       &MainWindow::_OnNavigateToLocation                         );
        connect( _inspector,         &RecordInspectorWidget::RecordModified,              this,       &MainWindow::_OnRecordModified                             );
        connect( _inspector,         &RecordInspectorWidget::InstructionByteRangeSelected, _hexWidget, &HexDockWidget::HighlightDataByteRange                    );
        connect( _hexWidget,         &HexDockWidget::RecordModified,                      this,       &MainWindow::_OnRecordModified                             );
        connect( _hexWidget,         &HexDockWidget::DataByteSelected,                    _inspector, &RecordInspectorWidget::SelectDisasmInstructionForDataOffset );
        connect( _catalogWidget,     &SymbolCatalogWidget::NavigateToLocation,   this, &MainWindow::_OnNavigateToLocation );
        connect( _catalogWidget,     &SymbolCatalogWidget::RequestRenameSymbol,  this, &MainWindow::_OnRenameSymbol       );
        connect( _diagnosticsWidget, &DiagnosticsWidget::NavigateToLocation,     this, &MainWindow::_OnNavigateToLocation );
        connect( _diagnosticsWidget, &DiagnosticsWidget::NavigateToModule,       this, &MainWindow::_OnNavigateToModule   );

        connect( _workspace, &OmfWorkspace::DocumentAdded, this, [this]( int const ) {
            _UpdateStatusBar( );
            _UpdateWindowTitle( );
            _UpdateActionStates( );
        } );
        connect( _workspace, &OmfWorkspace::DocumentRemoved, this, [this]( int const ) {
            if ( _activeDocIndex >= _workspace->GetDocumentCount( ) ) {
                _activeDocIndex = _workspace->GetDocumentCount( ) - 1;
            }
            _UpdateStatusBar( );
            _UpdateWindowTitle( );
            _UpdateActionStates( );
        } );
        connect( _workspace, &OmfWorkspace::DocumentChanged, this, [this]( int const ) {
            _UpdateStatusBar( );
            _UpdateWindowTitle( );
            _UpdateActionStates( );
        } );
        connect( _workspace, &OmfWorkspace::WorkspaceReset, this, [this]( ) {
            _activeDocIndex = -1;
            _UpdateStatusBar( );
            _UpdateWindowTitle( );
            _UpdateActionStates( );
        } );
        connect( _workspace, &OmfWorkspace::DisplaySettingsChanged, this, &MainWindow::_OnDisplaySettingsChanged );

        _RestoreSettings( );
        _UpdateStatusBar( );
        _UpdateWindowTitle( );
        _UpdateActionStates( );
    }

    MainWindow::~MainWindow( ) = default;

    void MainWindow::_SetupDocks( ) {
        // Left dock: Workspace Explorer
        _explorerDock = new QDockWidget( QStringLiteral( "Workspace Explorer" ), this );
        _explorerDock->setObjectName( QStringLiteral( "WorkspaceExplorerDock" ) );
        auto* const explorerContainer { new QWidget( _explorerDock ) };
        auto* const explorerLayout    { new QVBoxLayout( explorerContainer ) };
        explorerLayout->setContentsMargins( 4, 4, 4, 4 );
        explorerLayout->setSpacing( 4 );

        auto* const filterBar { new QHBoxLayout( ) };
        _treeFilterEdit = new QLineEdit( explorerContainer );
        _treeFilterEdit->setPlaceholderText( QStringLiteral( "Filter files, modules, records..." ) );
        _treeFilterEdit->setClearButtonEnabled( true );

        auto* const modeBtn { new QPushButton( QStringLiteral( "Flat" ), explorerContainer ) };
        modeBtn->setCheckable( true );
        modeBtn->setToolTip( QStringLiteral( "Toggle between Flat file record order and Categorized grouping" ) );
        connect( modeBtn, &QPushButton::toggled, this, [this, modeBtn]( bool const grouped ) {
            _treeModel->SetViewMode( grouped ? TreeViewMode::Categorized : TreeViewMode::Flat );
            modeBtn->setText( grouped ? QStringLiteral( "Grouped" ) : QStringLiteral( "Flat" ) );
            if ( _flatModeAct != nullptr ) {
                _flatModeAct->setChecked( !grouped );
            }
            if ( _groupedModeAct != nullptr ) {
                _groupedModeAct->setChecked( grouped );
            }
            _treeView->expandToDepth( 1 );
        } );

        filterBar->addWidget( _treeFilterEdit, 1 );
        filterBar->addWidget( modeBtn );
        explorerLayout->addLayout( filterBar );

        _treeView = new QTreeView( explorerContainer );
        _treeView->setModel( _treeProxy );
        _treeView->setUniformRowHeights( true );
        _treeView->setAlternatingRowColors( true );
        _treeView->setContextMenuPolicy( Qt::CustomContextMenu );
        _treeView->header( )->setStretchLastSection( true );
        _treeView->header( )->setSectionResizeMode( WorkspaceTreeModel::ColName, QHeaderView::Interactive );
        _treeView->setColumnWidth( WorkspaceTreeModel::ColName, 210 );
        _treeView->setColumnWidth( WorkspaceTreeModel::ColInfo, 140 );
        explorerLayout->addWidget( _treeView, 1 );

        // Tree-scoped Delete key shortcut (does not interfere with line edits or hex editor)
        auto* const treeDelShortcut { new QShortcut( QKeySequence::Delete, _treeView ) };
        treeDelShortcut->setContext( Qt::WidgetShortcut );
        connect( treeDelShortcut, &QShortcut::activated, this, &MainWindow::_OnDeleteRecord );

        _explorerDock->setWidget( explorerContainer );
        addDockWidget( Qt::LeftDockWidgetArea, _explorerDock );

        connect( _treeFilterEdit, &QLineEdit::textChanged, this, [this]( QString const& text ) {
            _treeProxy->setFilterFixedString( text );
            if ( !text.isEmpty( ) ) {
                _treeView->expandAll( );
            }
        } );
        connect( _treeView->selectionModel( ), &QItemSelectionModel::currentChanged, this, &MainWindow::_OnTreeSelectionChanged );
        connect( _treeView, &QTreeView::customContextMenuRequested, this, &MainWindow::_OnTreeContextMenu );

        // Bottom dock: Synchronized Hex Editor
        _hexDock = new QDockWidget( QStringLiteral( "Hex Editor" ), this );
        _hexDock->setObjectName( QStringLiteral( "HexViewDock" ) );
        _hexWidget = new HexDockWidget( _workspace, _hexDock );
        _hexDock->setWidget( _hexWidget );
        addDockWidget( Qt::BottomDockWidgetArea, _hexDock );

        // Bottom dock (tabified with Hex Editor): Integrity Diagnostics
        _diagnosticsDock = new QDockWidget( QStringLiteral( "Diagnostics" ), this );
        _diagnosticsDock->setObjectName( QStringLiteral( "DiagnosticsDock" ) );
        _diagnosticsWidget = new DiagnosticsWidget( _workspace, _diagnosticsDock );
        _diagnosticsDock->setWidget( _diagnosticsWidget );
        addDockWidget( Qt::BottomDockWidgetArea, _diagnosticsDock );
        tabifyDockWidget( _hexDock, _diagnosticsDock );
        _hexDock->raise( );

        // Right dock: Workspace Symbol Catalog & XRefs
        _catalogDock = new QDockWidget( QStringLiteral( "Symbol Catalog & XRefs" ), this );
        _catalogDock->setObjectName( QStringLiteral( "SymbolCatalogDock" ) );
        _catalogWidget = new SymbolCatalogWidget( _workspace, _catalogDock );
        _catalogDock->setWidget( _catalogWidget );
        addDockWidget( Qt::RightDockWidgetArea, _catalogDock );
    }

    void MainWindow::_SetupMenusAndToolbar( ) {
        // File menu
        QMenu* const fileMenu { menuBar( )->addMenu( QStringLiteral( "&File" ) ) };

        fileMenu->addAction( QStringLiteral( "New &.OBJ Module..." ),  QKeySequence::New,                                this, &MainWindow::_OnNewObjDialog );
        fileMenu->addAction( QStringLiteral( "New &.LIB Archive..." ), QKeySequence( Qt::CTRL | Qt::SHIFT | Qt::Key_N ), this, &MainWindow::_OnNewLibDialog );
        fileMenu->addSeparator( );

        QAction* const openAct { fileMenu->addAction( QStringLiteral( "&Open..." ), QKeySequence::Open, this, &MainWindow::_OnOpenFileDialog ) };
        _recentFilesMenu = fileMenu->addMenu( QStringLiteral( "Open &Recent" ) );
        fileMenu->addSeparator( );

        _saveAct    = fileMenu->addAction( QStringLiteral( "&Save" ),        QKeySequence::Save,                          this, &MainWindow::_OnSaveActiveDocument   );
        _saveAsAct  = fileMenu->addAction( QStringLiteral( "Save &As..." ),  QKeySequence::SaveAs,                        this, &MainWindow::_OnSaveActiveDocumentAs );
        _saveAllAct = fileMenu->addAction( QStringLiteral( "Save A&ll" ),    QKeySequence( Qt::CTRL | Qt::ALT | Qt::Key_S ), this, &MainWindow::_OnSaveAllDocuments    );
        fileMenu->addSeparator( );

        QMenu* const exportMenu { fileMenu->addMenu( QStringLiteral( "&Export" ) ) };
        _exportDumpAct    = exportMenu->addAction( QStringLiteral( "Export Record &Dump (omfdump)..." ),          this, &MainWindow::_OnExportDumpDialog    );
        _exportCatalogAct = exportMenu->addAction( QStringLiteral( "Export Symbol &Catalog (omfcatalog)..." ),    this, &MainWindow::_OnExportCatalogDialog );
        fileMenu->addSeparator( );

        fileMenu->addAction( QStringLiteral( "&Close Active File" ), QKeySequence::Close, this, &MainWindow::_OnCloseCurrentDocument );
        fileMenu->addAction( QStringLiteral( "Close &All Files" ),   this, &MainWindow::_OnCloseAllDocuments );
        fileMenu->addSeparator( );
        fileMenu->addAction( QStringLiteral( "E&xit" ), QKeySequence::Quit, this, &QWidget::close );

        // Edit menu
        QMenu* const editMenu { menuBar( )->addMenu( QStringLiteral( "&Edit" ) ) };
        _undoAct = editMenu->addAction( QStringLiteral( "&Undo" ), QKeySequence::Undo, this, &MainWindow::_OnUndo );
        _redoAct = editMenu->addAction( QStringLiteral( "&Redo" ), QKeySequence::Redo, this, &MainWindow::_OnRedo );
        editMenu->addSeparator( );

        _addRecordAct = editMenu->addAction( QStringLiteral( "&Add Record..." ),    QKeySequence( Qt::CTRL | Qt::SHIFT | Qt::Key_A ),      this, &MainWindow::_OnAddRecord       );
        _dupRecordAct = editMenu->addAction( QStringLiteral( "D&uplicate Record" ), QKeySequence( Qt::CTRL | Qt::Key_D ),                  this, &MainWindow::_OnDuplicateRecord );
        _delRecordAct = editMenu->addAction( QStringLiteral( "&Delete Record" ),    QKeySequence( Qt::CTRL | Qt::SHIFT | Qt::Key_Delete ), this, &MainWindow::_OnDeleteRecord    );
        editMenu->addSeparator( );

        _moveUpAct   = editMenu->addAction( QStringLiteral( "Move Record &Up" ),   QKeySequence( Qt::ALT | Qt::Key_Up   ), this, [this]( ) { _OnMoveRecord( -1 ); } );
        _moveDownAct = editMenu->addAction( QStringLiteral( "Move Record &Down" ), QKeySequence( Qt::ALT | Qt::Key_Down ), this, [this]( ) { _OnMoveRecord( +1 ); } );

        // Library menu (.LIB & multi-module management)
        QMenu* const libMenu { menuBar( )->addMenu( QStringLiteral( "&Library" ) ) };
        _importModAct   = libMenu->addAction( QStringLiteral( "&Import .OBJ Module(s)..." ),        this, &MainWindow::_OnImportModules );
        _replaceModAct  = libMenu->addAction( QStringLiteral( "&Replace Selected Module..." ),      this, &MainWindow::_OnReplaceModule );
        _removeModAct   = libMenu->addAction( QStringLiteral( "R&emove Selected Module" ),          this, &MainWindow::_OnRemoveModule  );
        libMenu->addSeparator( );
        _moveModUpAct   = libMenu->addAction( QStringLiteral( "Move Module &Up" ),                  this, [this]( ) { _OnMoveModule( -1 ); } );
        _moveModDownAct = libMenu->addAction( QStringLiteral( "Move Module &Down" ),                this, [this]( ) { _OnMoveModule( +1 ); } );
        libMenu->addSeparator( );
        _extractModAct  = libMenu->addAction( QStringLiteral( "E&xtract Selected Module (.OBJ)..." ), this, &MainWindow::_OnExtractModule  );
        _explodeLibAct  = libMenu->addAction( QStringLiteral( "Explode &All Modules to Folder..." ),  this, &MainWindow::_OnExplodeArchive );

        // View menu
        QMenu* const viewMenu { menuBar( )->addMenu( QStringLiteral( "&View" ) ) };
        viewMenu->addAction( _explorerDock->toggleViewAction( ) );
        viewMenu->addAction( _hexDock->toggleViewAction( ) );
        viewMenu->addAction( _diagnosticsDock->toggleViewAction( ) );
        viewMenu->addAction( _catalogDock->toggleViewAction( ) );
        viewMenu->addSeparator( );

        auto* const treeModeGroup { new QActionGroup( this ) };
        _flatModeAct    = viewMenu->addAction( QStringLiteral( "Flat Record Order" ) );
        _groupedModeAct = viewMenu->addAction( QStringLiteral( "Group Records by Category" ) );
        _flatModeAct->setCheckable( true );
        _groupedModeAct->setCheckable( true );
        _flatModeAct->setChecked( true );
        treeModeGroup->addAction( _flatModeAct );
        treeModeGroup->addAction( _groupedModeAct );
        connect( _flatModeAct,    &QAction::triggered, this, [this]( ) { _treeModel->SetViewMode( TreeViewMode::Flat );        _treeView->expandToDepth( 1 ); } );
        connect( _groupedModeAct, &QAction::triggered, this, [this]( ) { _treeModel->SetViewMode( TreeViewMode::Categorized ); _treeView->expandToDepth( 1 ); } );

        viewMenu->addSeparator( );
        _hexOffsetsAct = viewMenu->addAction( QStringLiteral( "Show Hexadecimal Offsets" ) );
        _hexOffsetsAct->setCheckable( true );
        _hexOffsetsAct->setChecked( true );
        connect( _hexOffsetsAct, &QAction::toggled, this, [this]( bool const checked ) {
            DisplaySettings s { _workspace->GetDisplaySettings( ) };
            s.showHexOffsets = checked;
            _workspace->SetDisplaySettings( s );
        } );

        viewMenu->addSeparator( );
        viewMenu->addAction( QStringLiteral( "Reset Dock Layout" ), this, &MainWindow::_ResetDockLayout );

        // Tools menu
        QMenu* const toolsMenu { menuBar( )->addMenu( QStringLiteral( "&Tools" ) ) };
        _renameSymAct    = toolsMenu->addAction( QStringLiteral( "Rename &Symbol..." ), QKeySequence( Qt::CTRL | Qt::Key_R ), this, [this]( ) { _OnRenameSymbol( ); } );
        toolsMenu->addSeparator( );
        _diffOrigAct     = toolsMenu->addAction( QStringLiteral( "&Diff Active File Against Original..." ),  this, &MainWindow::_OnDiffAgainstOriginal    );
        _compareFilesAct = toolsMenu->addAction( QStringLiteral( "&Compare Open Files / Modules..." ),       this, &MainWindow::_OnCompareFilesOrModules  );
        toolsMenu->addSeparator( );
        _repairChksumAct = toolsMenu->addAction( QStringLiteral( "&Repair All Checksums (Active File)" ), this, &MainWindow::_OnRepairAllChecksums );
        toolsMenu->addAction( QStringLiteral( "Reset Smart Index Renumbering Prompt" ), this, [this]( ) {
            _sessionAutoRenumber.reset( );
            statusBar( )->showMessage( QStringLiteral( "Smart index renumbering prompt reset for this session." ), 3000 );
        } );

        // Options menu (Demangle options & Checksum policies)
        QMenu* const optionsMenu { menuBar( )->addMenu( QStringLiteral( "&Options" ) ) };
        QMenu* const demMenu     { optionsMenu->addMenu( QStringLiteral( "Demangling Options" ) ) };

        auto addDemToggle = [&]( QString const& label, bool const initial, auto memberPtr ) -> QAction* {
            QAction* const act { demMenu->addAction( label ) };
            act->setCheckable( true );
            act->setChecked( initial );
            connect( act, &QAction::toggled, this, [this, memberPtr]( bool const checked ) {
                DisplaySettings s { _workspace->GetDisplaySettings( ) };
                s.demangleOptions.*memberPtr = checked;
                _workspace->SetDisplaySettings( s );
            } );
            return act;
        };

        _demRetTypeAct  = addDemToggle( QStringLiteral( "Include Return Type" ),        true, &Omf::DemangleOptions::includeReturnType  );
        _demCallConvAct = addDemToggle( QStringLiteral( "Include Calling Convention" ), true, &Omf::DemangleOptions::includeCallingConv );
        _demAccessAct   = addDemToggle( QStringLiteral( "Include Access Specifiers" ),  true, &Omf::DemangleOptions::includeAccessSpec  );
        _demMemModelAct = addDemToggle( QStringLiteral( "Include Memory Model" ),       true, &Omf::DemangleOptions::includeMemoryModel );

        QMenu* const chksumMenu { optionsMenu->addMenu( QStringLiteral( "Checksum Load Policy" ) ) };
        auto* const  chksumGrp  { new QActionGroup( this ) };
        auto addChksumOpt = [&]( QString const& label, Omf::ChecksumValidation const policy, bool const checked ) {
            QAction* const act { chksumMenu->addAction( label ) };
            act->setCheckable( true );
            act->setChecked( checked );
            chksumGrp->addAction( act );
            connect( act, &QAction::triggered, this, [this, policy]( ) {
                DisplaySettings s { _workspace->GetDisplaySettings( ) };
                s.checksumLoadPolicy = policy;
                _workspace->SetDisplaySettings( s );
            } );
        };
        addChksumOpt( QStringLiteral( "Warn on Bad Checksums (Default)" ), Omf::ChecksumValidation::WarnCallback,   true  );
        addChksumOpt( QStringLiteral( "Ignore Bad Checksums" ),            Omf::ChecksumValidation::Ignore,         false );
        addChksumOpt( QStringLiteral( "Strict (Reject Bad Checksums)" ),   Omf::ChecksumValidation::ThrowException, false );

        QMenu* const savePolicyMenu { optionsMenu->addMenu( QStringLiteral( "Save Checksum Policy (Active File)" ) ) };
        _savePolicyGroup = new QActionGroup( this );
        auto addSavePolicyOpt = [&]( QString const& label, Omf::ChecksumPolicy const policy, bool const checked ) {
            QAction* const act { savePolicyMenu->addAction( label ) };
            act->setCheckable( true );
            act->setChecked( checked );
            act->setData( static_cast<int>( policy ) );
            _savePolicyGroup->addAction( act );
            connect( act, &QAction::triggered, this, [this, policy]( ) {
                if ( auto* doc { _workspace->GetDocument( _activeDocIndex ) }; doc != nullptr ) {
                    doc->SetSaveChecksumPolicy( policy );
                    statusBar( )->showMessage( QStringLiteral( "Updated save checksum policy for %1." ).arg( doc->GetDisplayName( ) ), 3000 );
                }
            } );
        };
        addSavePolicyOpt( QStringLiteral( "Preserve Original (Recompute Modified)" ), Omf::ChecksumPolicy::PreserveOriginal, true  );
        addSavePolicyOpt( QStringLiteral( "Always Compute Valid Checksums" ),         Omf::ChecksumPolicy::AlwaysCompute,    false );
        addSavePolicyOpt( QStringLiteral( "Repair All Checksums on Save" ),           Omf::ChecksumPolicy::RepairAll,        false );
        addSavePolicyOpt( QStringLiteral( "Always Write Zero (0x00)" ),               Omf::ChecksumPolicy::AlwaysZero,       false );

        // Help menu
        QMenu* const helpMenu { menuBar( )->addMenu( QStringLiteral( "&Help" ) ) };
        helpMenu->addAction( QStringLiteral( "&About OMF Explorer" ), this, &MainWindow::_OnAboutDialog );

        // Main Toolbar
        QToolBar* const toolbar { addToolBar( QStringLiteral( "Main Toolbar" ) ) };
        toolbar->setObjectName( QStringLiteral( "MainToolBar" ) );
        toolbar->addAction( openAct );
        toolbar->addAction( _saveAct );
        toolbar->addSeparator( );
        toolbar->addAction( _undoAct );
        toolbar->addAction( _redoAct );
        toolbar->addSeparator( );
        toolbar->addAction( _addRecordAct );
        toolbar->addAction( _delRecordAct );
        toolbar->addAction( _moveUpAct );
        toolbar->addAction( _moveDownAct );
        toolbar->addSeparator( );

        toolbar->addWidget( new QLabel( QStringLiteral( " Code Page: " ), toolbar ) );
        _codePageCombo = new QComboBox( toolbar );
        _codePageCombo->addItem( QStringLiteral( "CP437 (DOS US)" ),     QStringLiteral( "437"  ) );
        _codePageCombo->addItem( QStringLiteral( "CP850 (DOS Latin-1)" ), QStringLiteral( "850"  ) );
        _codePageCombo->addItem( QStringLiteral( "CP852 (DOS Latin-2)" ), QStringLiteral( "852"  ) );
        _codePageCombo->addItem( QStringLiteral( "CP858 (DOS Euro)" ),    QStringLiteral( "858"  ) );
        _codePageCombo->addItem( QStringLiteral( "CP866 (DOS Cyrillic)" ), QStringLiteral( "866" ) );
        _codePageCombo->addItem( QStringLiteral( "CP1252 (Windows)" ),    QStringLiteral( "1252" ) );
        _codePageCombo->addItem( QStringLiteral( "UTF-8 / Raw" ),         QStringLiteral( "utf8" ) );
        toolbar->addWidget( _codePageCombo );

        connect( _codePageCombo, &QComboBox::currentIndexChanged, this, [this]( int const idx ) {
            QString const key { _codePageCombo->itemData( idx ).toString( ) };
            if ( auto const cp { Omf::ParseCodePageValue( key.toStdString( ) ) }; cp.has_value( ) ) {
                DisplaySettings s { _workspace->GetDisplaySettings( ) };
                s.codePage = *cp;
                _workspace->SetDisplaySettings( s );
            }
        } );

        toolbar->addSeparator( );
        toolbar->addWidget( new QLabel( QStringLiteral( " Demangle: " ), toolbar ) );
        _demangleCombo = new QComboBox( toolbar );
        _demangleCombo->addItem( QStringLiteral( "Auto" ),        static_cast<int>( Omf::DemangleStyle::Auto       ) );
        _demangleCombo->addItem( QStringLiteral( "Microsoft" ),   static_cast<int>( Omf::DemangleStyle::Msc        ) );
        _demangleCombo->addItem( QStringLiteral( "Borland" ),     static_cast<int>( Omf::DemangleStyle::Borland    ) );
        _demangleCombo->addItem( QStringLiteral( "OpenWatcom" ),  static_cast<int>( Omf::DemangleStyle::OpenWatcom ) );
        _demangleCombo->addItem( QStringLiteral( "None (Raw)" ),  static_cast<int>( Omf::DemangleStyle::None       ) );
        toolbar->addWidget( _demangleCombo );

        connect( _demangleCombo, &QComboBox::currentIndexChanged, this, [this]( int const idx ) {
            DisplaySettings s { _workspace->GetDisplaySettings( ) };
            s.demangleOptions.style = static_cast<Omf::DemangleStyle>( _demangleCombo->itemData( idx ).toInt( ) );
            _workspace->SetDisplaySettings( s );
        } );
    }

    void MainWindow::_RestoreSettings( ) {
        QSettings settings;
        if ( settings.contains( QStringLiteral( "MainWindow/Geometry" ) ) ) {
            restoreGeometry( settings.value( QStringLiteral( "MainWindow/Geometry" ) ).toByteArray( ) );
        }
        if ( settings.contains( QStringLiteral( "MainWindow/State" ) ) ) {
            restoreState( settings.value( QStringLiteral( "MainWindow/State" ) ).toByteArray( ) );
        }
        _recentFiles = settings.value( QStringLiteral( "Workspace/RecentFiles" ) ).toStringList( );
        _RebuildRecentFilesMenu( );
    }

    void MainWindow::_SaveSettings( ) const {
        QSettings settings;
        settings.setValue( QStringLiteral( "MainWindow/Geometry" ),   saveGeometry( ) );
        settings.setValue( QStringLiteral( "MainWindow/State" ),      saveState( ) );
        settings.setValue( QStringLiteral( "Workspace/RecentFiles" ), _recentFiles );
    }

    void MainWindow::_ResetDockLayout( ) {
        addDockWidget( Qt::LeftDockWidgetArea,   _explorerDock    );
        addDockWidget( Qt::BottomDockWidgetArea, _hexDock         );
        addDockWidget( Qt::BottomDockWidgetArea, _diagnosticsDock );
        addDockWidget( Qt::RightDockWidgetArea,  _catalogDock     );
        tabifyDockWidget( _hexDock, _diagnosticsDock );
        _explorerDock->setFloating( false );
        _hexDock->setFloating( false );
        _diagnosticsDock->setFloating( false );
        _catalogDock->setFloating( false );
        _explorerDock->show( );
        _hexDock->show( );
        _diagnosticsDock->show( );
        _catalogDock->show( );
        _hexDock->raise( );
    }

    void MainWindow::_RebuildRecentFilesMenu( ) {
        _recentFilesMenu->clear( );
        if ( _recentFiles.isEmpty( ) ) {
            QAction* const emptyAct { _recentFilesMenu->addAction( QStringLiteral( "(No recent files)" ) ) };
            emptyAct->setEnabled( false );
            return;
        }
        for ( QString const& path : _recentFiles ) {
            QString label { QDir::toNativeSeparators( path ) };
            label.replace( QLatin1Char( '&' ), QStringLiteral( "&&" ) );
            _recentFilesMenu->addAction( label, this, [this, path]( ) {
                OpenFiles( { path } );
            } );
        }
        _recentFilesMenu->addSeparator( );
        _recentFilesMenu->addAction( QStringLiteral( "Clear Recent Files" ), this, [this]( ) {
            _recentFiles.clear( );
            _RebuildRecentFilesMenu( );
        } );
    }

    void MainWindow::_AddRecentFile( QString const& filePath ) {
        QString const abs { QFileInfo( filePath ).absoluteFilePath( ) };
        _recentFiles.removeAll( abs );
        _recentFiles.prepend( abs );
        while ( _recentFiles.size( ) > kMaxRecentFiles ) {
            _recentFiles.removeLast( );
        }
        _RebuildRecentFilesMenu( );
    }

    void MainWindow::_UpdateStatusBar( ) {
        int const   docCount { _workspace->GetDocumentCount( ) };
        std::size_t modCount { };
        std::size_t recCount { };
        for ( int d { }; d < docCount; ++d ) {
            if ( auto const* doc { _workspace->GetDocument( d ) }; doc != nullptr ) {
                modCount += doc->GetFile( ).GetModules( ).size( );
                recCount += doc->GetFile( ).GetRecords( ).size( );
            }
        }

        if ( docCount == 0 ) {
            _statusSummary->setText( QStringLiteral( "No files open" ) );
        } else {
            int const errs  { _diagnosticsWidget != nullptr ? _diagnosticsWidget->GetErrorCount( )   : 0 };
            int const warns { _diagnosticsWidget != nullptr ? _diagnosticsWidget->GetWarningCount( ) : 0 };
            QString text {
                QStringLiteral( "%1 | %2 | %3" )
                    .arg(
                        tr( "%n file(s)",   "", docCount ),
                        tr( "%n module(s)", "", static_cast<int>( modCount ) ),
                        tr( "%n record(s)", "", static_cast<int>( recCount ) )
                    )
            };
            if ( ( errs > 0 ) || ( warns > 0 ) ) {
                text.append( QStringLiteral( " | %1, %2" )
                    .arg( tr( "%n error(s)", "", errs ), tr( "%n warning(s)", "", warns ) ) );
            }
            _statusSummary->setText( text );
        }
    }

    void MainWindow::_UpdateWindowTitle( ) {
        if ( auto const* doc { _workspace->GetDocument( _activeDocIndex ) }; doc != nullptr ) {
            QString const dirtyMark { doc->IsDirty( ) ? QStringLiteral( " *" ) : QString { } };
            setWindowTitle( QStringLiteral( "%1%2 - OMF Explorer" ).arg( doc->GetDisplayName( ), dirtyMark ) );
        } else {
            setWindowTitle( QStringLiteral( "OMF Explorer" ) );
        }
    }

    void MainWindow::_UpdateActionStates( ) {
        OmfDocument const* const activeDoc { _workspace->GetDocument( _activeDocIndex ) };
        bool const               hasActive { activeDoc != nullptr };

        bool anyDirty { false };
        for ( int d { }, limit { _workspace->GetDocumentCount( ) }; d < limit; ++d ) {
            if ( auto const* doc { _workspace->GetDocument( d ) }; ( doc != nullptr ) && doc->IsDirty( ) ) {
                anyDirty = true;
                break;
            }
        }

        if ( _saveAct != nullptr ) {
            _saveAct->setEnabled( hasActive && activeDoc->IsDirty( ) );
        }
        if ( _saveAsAct != nullptr ) {
            _saveAsAct->setEnabled( hasActive );
        }
        if ( _saveAllAct != nullptr ) {
            _saveAllAct->setEnabled( anyDirty );
        }
        if ( _repairChksumAct != nullptr ) {
            _repairChksumAct->setEnabled( hasActive );
        }

        if ( ( _undoAct != nullptr ) && ( _redoAct != nullptr ) ) {
            if ( hasActive ) {
                UndoStack const& stack { activeDoc->GetUndoStack( ) };
                _undoAct->setEnabled( stack.CanUndo( ) );
                _redoAct->setEnabled( stack.CanRedo( ) );
                _undoAct->setText( stack.CanUndo( ) ? QStringLiteral( "&Undo %1" ).arg( stack.GetUndoText( ) ) : QStringLiteral( "&Undo" ) );
                _redoAct->setText( stack.CanRedo( ) ? QStringLiteral( "&Redo %1" ).arg( stack.GetRedoText( ) ) : QStringLiteral( "&Redo" ) );
            } else {
                _undoAct->setEnabled( false );
                _redoAct->setEnabled( false );
                _undoAct->setText( QStringLiteral( "&Undo" ) );
                _redoAct->setText( QStringLiteral( "&Redo" ) );
            }
        }

        if ( ( _savePolicyGroup != nullptr ) && hasActive ) {
            int const curPolicy { static_cast<int>( activeDoc->GetSaveChecksumPolicy( ) ) };
            for ( QAction* const act : _savePolicyGroup->actions( ) ) {
                if ( act->data( ).toInt( ) == curPolicy ) {
                    act->setChecked( true );
                    break;
                }
            }
        }

        int            targetDoc { -1 };
        int            targetMod { -1 };
        RecordLocation selLoc;
        bool const     hasModTarget   { _ResolveTargetModule( targetDoc, targetMod, selLoc ) };
        bool const     isModuleRecord { selLoc.IsValid( ) && !selLoc.isLeading && !selLoc.isTrailing && ( selLoc.moduleIndex >= 0 ) };

        bool canMoveUp   { false };
        bool canMoveDown { false };
        if ( isModuleRecord ) {
            if ( auto const* doc { _workspace->GetDocument( selLoc.documentIndex ) }; doc != nullptr ) {
                auto const& mods { doc->GetFile( ).GetModules( ) };
                if ( static_cast<std::size_t>( selLoc.moduleIndex ) < mods.size( ) ) {
                    int const count { static_cast<int>( mods[static_cast<std::size_t>( selLoc.moduleIndex )].GetRecords( ).size( ) ) };
                    canMoveUp   = ( selLoc.recordIndex > 0 );
                    canMoveDown = ( ( selLoc.recordIndex + 1 ) < count );
                }
            }
        }

        if ( _addRecordAct != nullptr ) { _addRecordAct->setEnabled( hasModTarget   ); }
        if ( _dupRecordAct != nullptr ) { _dupRecordAct->setEnabled( isModuleRecord ); }
        if ( _delRecordAct != nullptr ) { _delRecordAct->setEnabled( isModuleRecord ); }
        if ( _moveUpAct    != nullptr ) { _moveUpAct->setEnabled(    canMoveUp      ); }
        if ( _moveDownAct  != nullptr ) { _moveDownAct->setEnabled(  canMoveDown    ); }

        bool const hasWorkspaceDocs { _workspace->GetDocumentCount( ) > 0 };
        bool const hasModules       { hasActive && !activeDoc->GetFile( ).GetModules( ).empty( ) };
        int const  modCount         { hasActive ? static_cast<int>( activeDoc->GetFile( ).GetModules( ).size( ) ) : 0 };
        bool const hasValidModIdx   { hasModTarget && ( targetDoc == _activeDocIndex ) && ( targetMod >= 0 ) && ( targetMod < modCount ) };

        if ( _exportDumpAct    != nullptr ) { _exportDumpAct->setEnabled(    hasActive ); }
        if ( _exportCatalogAct != nullptr ) { _exportCatalogAct->setEnabled( hasWorkspaceDocs ); }
        if ( _renameSymAct     != nullptr ) { _renameSymAct->setEnabled(     hasWorkspaceDocs ); }
        if ( _diffOrigAct      != nullptr ) { _diffOrigAct->setEnabled(      hasActive && !activeDoc->GetOriginalBytes( ).empty( ) ); }
        if ( _compareFilesAct  != nullptr ) { _compareFilesAct->setEnabled(  hasWorkspaceDocs ); }
        if ( _importModAct     != nullptr ) { _importModAct->setEnabled(     hasActive ); }
        if ( _replaceModAct    != nullptr ) { _replaceModAct->setEnabled(    hasValidModIdx ); }
        if ( _removeModAct     != nullptr ) { _removeModAct->setEnabled(     hasValidModIdx ); }
        if ( _moveModUpAct     != nullptr ) { _moveModUpAct->setEnabled(     hasValidModIdx && ( targetMod > 0 ) ); }
        if ( _moveModDownAct   != nullptr ) { _moveModDownAct->setEnabled(   hasValidModIdx && ( ( targetMod + 1 ) < modCount ) ); }
        if ( _extractModAct    != nullptr ) { _extractModAct->setEnabled(    hasValidModIdx ); }
        if ( _explodeLibAct    != nullptr ) { _explodeLibAct->setEnabled(    hasModules ); }
    }

    RecordLocation MainWindow::_GetSelectedRecordLocation( ) const {
        QModelIndex const proxyIdx { _treeView->currentIndex( ) };
        if ( !proxyIdx.isValid( ) ) {
            return { };
        }
        QModelIndex const srcIdx { _treeProxy->mapToSource( proxyIdx ) };
        if ( srcIdx.data( WorkspaceTreeModel::NodeKindRole ).value<WorkspaceNodeKind>( ) != WorkspaceNodeKind::Record ) {
            return { };
        }
        return srcIdx.data( WorkspaceTreeModel::RecordLocationRole ).value<RecordLocation>( );
    }

    bool MainWindow::_ResolveTargetModule( int& outDocIndex, int& outModuleIndex, RecordLocation& outSelectedLoc ) const {
        outDocIndex    = -1;
        outModuleIndex = -1;
        outSelectedLoc = { };

        QModelIndex const proxyIdx { _treeView->currentIndex( ) };
        if ( !proxyIdx.isValid( ) ) {
            return false;
        }
        QModelIndex const srcIdx { _treeProxy->mapToSource( proxyIdx ) };
        auto const        kind   { srcIdx.data( WorkspaceTreeModel::NodeKindRole ).value<WorkspaceNodeKind>( ) };
        int const         docIdx { srcIdx.data( WorkspaceTreeModel::DocumentIndexRole ).toInt( ) };

        OmfDocument const* const doc { _workspace->GetDocument( docIdx ) };
        if ( ( doc == nullptr ) || doc->GetFile( ).GetModules( ).empty( ) ) {
            return false;
        }

        outDocIndex = docIdx;
        if ( kind == WorkspaceNodeKind::Record ) {
            RecordLocation const loc { srcIdx.data( WorkspaceTreeModel::RecordLocationRole ).value<RecordLocation>( ) };
            outSelectedLoc = loc;
            if ( !loc.isLeading && !loc.isTrailing && ( loc.moduleIndex >= 0 ) ) {
                outModuleIndex = loc.moduleIndex;
                return true;
            }
            outModuleIndex = 0;
            return true;
        }
        if ( kind == WorkspaceNodeKind::Module ) {
            outModuleIndex = srcIdx.data( WorkspaceTreeModel::ModuleIndexRole ).toInt( );
            return ( outModuleIndex >= 0 ) && ( static_cast<std::size_t>( outModuleIndex ) < doc->GetFile( ).GetModules( ).size( ) );
        }
        if ( ( kind == WorkspaceNodeKind::CategoryGroup ) || ( kind == WorkspaceNodeKind::Document ) ) {
            int const m { srcIdx.data( WorkspaceTreeModel::ModuleIndexRole ).toInt( ) };
            outModuleIndex = ( m >= 0 ) ? m : 0;
            return true;
        }
        return false;
    }

    bool MainWindow::_ConfirmSaveBeforeClose( int const docIndex ) {
        OmfDocument const* const doc { _workspace->GetDocument( docIndex ) };
        if ( ( doc == nullptr ) || !doc->IsDirty( ) ) {
            return true;
        }

        QMessageBox::StandardButton const btn {
            QMessageBox::warning(
                this,
                QStringLiteral( "Unsaved Changes" ),
                QStringLiteral( "'%1' has unsaved modifications. Do you want to save before closing?" ).arg( doc->GetDisplayName( ) ),
                QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel,
                QMessageBox::Save
            )
        };
        if ( btn == QMessageBox::Cancel ) {
            return false;
        }
        if ( btn == QMessageBox::Save ) {
            return _SaveDocument( docIndex, false );
        }
        return true;
    }

    bool MainWindow::_SaveDocument( int const docIndex, bool const forceSaveAs ) {
        OmfDocument* const doc { _workspace->GetDocument( docIndex ) };
        if ( doc == nullptr ) {
            return false;
        }

        QString targetPath { doc->GetFilePath( ) };
        if ( forceSaveAs || targetPath.isEmpty( ) ) {
            QString const defaultFilter {
                doc->GetFile( ).IsLibrary( )
                    ? QStringLiteral( "OMF Library Archives (*.lib);;OMF Object Files (*.obj);;All Files (*)" )
                    : QStringLiteral( "OMF Object Files (*.obj);;OMF Library Archives (*.lib);;All Files (*)" )
            };
            targetPath = QFileDialog::getSaveFileName(
                this,
                QStringLiteral( "Save OMF File As" ),
                doc->GetFilePath( ),
                defaultFilter
            );
            if ( targetPath.isEmpty( ) ) {
                return false;
            }
        }

        try {
            RecordLocation const prevLoc { _GetSelectedRecordLocation( ) };
            doc->SaveToFile( targetPath );
            _AddRecentFile( targetPath );
            _workspace->NotifyDocumentChanged( docIndex );
            if ( prevLoc.IsValid( ) && ( prevLoc.documentIndex == docIndex ) ) {
                _OnNavigateToLocation( prevLoc );
            } else {
                _OnTreeSelectionChanged( );
            }
            statusBar( )->showMessage( QStringLiteral( "Saved %1" ).arg( QDir::toNativeSeparators( targetPath ) ), 4000 );
            return true;
        } catch ( std::exception const& ex ) {
            QMessageBox::critical(
                this,
                QStringLiteral( "Failed to Save OMF File" ),
                QStringLiteral( "%1\n\n%2" ).arg( QDir::toNativeSeparators( targetPath ), QString::fromUtf8( ex.what( ) ) )
            );
            return false;
        }
    }

    MainWindow::RenumberDecision MainWindow::_AskIndexRenumbering( IndexRemapPlan const& plan ) {
        if ( !plan.HasAnyChanges( ) ) {
            return RenumberDecision::LeaveRaw;
        }
        if ( _sessionAutoRenumber.has_value( ) ) {
            return *_sessionAutoRenumber ? RenumberDecision::AutoRenumber : RenumberDecision::LeaveRaw;
        }

        QMessageBox box( this );
        box.setIcon( QMessageBox::Question );
        box.setWindowTitle( QStringLiteral( "Smart 1-Based Index Renumbering" ) );
        box.setText( QStringLiteral( "This structural change shifts 1-based %1 indices." ).arg( IndexRenumberer::GetIndexSpaceName( plan.space ) ) );
        box.setInformativeText( plan.summary );

        auto* const rememberCheck { new QCheckBox( QStringLiteral( "Remember this choice for the rest of this session" ), &box ) };
        box.setCheckBox( rememberCheck );

        QPushButton* const autoBtn   { box.addButton( QStringLiteral( "Auto-Renumber (Recommended)" ), QMessageBox::AcceptRole      ) };
        box.addButton( QStringLiteral( "Leave Indices Raw" ), QMessageBox::DestructiveRole );
        QPushButton* const cancelBtn { box.addButton( QMessageBox::Cancel ) };
        box.setDefaultButton( autoBtn );
        box.exec( );

        if ( box.clickedButton( ) == cancelBtn ) {
            return RenumberDecision::Cancel;
        }
        bool const autoRenumber { box.clickedButton( ) == autoBtn };
        if ( rememberCheck->isChecked( ) ) {
            _sessionAutoRenumber = autoRenumber;
        }
        return autoRenumber ? RenumberDecision::AutoRenumber : RenumberDecision::LeaveRaw;
    }

    void MainWindow::OpenFiles( QStringList const& filePaths ) {
        int lastOpened { -1 };
        for ( QString const& path : filePaths ) {
            QString err;
            int const idx { _workspace->OpenFile( path, &err ) };
            if ( idx < 0 ) {
                QMessageBox::warning( this, QStringLiteral( "Failed to Open OMF File" ), QStringLiteral( "%1\n\n%2" ).arg( QDir::toNativeSeparators( path ), err ) );
            } else {
                _AddRecentFile( path );
                lastOpened = idx;
            }
        }

        if ( lastOpened >= 0 ) {
            QModelIndex const srcDocIdx   { _treeModel->FindIndexForDocument( lastOpened ) };
            QModelIndex const proxyDocIdx { _treeProxy->mapFromSource( srcDocIdx )         };
            if ( proxyDocIdx.isValid( ) ) {
                _treeView->expand( proxyDocIdx );
                _treeView->setCurrentIndex( proxyDocIdx );
            }
        }
    }

    void MainWindow::_OnNewObjDialog( ) {
        NewObjDialog dlg( _workspace->GetDisplaySettings( ).codePage, this );
        if ( dlg.exec( ) != QDialog::Accepted ) {
            return;
        }
        Omf::OmfFile file { Omf::OmfFile::CreateEmptyObj( dlg.GetEncodedModuleName( ) ) };
        int const docIdx { _workspace->AddDocument( OmfDocument::FromOmfFile( dlg.GetDisplayName( ), std::move( file ) ) ) };
        _OnNavigateToModule( docIdx, 0 );
        statusBar( )->showMessage( QStringLiteral( "Created new .OBJ module '%1'." ).arg( dlg.GetDisplayName( ) ), 4000 );
    }

    void MainWindow::_OnNewLibDialog( ) {
        NewLibDialog dlg( this );
        if ( dlg.exec( ) != QDialog::Accepted ) {
            return;
        }
        Omf::OmfFile file { Omf::OmfFile::CreateEmptyLib( dlg.GetPageSize( ), dlg.IsCaseSensitive( ) ) };
        int const docIdx { _workspace->AddDocument( OmfDocument::FromOmfFile( dlg.GetDisplayName( ), std::move( file ) ) ) };
        _OnNavigateToModule( docIdx, -1 );
        statusBar( )->showMessage( QStringLiteral( "Created new MS-DOS .LIB archive '%1' (page size %2)." ).arg( dlg.GetDisplayName( ) ).arg( dlg.GetPageSize( ) ), 4000 );
    }

    void MainWindow::_OnOpenFileDialog( ) {
        QStringList const paths {
            QFileDialog::getOpenFileNames(
                this,
                QStringLiteral( "Open OMF Object or Library Files" ),
                QString { },
                QStringLiteral( "OMF Files (*.obj *.lib);;Object Files (*.obj);;Library Archives (*.lib);;All Files (*)" )
            )
        };
        if ( !paths.isEmpty( ) ) {
            OpenFiles( paths );
        }
    }

    void MainWindow::_OnSaveActiveDocument( ) {
        if ( _activeDocIndex >= 0 ) {
            _SaveDocument( _activeDocIndex, false );
        }
    }

    void MainWindow::_OnSaveActiveDocumentAs( ) {
        if ( _activeDocIndex >= 0 ) {
            _SaveDocument( _activeDocIndex, true );
        }
    }

    void MainWindow::_OnSaveAllDocuments( ) {
        for ( int d { }, limit { _workspace->GetDocumentCount( ) }; d < limit; ++d ) {
            if ( auto const* doc { _workspace->GetDocument( d ) }; ( doc != nullptr ) && doc->IsDirty( ) ) {
                if ( !_SaveDocument( d, false ) ) {
                    break;
                }
            }
        }
    }

    void MainWindow::_OnExportDumpDialog( ) {
        OmfDocument const* const doc { _workspace->GetDocument( _activeDocIndex ) };
        if ( doc == nullptr ) {
            return;
        }
        ExportDumpDialog dlg( doc, _activeDocIndex, _workspace->GetDisplaySettings( ), this );
        dlg.exec( );
    }

    void MainWindow::_OnExportCatalogDialog( ) {
        if ( _workspace->GetDocumentCount( ) == 0 ) {
            return;
        }
        ExportCatalogDialog dlg( _workspace, this );
        dlg.exec( );
    }

    void MainWindow::_OnImportModules( ) {
        OmfDocument* const doc { _workspace->GetDocument( _activeDocIndex ) };
        if ( doc == nullptr ) {
            return;
        }

        QStringList const paths {
            QFileDialog::getOpenFileNames(
                this,
                QStringLiteral( "Import OMF Object Module(s)" ),
                QString { },
                QStringLiteral( "OMF Object Files (*.obj);;OMF Library Archives (*.lib);;All Files (*)" )
            )
        };
        if ( paths.isEmpty( ) ) {
            return;
        }

        std::vector<Omf::OmfModule> loadedModules;
        for ( QString const& path : paths ) {
            QString err;
            auto mods { LibArchiveOps::LoadModulesFromFile( path, _workspace->GetDisplaySettings( ).checksumLoadPolicy, &err ) };
            if ( mods.empty( ) ) {
                QMessageBox::warning( this, QStringLiteral( "Import Module Failed" ), QStringLiteral( "%1\n\n%2" ).arg( QDir::toNativeSeparators( path ), err ) );
                continue;
            }
            for ( auto& m : mods ) {
                loadedModules.push_back( std::move( m ) );
            }
        }
        if ( loadedModules.empty( ) ) {
            return;
        }

        int            targetDoc { -1 };
        int            targetMod { -1 };
        RecordLocation selLoc;
        int insertAt { static_cast<int>( doc->GetFile( ).GetModules( ).size( ) ) };
        if ( _ResolveTargetModule( targetDoc, targetMod, selLoc ) && ( targetDoc == _activeDocIndex ) && ( targetMod >= 0 ) ) {
            insertAt = std::min( targetMod + 1, insertAt );
        }

        int const     count     { static_cast<int>( loadedModules.size( ) ) };
        QString const macroText { tr( "Import %n Module(s)", "", count ) };
        UndoStack&    stack     { doc->GetUndoStack( ) };
        stack.BeginMacro( macroText );
        for ( int i { }; i < count; ++i ) {
            stack.Push( std::make_unique<InsertModuleCommand>( doc, insertAt + i, std::move( loadedModules[static_cast<std::size_t>( i )] ), macroText ) );
        }
        stack.EndMacro( );

        _workspace->NotifyDocumentChanged( _activeDocIndex );
        _OnNavigateToModule( _activeDocIndex, insertAt );
        statusBar( )->showMessage( QStringLiteral( "Imported %1 into %2." ).arg( tr( "%n module(s)", "", count ), doc->GetDisplayName( ) ), 4000 );
    }

    void MainWindow::_OnReplaceModule( ) {
        int            docIdx { -1 };
        int            modIdx { -1 };
        RecordLocation selLoc;
        if ( !_ResolveTargetModule( docIdx, modIdx, selLoc ) ) {
            return;
        }
        OmfDocument* const doc { _workspace->GetDocument( docIdx ) };
        if ( ( doc == nullptr ) || ( modIdx < 0 ) || ( static_cast<std::size_t>( modIdx ) >= doc->GetFile( ).GetModules( ).size( ) ) ) {
            return;
        }

        QString const path {
            QFileDialog::getOpenFileName(
                this,
                QStringLiteral( "Select Replacement OMF Object Module" ),
                QString { },
                QStringLiteral( "OMF Object Files (*.obj);;All Files (*)" )
            )
        };
        if ( path.isEmpty( ) ) {
            return;
        }

        QString err;
        auto mods { LibArchiveOps::LoadModulesFromFile( path, _workspace->GetDisplaySettings( ).checksumLoadPolicy, &err ) };
        if ( mods.empty( ) ) {
            QMessageBox::warning( this, QStringLiteral( "Replace Module Failed" ), QStringLiteral( "%1\n\n%2" ).arg( QDir::toNativeSeparators( path ), err ) );
            return;
        }

        QString const oldName { ResolveModuleDisplayName( doc->GetFile( ).GetModules( )[static_cast<std::size_t>( modIdx )], static_cast<std::size_t>( modIdx ), _workspace->GetDisplaySettings( ).codePage ) };
        doc->GetUndoStack( ).Push(
            std::make_unique<ReplaceModuleCommand>( doc, modIdx, std::move( mods.front( ) ), QStringLiteral( "Replace Module '%1'" ).arg( oldName ) )
        );
        _workspace->NotifyDocumentChanged( docIdx );
        _OnNavigateToModule( docIdx, modIdx );
        statusBar( )->showMessage( QStringLiteral( "Replaced module #%1 with %2." ).arg( modIdx ).arg( QFileInfo( path ).fileName( ) ), 4000 );
    }

    void MainWindow::_OnRemoveModule( ) {
        int            docIdx { -1 };
        int            modIdx { -1 };
        RecordLocation selLoc;
        if ( !_ResolveTargetModule( docIdx, modIdx, selLoc ) ) {
            return;
        }
        OmfDocument* const doc { _workspace->GetDocument( docIdx ) };
        if ( ( doc == nullptr ) || ( modIdx < 0 ) || ( static_cast<std::size_t>( modIdx ) >= doc->GetFile( ).GetModules( ).size( ) ) ) {
            return;
        }

        QString const modName { ResolveModuleDisplayName( doc->GetFile( ).GetModules( )[static_cast<std::size_t>( modIdx )], static_cast<std::size_t>( modIdx ), _workspace->GetDisplaySettings( ).codePage ) };
        doc->GetUndoStack( ).Push(
            std::make_unique<RemoveModuleCommand>( doc, modIdx, QStringLiteral( "Remove Module '%1'" ).arg( modName ) )
        );
        _workspace->NotifyDocumentChanged( docIdx );

        int const remaining { static_cast<int>( doc->GetFile( ).GetModules( ).size( ) ) };
        _OnNavigateToModule( docIdx, remaining > 0 ? std::min( modIdx, remaining - 1 ) : -1 );
        statusBar( )->showMessage( QStringLiteral( "Removed module '%1'." ).arg( modName ), 4000 );
    }

    void MainWindow::_OnMoveModule( int const delta ) {
        int            docIdx { -1 };
        int            modIdx { -1 };
        RecordLocation selLoc;
        if ( !_ResolveTargetModule( docIdx, modIdx, selLoc ) ) {
            return;
        }
        OmfDocument* const doc { _workspace->GetDocument( docIdx ) };
        if ( doc == nullptr ) {
            return;
        }
        int const count  { static_cast<int>( doc->GetFile( ).GetModules( ).size( ) ) };
        int const target { modIdx + delta };
        if ( ( modIdx < 0 ) || ( target < 0 ) || ( target >= count ) ) {
            return;
        }

        QString const cmdText { delta < 0 ? QStringLiteral( "Move Module Up" ) : QStringLiteral( "Move Module Down" ) };
        doc->GetUndoStack( ).Push( std::make_unique<MoveModuleCommand>( doc, modIdx, target, cmdText ) );
        _workspace->NotifyDocumentChanged( docIdx );
        _OnNavigateToModule( docIdx, target );
    }

    void MainWindow::_OnExtractModule( ) {
        int            docIdx { -1 };
        int            modIdx { -1 };
        RecordLocation selLoc;
        if ( !_ResolveTargetModule( docIdx, modIdx, selLoc ) ) {
            return;
        }
        OmfDocument const* const doc { _workspace->GetDocument( docIdx ) };
        if ( ( doc == nullptr ) || ( modIdx < 0 ) || ( static_cast<std::size_t>( modIdx ) >= doc->GetFile( ).GetModules( ).size( ) ) ) {
            return;
        }

        auto const&   mod      { doc->GetFile( ).GetModules( )[static_cast<std::size_t>( modIdx )] };
        QString const stem     { LibArchiveOps::SanitizeModuleStem( mod.GetModuleName( ).value_or( "" ), static_cast<std::size_t>( modIdx ) + 1u, false ) };
        QString const destPath {
            QFileDialog::getSaveFileName(
                this,
                QStringLiteral( "Extract Module to .OBJ File" ),
                stem + QStringLiteral( ".obj" ),
                QStringLiteral( "OMF Object Files (*.obj);;All Files (*)" )
            )
        };
        if ( destPath.isEmpty( ) ) {
            return;
        }

        QString err;
        if ( !LibArchiveOps::ExtractModuleToFile( mod, destPath, doc->GetSaveChecksumPolicy( ), &err ) ) {
            QMessageBox::critical( this, QStringLiteral( "Extract Module Failed" ), err );
            return;
        }
        statusBar( )->showMessage( QStringLiteral( "Extracted module to %1" ).arg( QDir::toNativeSeparators( destPath ) ), 4000 );
    }

    void MainWindow::_OnExplodeArchive( ) {
        OmfDocument const* const doc { _workspace->GetDocument( _activeDocIndex ) };
        if ( ( doc == nullptr ) || doc->GetFile( ).GetModules( ).empty( ) ) {
            return;
        }

        QString const outputDir {
            QFileDialog::getExistingDirectory(
                this,
                QStringLiteral( "Select Output Folder for Exploded .OBJ Modules" ),
                QFileInfo( doc->GetFilePath( ) ).absolutePath( )
            )
        };
        if ( outputDir.isEmpty( ) ) {
            return;
        }

        std::vector<QString> written;
        QString              err;
        if ( !LibArchiveOps::ExplodeArchiveToDirectory( *doc, outputDir, false, &written, &err ) ) {
            QMessageBox::critical( this, QStringLiteral( "Explode Archive Failed" ), err );
            return;
        }

        QMessageBox::information(
            this,
            QStringLiteral( "Archive Exploded" ),
            QStringLiteral( "Extracted %1 from '%2' into:\n%3" )
                .arg( tr( "%n module(s)", "", static_cast<int>( written.size( ) ) ), doc->GetDisplayName( ), QDir::toNativeSeparators( outputDir ) )
        );
    }

    void MainWindow::_OnRenameSymbol( QByteArray const& initialRawName ) {
        if ( _workspace->GetDocumentCount( ) == 0 ) {
            return;
        }
        int            docIdx { _activeDocIndex };
        int            modIdx { -1 };
        RecordLocation selLoc;
        _ResolveTargetModule( docIdx, modIdx, selLoc );
        if ( docIdx < 0 ) {
            docIdx = _activeDocIndex;
        }

        std::string_view const initSv {
            initialRawName.isEmpty( )
                ? std::string_view { }
                : std::string_view { initialRawName.constData( ), static_cast<std::size_t>( initialRawName.size( ) ) }
        };

        SymbolRenameDialog dlg( _workspace, docIdx, modIdx, initSv, this );
        if ( dlg.exec( ) != QDialog::Accepted ) {
            return;
        }

        RenamePlan const& plan { dlg.GetPlan( ) };
        int const modified { SymbolRenamer::ApplyPlan( *_workspace, plan ) };
        if ( modified > 0 ) {
            if ( selLoc.IsValid( ) ) {
                _OnNavigateToLocation( selLoc );
            } else {
                _OnTreeSelectionChanged( );
            }
            statusBar( )->showMessage(
                QStringLiteral( "Renamed '%1' -> '%2' across %3 in %4." )
                    .arg(
                        plan.oldDisplayName,
                        plan.newDisplayName,
                        tr( "%n record(s)", "", modified ),
                        tr( "%n file(s)",   "", plan.GetAffectedDocumentCount( ) )
                    ),
                5000
            );
        }
    }

    void MainWindow::_OnCloseCurrentDocument( ) {
        if ( _activeDocIndex < 0 ) {
            return;
        }
        if ( !_ConfirmSaveBeforeClose( _activeDocIndex ) ) {
            return;
        }
        _workspace->CloseDocument( _activeDocIndex );
        _activeDocIndex = -1;
        _inspector->Clear( );
        _hexWidget->Clear( );
        _UpdateWindowTitle( );
        _UpdateActionStates( );
    }

    void MainWindow::_OnCloseAllDocuments( ) {
        for ( int d { }, limit { _workspace->GetDocumentCount( ) }; d < limit; ++d ) {
            if ( !_ConfirmSaveBeforeClose( d ) ) {
                return;
            }
        }
        _workspace->CloseAll( );
        _inspector->Clear( );
        _hexWidget->Clear( );
        _activeDocIndex = -1;
        _UpdateWindowTitle( );
        _UpdateActionStates( );
    }

    void MainWindow::_OnUndo( ) {
        OmfDocument* const doc { _workspace->GetDocument( _activeDocIndex ) };
        if ( ( doc == nullptr ) || !doc->GetUndoStack( ).CanUndo( ) ) {
            return;
        }
        RecordLocation const prevLoc { _GetSelectedRecordLocation( ) };
        doc->GetUndoStack( ).Undo( );
        _workspace->NotifyDocumentChanged( _activeDocIndex );
        if ( prevLoc.IsValid( ) && ( doc->GetRecordAt( prevLoc ) != nullptr ) ) {
            _OnNavigateToLocation( prevLoc );
        } else {
            _OnNavigateToModule( _activeDocIndex, prevLoc.moduleIndex );
        }
    }

    void MainWindow::_OnRedo( ) {
        OmfDocument* const doc { _workspace->GetDocument( _activeDocIndex ) };
        if ( ( doc == nullptr ) || !doc->GetUndoStack( ).CanRedo( ) ) {
            return;
        }
        RecordLocation const prevLoc { _GetSelectedRecordLocation( ) };
        doc->GetUndoStack( ).Redo( );
        _workspace->NotifyDocumentChanged( _activeDocIndex );
        if ( prevLoc.IsValid( ) && ( doc->GetRecordAt( prevLoc ) != nullptr ) ) {
            _OnNavigateToLocation( prevLoc );
        } else {
            _OnNavigateToModule( _activeDocIndex, prevLoc.moduleIndex );
        }
    }

    void MainWindow::_OnAddRecord( ) {
        int            docIdx { -1 };
        int            modIdx { -1 };
        RecordLocation selLoc;
        if ( !_ResolveTargetModule( docIdx, modIdx, selLoc ) ) {
            return;
        }
        OmfDocument* const doc { _workspace->GetDocument( docIdx ) };
        if ( doc == nullptr ) {
            return;
        }

        bool const      hasModRecord { selLoc.IsValid( ) && !selLoc.isLeading && !selLoc.isTrailing && ( selLoc.moduleIndex == modIdx ) };
        AddRecordDialog dlg( hasModRecord, this );
        if ( dlg.exec( ) != QDialog::Accepted ) {
            return;
        }

        Omf::RecordType const recType { dlg.GetSelectedRecordType( ) };
        auto                  newRec  { RecordFactory::CreateDefaultRecord( recType ) };
        if ( !newRec ) {
            return;
        }

        auto const& mod      { doc->GetFile( ).GetModules( )[static_cast<std::size_t>( modIdx )] };
        int const   recCount { static_cast<int>( mod.GetRecords( ).size( ) ) };
        int         insertAt { recCount };
        if ( hasModRecord ) {
            switch ( dlg.GetInsertPosition( ) ) {
                case AddRecordDialog::InsertPosition::BeforeSelection: insertAt = selLoc.recordIndex;     break;
                case AddRecordDialog::InsertPosition::AfterSelection:  insertAt = selLoc.recordIndex + 1; break;
                case AddRecordDialog::InsertPosition::AppendToModule:  insertAt = recCount;               break;
            }
        }
        insertAt = std::clamp( insertAt, 0, recCount );

        auto const plan { IndexRenumberer::PlanForInsert( mod, static_cast<std::size_t>( insertAt ), *newRec ) };
        RenumberDecision decision { RenumberDecision::LeaveRaw };
        if ( plan.has_value( ) && plan->HasAnyChanges( ) ) {
            decision = _AskIndexRenumbering( *plan );
            if ( decision == RenumberDecision::Cancel ) {
                return;
            }
        }

        std::string_view const typeName { GetRecordTypeName( recType ) };
        QString const          cmdText  { QStringLiteral( "Add %1" ).arg( QString::fromLatin1( typeName.data( ), static_cast<qsizetype>( typeName.size( ) ) ) ) };

        UndoStack& stack { doc->GetUndoStack( ) };
        stack.BeginMacro( cmdText );
        if ( ( decision == RenumberDecision::AutoRenumber ) && plan.has_value( ) ) {
            IndexRenumberer::ApplyPlan( *doc, docIdx, modIdx, *plan );
        }
        stack.Push( std::make_unique<InsertRecordCommand>( doc, modIdx, insertAt, std::move( newRec ), cmdText ) );
        stack.EndMacro( );

        _workspace->NotifyDocumentChanged( docIdx );
        _OnNavigateToLocation( RecordLocation { docIdx, modIdx, insertAt, false, false } );
    }

    void MainWindow::_OnDuplicateRecord( ) {
        RecordLocation const selLoc { _GetSelectedRecordLocation( ) };
        if ( !selLoc.IsValid( ) || selLoc.isLeading || selLoc.isTrailing || ( selLoc.moduleIndex < 0 ) ) {
            return;
        }
        OmfDocument* const doc { _workspace->GetDocument( selLoc.documentIndex ) };
        if ( doc == nullptr ) {
            return;
        }
        Omf::OmfRecord const* const orig { doc->GetRecordAt( selLoc ) };
        if ( orig == nullptr ) {
            return;
        }

        auto        cloned   { orig->Clone( ) };
        cloned->MarkDirty( );
        int const   insertAt { selLoc.recordIndex + 1 };
        auto const& mod      { doc->GetFile( ).GetModules( )[static_cast<std::size_t>( selLoc.moduleIndex )] };
        auto const  plan     { IndexRenumberer::PlanForInsert( mod, static_cast<std::size_t>( insertAt ), *cloned ) };

        RenumberDecision decision { RenumberDecision::LeaveRaw };
        if ( plan.has_value( ) && plan->HasAnyChanges( ) ) {
            decision = _AskIndexRenumbering( *plan );
            if ( decision == RenumberDecision::Cancel ) {
                return;
            }
        }

        std::string_view const typeName { GetRecordTypeName( orig->GetRecordType( ) ) };
        QString const          cmdText  { QStringLiteral( "Duplicate %1" ).arg( QString::fromLatin1( typeName.data( ), static_cast<qsizetype>( typeName.size( ) ) ) ) };

        UndoStack& stack { doc->GetUndoStack( ) };
        stack.BeginMacro( cmdText );
        if ( ( decision == RenumberDecision::AutoRenumber ) && plan.has_value( ) ) {
            IndexRenumberer::ApplyPlan( *doc, selLoc.documentIndex, selLoc.moduleIndex, *plan );
        }
        stack.Push( std::make_unique<InsertRecordCommand>( doc, selLoc.moduleIndex, insertAt, std::move( cloned ), cmdText ) );
        stack.EndMacro( );

        _workspace->NotifyDocumentChanged( selLoc.documentIndex );
        _OnNavigateToLocation( RecordLocation { selLoc.documentIndex, selLoc.moduleIndex, insertAt, false, false } );
    }

    void MainWindow::_OnDeleteRecord( ) {
        RecordLocation const selLoc { _GetSelectedRecordLocation( ) };
        if ( !selLoc.IsValid( ) || selLoc.isLeading || selLoc.isTrailing || ( selLoc.moduleIndex < 0 ) ) {
            return;
        }
        OmfDocument* const doc { _workspace->GetDocument( selLoc.documentIndex ) };
        if ( doc == nullptr ) {
            return;
        }
        Omf::OmfRecord const* const orig { doc->GetRecordAt( selLoc ) };
        if ( orig == nullptr ) {
            return;
        }

        auto const& mod  { doc->GetFile( ).GetModules( )[static_cast<std::size_t>( selLoc.moduleIndex )] };
        auto const  plan { IndexRenumberer::PlanForRemove( mod, static_cast<std::size_t>( selLoc.recordIndex ) ) };

        RenumberDecision decision { RenumberDecision::LeaveRaw };
        if ( plan.has_value( ) && plan->HasAnyChanges( ) ) {
            decision = _AskIndexRenumbering( *plan );
            if ( decision == RenumberDecision::Cancel ) {
                return;
            }
        }

        std::string_view const typeName { GetRecordTypeName( orig->GetRecordType( ) ) };
        QString const          cmdText  { QStringLiteral( "Delete %1" ).arg( QString::fromLatin1( typeName.data( ), static_cast<qsizetype>( typeName.size( ) ) ) ) };

        UndoStack& stack { doc->GetUndoStack( ) };
        stack.BeginMacro( cmdText );
        stack.Push( std::make_unique<RemoveRecordCommand>( doc, selLoc.moduleIndex, selLoc.recordIndex, cmdText ) );
        if ( ( decision == RenumberDecision::AutoRenumber ) && plan.has_value( ) ) {
            IndexRenumberer::ApplyPlan( *doc, selLoc.documentIndex, selLoc.moduleIndex, *plan );
        }
        stack.EndMacro( );

        _workspace->NotifyDocumentChanged( selLoc.documentIndex );

        int const remaining { static_cast<int>( doc->GetFile( ).GetModules( )[static_cast<std::size_t>( selLoc.moduleIndex )].GetRecords( ).size( ) ) };
        if ( remaining > 0 ) {
            int const nextRec { std::min( selLoc.recordIndex, remaining - 1 ) };
            _OnNavigateToLocation( RecordLocation { selLoc.documentIndex, selLoc.moduleIndex, nextRec, false, false } );
        } else {
            _OnNavigateToModule( selLoc.documentIndex, selLoc.moduleIndex );
        }
    }

    void MainWindow::_OnMoveRecord( int const delta ) {
        RecordLocation const selLoc { _GetSelectedRecordLocation( ) };
        if ( !selLoc.IsValid( ) || selLoc.isLeading || selLoc.isTrailing || ( selLoc.moduleIndex < 0 ) ) {
            return;
        }
        OmfDocument* const doc { _workspace->GetDocument( selLoc.documentIndex ) };
        if ( doc == nullptr ) {
            return;
        }
        auto const& mod      { doc->GetFile( ).GetModules( )[static_cast<std::size_t>( selLoc.moduleIndex )] };
        int const   recCount { static_cast<int>( mod.GetRecords( ).size( ) ) };
        int const   target   { selLoc.recordIndex + delta };
        if ( ( target < 0 ) || ( target >= recCount ) ) {
            return;
        }

        auto const plan { IndexRenumberer::PlanForMove( mod, static_cast<std::size_t>( selLoc.recordIndex ), static_cast<std::size_t>( target ) ) };
        RenumberDecision decision { RenumberDecision::LeaveRaw };
        if ( plan.has_value( ) && plan->HasAnyChanges( ) ) {
            decision = _AskIndexRenumbering( *plan );
            if ( decision == RenumberDecision::Cancel ) {
                return;
            }
        }

        QString const cmdText { delta < 0 ? QStringLiteral( "Move Record Up" ) : QStringLiteral( "Move Record Down" ) };
        UndoStack&    stack   { doc->GetUndoStack( ) };
        stack.BeginMacro( cmdText );
        stack.Push( std::make_unique<MoveRecordCommand>( doc, selLoc.moduleIndex, selLoc.recordIndex, target, cmdText ) );
        if ( ( decision == RenumberDecision::AutoRenumber ) && plan.has_value( ) ) {
            IndexRenumberer::ApplyPlan( *doc, selLoc.documentIndex, selLoc.moduleIndex, *plan );
        }
        stack.EndMacro( );

        _workspace->NotifyDocumentChanged( selLoc.documentIndex );
        _OnNavigateToLocation( RecordLocation { selLoc.documentIndex, selLoc.moduleIndex, target, false, false } );
    }

    void MainWindow::_OnDiffAgainstOriginal( ) {
        if ( _workspace->GetDocument( _activeDocIndex ) == nullptr ) {
            return;
        }
        DiffDialog dlg( _workspace, DiffDialog::CompareMode::AgainstOriginal, _activeDocIndex, this );
        dlg.exec( );
    }

    void MainWindow::_OnCompareFilesOrModules( ) {
        if ( _workspace->GetDocumentCount( ) == 0 ) {
            return;
        }
        DiffDialog::CompareMode const defaultMode {
            ( _workspace->GetDocumentCount( ) > 1 ) ? DiffDialog::CompareMode::TwoFiles : DiffDialog::CompareMode::TwoModules
        };
        DiffDialog dlg( _workspace, defaultMode, _activeDocIndex, this );
        dlg.exec( );
    }

    void MainWindow::_OnRepairAllChecksums( ) {
        OmfDocument* const doc { _workspace->GetDocument( _activeDocIndex ) };
        if ( doc == nullptr ) {
            return;
        }

        RecordLocation const prevLoc { _GetSelectedRecordLocation( ) };
        int                  repairedCount { };

        auto repairOne = [&]( RecordLocation const& loc ) {
            Omf::OmfRecord const* const rec { doc->GetRecordAt( loc ) };
            if ( rec == nullptr ) {
                return;
            }
            Omf::RecordType const rt { rec->GetRecordType( ) };
            if ( ( rt == Omf::RecordType::MsLibHeader ) || ( rt == Omf::RecordType::MsLibEnd ) ) {
                return;
            }
            if ( rec->HasValidChecksum( ) ) {
                return;
            }
            auto repaired { Omf::OmfFile::ParseRecord( rt, rec->GetRawPayload( ), rec->ComputeChecksum( ), true, 0u ) };
            repaired->MarkDirty( );
            doc->GetUndoStack( ).Push(
                std::make_unique<ModifyRecordCommand>( doc, loc, std::move( repaired ), QStringLiteral( "Repair Checksum" ) )
            );
            ++repairedCount;
        };

        UndoStack& stack { doc->GetUndoStack( ) };
        stack.BeginMacro( QStringLiteral( "Repair All Checksums" ) );

        auto const& file { doc->GetFile( ) };
        for ( std::size_t i { }, limit { file.GetLeadingRecords( ).size( ) }; i < limit; ++i ) {
            repairOne( RecordLocation { _activeDocIndex, -1, static_cast<int>( i ), true, false } );
        }
        for ( std::size_t m { }, modLimit { file.GetModules( ).size( ) }; m < modLimit; ++m ) {
            auto const recs { file.GetModules( )[m].GetRecords( ) };
            for ( std::size_t r { }, recLimit { recs.size( ) }; r < recLimit; ++r ) {
                repairOne( RecordLocation { _activeDocIndex, static_cast<int>( m ), static_cast<int>( r ), false, false } );
            }
        }
        for ( std::size_t i { }, limit { file.GetTrailingRecords( ).size( ) }; i < limit; ++i ) {
            repairOne( RecordLocation { _activeDocIndex, -1, static_cast<int>( i ), false, true } );
        }

        stack.EndMacro( );

        if ( repairedCount == 0 ) {
            statusBar( )->showMessage( QStringLiteral( "All record checksums in %1 are already valid." ).arg( doc->GetDisplayName( ) ), 4000 );
            return;
        }

        _workspace->NotifyDocumentChanged( _activeDocIndex );
        if ( prevLoc.IsValid( ) ) {
            _OnNavigateToLocation( prevLoc );
        } else {
            _OnTreeSelectionChanged( );
        }
        statusBar( )->showMessage(
            QStringLiteral( "Repaired %1 in %2." ).arg( tr( "%n bad checksum(s)", "", repairedCount ), doc->GetDisplayName( ) ),
            4000
        );
    }

    void MainWindow::_OnTreeSelectionChanged( ) {
        QModelIndex const proxyIdx { _treeView->currentIndex( ) };
        if ( !proxyIdx.isValid( ) ) {
            _inspector->Clear( );
            _hexWidget->Clear( );
            _UpdateWindowTitle( );
            _UpdateActionStates( );
            return;
        }

        QModelIndex const srcIdx { _treeProxy->mapToSource( proxyIdx ) };
        auto const        kind   { srcIdx.data( WorkspaceTreeModel::NodeKindRole ).value<WorkspaceNodeKind>( ) };
        int const         docIdx { srcIdx.data( WorkspaceTreeModel::DocumentIndexRole ).toInt( ) };
        _activeDocIndex = docIdx;

        OmfDocument const* const doc { _workspace->GetDocument( docIdx ) };
        if ( doc == nullptr ) {
            _inspector->Clear( );
            _hexWidget->Clear( );
            _UpdateWindowTitle( );
            _UpdateActionStates( );
            return;
        }

        DisplaySettings const& settings { _workspace->GetDisplaySettings( ) };

        switch ( kind ) {
            case WorkspaceNodeKind::Document: {
                _inspector->ShowDecodedRecord( RecordSchema::DecodeDocumentOverview( *doc, settings ) );
                _hexWidget->Clear( );
                break;
            }
            case WorkspaceNodeKind::Module: {
                int const modIdx { srcIdx.data( WorkspaceTreeModel::ModuleIndexRole ).toInt( ) };
                _inspector->ShowDecodedRecord( RecordSchema::DecodeModuleOverview( *doc, docIdx, modIdx, settings ) );
                _hexWidget->Clear( );
                break;
            }
            case WorkspaceNodeKind::Record: {
                RecordLocation const loc { srcIdx.data( WorkspaceTreeModel::RecordLocationRole ).value<RecordLocation>( ) };
                _inspector->ShowDecodedRecord( RecordSchema::DecodeRecord( *doc, loc, settings ), loc );
                _hexWidget->ShowRecord( loc, doc->GetRecordAt( loc ), doc->ComputeRecordOffset( loc ), settings );
                break;
            }
            case WorkspaceNodeKind::MsLibDictionary: {
                _inspector->ShowDecodedRecord( RecordSchema::DecodeMsLibDictionary( *doc, docIdx, settings ) );
                _hexWidget->ShowRawBlock(
                    QStringLiteral( "MS-DOS .LIB Hashed Dictionary" ),
                    doc->GetFile( ).GetTrailingLibraryDictionary( ),
                    doc->ComputeMsLibDictionaryOffset( ),
                    settings
                );
                break;
            }
            default: {
                _inspector->Clear( );
                _hexWidget->Clear( );
                break;
            }
        }

        _UpdateWindowTitle( );
        _UpdateActionStates( );
    }

    void MainWindow::_OnTreeContextMenu( QPoint const& pos ) {
        QModelIndex const proxyIdx { _treeView->indexAt( pos ) };
        if ( !proxyIdx.isValid( ) ) {
            return;
        }
        _treeView->setCurrentIndex( proxyIdx );

        QModelIndex const srcIdx { _treeProxy->mapToSource( proxyIdx ) };
        auto const        kind   { srcIdx.data( WorkspaceTreeModel::NodeKindRole ).value<WorkspaceNodeKind>( ) };
        int const         docIdx { srcIdx.data( WorkspaceTreeModel::DocumentIndexRole ).toInt( ) };

        QMenu menu( this );
        if ( kind == WorkspaceNodeKind::Document ) {
            menu.addAction( QStringLiteral( "Save" ),       this, [this, docIdx]( ) { _SaveDocument( docIdx, false ); } );
            menu.addAction( QStringLiteral( "Save As..." ), this, [this, docIdx]( ) { _SaveDocument( docIdx, true  ); } );
            menu.addAction( QStringLiteral( "Export Record Dump..." ), this, &MainWindow::_OnExportDumpDialog );
            menu.addSeparator( );
            menu.addAction( _importModAct );
            menu.addAction( _explodeLibAct );
            menu.addAction( QStringLiteral( "Add Record..." ), this, &MainWindow::_OnAddRecord );
            menu.addSeparator( );
            menu.addAction( QStringLiteral( "Close File" ), this, [this, docIdx]( ) {
                if ( !_ConfirmSaveBeforeClose( docIdx ) ) {
                    return;
                }
                _workspace->CloseDocument( docIdx );
                _inspector->Clear( );
                _hexWidget->Clear( );
            } );
            menu.exec( _treeView->viewport( )->mapToGlobal( pos ) );
        } else if ( kind == WorkspaceNodeKind::Module ) {
            menu.addAction( QStringLiteral( "Add Record..." ), this, &MainWindow::_OnAddRecord );
            menu.addSeparator( );
            menu.addAction( _extractModAct );
            menu.addAction( _replaceModAct );
            menu.addAction( _moveModUpAct );
            menu.addAction( _moveModDownAct );
            menu.addAction( _removeModAct );
            menu.exec( _treeView->viewport( )->mapToGlobal( pos ) );
        } else if ( kind == WorkspaceNodeKind::Record ) {
            RecordLocation const loc { srcIdx.data( WorkspaceTreeModel::RecordLocationRole ).value<RecordLocation>( ) };
            if ( !loc.isLeading && !loc.isTrailing && ( loc.moduleIndex >= 0 ) ) {
                menu.addAction( _addRecordAct );
                menu.addAction( _dupRecordAct );
                menu.addAction( _delRecordAct );
                menu.addSeparator( );
                menu.addAction( _moveUpAct );
                menu.addAction( _moveDownAct );
                menu.exec( _treeView->viewport( )->mapToGlobal( pos ) );
            }
        }
    }

    void MainWindow::_OnNavigateToLocation( RecordLocation const& loc ) {
        if ( !loc.IsValid( ) ) {
            return;
        }
        QModelIndex const srcIdx { _treeModel->FindIndexForLocation( loc ) };
        if ( !srcIdx.isValid( ) ) {
            return;
        }
        if ( !_treeFilterEdit->text( ).isEmpty( ) ) {
            _treeFilterEdit->clear( );
        }
        QModelIndex const proxyIdx { _treeProxy->mapFromSource( srcIdx ) };
        if ( proxyIdx.isValid( ) ) {
            _treeView->scrollTo( proxyIdx );
            if ( _treeView->currentIndex( ) == proxyIdx ) {
                _OnTreeSelectionChanged( );
            } else {
                _treeView->setCurrentIndex( proxyIdx );
            }
        }
    }

    void MainWindow::_OnNavigateToModule( int const docIndex, int const moduleIndex ) {
        if ( docIndex < 0 ) {
            return;
        }
        QModelIndex const srcIdx {
            ( moduleIndex >= 0 )
                ? _treeModel->FindIndexForModule( docIndex, moduleIndex )
                : _treeModel->FindIndexForDocument( docIndex )
        };
        if ( !srcIdx.isValid( ) ) {
            return;
        }
        if ( !_treeFilterEdit->text( ).isEmpty( ) ) {
            _treeFilterEdit->clear( );
        }
        QModelIndex const proxyIdx { _treeProxy->mapFromSource( srcIdx ) };
        if ( proxyIdx.isValid( ) ) {
            _treeView->scrollTo( proxyIdx );
            if ( _treeView->currentIndex( ) == proxyIdx ) {
                _OnTreeSelectionChanged( );
            } else {
                _treeView->setCurrentIndex( proxyIdx );
            }
        }
    }

    void MainWindow::_OnRecordModified( RecordLocation const& loc ) {
        if ( loc.IsValid( ) ) {
            _OnNavigateToLocation( loc );
        } else {
            _OnTreeSelectionChanged( );
        }
        _UpdateStatusBar( );
        _UpdateWindowTitle( );
        _UpdateActionStates( );
    }

    void MainWindow::_OnDisplaySettingsChanged( ) {
        _hexWidget->SetCodePage( _workspace->GetDisplaySettings( ).codePage );
        _OnTreeSelectionChanged( );
    }

    void MainWindow::_OnAboutDialog( ) {
        QMessageBox::about(
            this,
            QStringLiteral( "About OMF Explorer" ),
            QStringLiteral(
                "<h3>OMF Explorer</h3>"
                "<p>16-bit and 32-bit OMF (.obj / .lib) inspector and low-level editor built with C++20, Qt 6 Widgets, and <code>libomf</code>.</p>"
                "<p>Copyright &copy; Zive Technology Research 2026 (BSD 2-Clause License).</p>"
            )
        );
    }

    void MainWindow::closeEvent( QCloseEvent* const event ) {
        for ( int d { }, limit { _workspace->GetDocumentCount( ) }; d < limit; ++d ) {
            if ( !_ConfirmSaveBeforeClose( d ) ) {
                event->ignore( );
                return;
            }
        }
        _SaveSettings( );
        QMainWindow::closeEvent( event );
    }

    void MainWindow::dragEnterEvent( QDragEnterEvent* const event ) {
        if ( event->mimeData( )->hasUrls( ) ) {
            event->acceptProposedAction( );
        }
    }

    void MainWindow::dropEvent( QDropEvent* const event ) {
        QStringList paths;
        for ( QUrl const& url : event->mimeData( )->urls( ) ) {
            if ( url.isLocalFile( ) ) {
                paths.append( url.toLocalFile( ) );
            }
        }
        if ( !paths.isEmpty( ) ) {
            OpenFiles( paths );
        }
    }

} // namespace OmfExplorer
