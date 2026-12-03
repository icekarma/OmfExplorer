#include "ui/MainWindow.h"

#include "core/RecordSchema.h"
#include "ui/HexViewWidget.h"
#include "ui/RecordInspectorWidget.h"
#include "ui/SymbolCatalogWidget.h"

#include <QAction>
#include <QActionGroup>
#include <QCloseEvent>
#include <QComboBox>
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
        resize( 1400, 900 );
        setAcceptDrops( true );
        setDockNestingEnabled( true );

        _workspace = new OmfWorkspace( this );
        _treeModel = new WorkspaceTreeModel( _workspace, this );
        _treeProxy = new QSortFilterProxyModel( this );
        _treeProxy->setSourceModel( _treeModel );
        _treeProxy->setFilterCaseSensitivity( Qt::CaseInsensitive );
        _treeProxy->setFilterKeyColumn( -1 );
        _treeProxy->setRecursiveFilteringEnabled( true );

        _inspector = new RecordInspectorWidget( this );
        setCentralWidget( _inspector );

        _SetupDocks( );
        _SetupMenusAndToolbar( );

        _statusSummary = new QLabel( QStringLiteral( "Ready" ), this );
        statusBar( )->addPermanentWidget( _statusSummary );

        connect( _inspector,     &RecordInspectorWidget::NavigateToLocation, this, &MainWindow::_OnNavigateToLocation );
        connect( _catalogWidget, &SymbolCatalogWidget::NavigateToLocation,   this, &MainWindow::_OnNavigateToLocation );

        connect( _workspace, &OmfWorkspace::DocumentAdded,          this, &MainWindow::_UpdateStatusBar );
        connect( _workspace, &OmfWorkspace::DocumentRemoved,        this, &MainWindow::_UpdateStatusBar );
        connect( _workspace, &OmfWorkspace::WorkspaceReset,         this, &MainWindow::_UpdateStatusBar );
        connect( _workspace, &OmfWorkspace::DisplaySettingsChanged, this, &MainWindow::_OnDisplaySettingsChanged );

        _RestoreSettings( );
        _UpdateStatusBar( );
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

        // Bottom dock: Synchronized Hex Viewer
        _hexDock = new QDockWidget( QStringLiteral( "Hex View" ), this );
        _hexDock->setObjectName( QStringLiteral( "HexViewDock" ) );
        _hexWidget = new HexDockWidget( _hexDock );
        _hexDock->setWidget( _hexWidget );
        addDockWidget( Qt::BottomDockWidgetArea, _hexDock );

        // Right/Bottom dock: Workspace Symbol Catalog & XRefs
        _catalogDock = new QDockWidget( QStringLiteral( "Symbol Catalog & XRefs" ), this );
        _catalogDock->setObjectName( QStringLiteral( "SymbolCatalogDock" ) );
        _catalogWidget = new SymbolCatalogWidget( _workspace, _catalogDock );
        _catalogDock->setWidget( _catalogWidget );
        addDockWidget( Qt::RightDockWidgetArea, _catalogDock );
    }

    void MainWindow::_SetupMenusAndToolbar( ) {
        // File menu
        QMenu* const fileMenu { menuBar( )->addMenu( QStringLiteral( "&File" ) ) };

        QAction* const openAct { fileMenu->addAction( QStringLiteral( "&Open..." ), QKeySequence::Open, this, &MainWindow::_OnOpenFileDialog ) };
        _recentFilesMenu = fileMenu->addMenu( QStringLiteral( "Open &Recent" ) );
        fileMenu->addSeparator( );
        fileMenu->addAction( QStringLiteral( "&Close Active File" ), QKeySequence::Close, this, &MainWindow::_OnCloseCurrentDocument );
        fileMenu->addAction( QStringLiteral( "Close &All Files" ), this, [this]( ) {
            _workspace->CloseAll( );
            _inspector->Clear( );
            _hexWidget->Clear( );
            _activeDocIndex = -1;
        } );
        fileMenu->addSeparator( );
        fileMenu->addAction( QStringLiteral( "E&xit" ), QKeySequence::Quit, this, &QWidget::close );

        // View menu
        QMenu* const viewMenu { menuBar( )->addMenu( QStringLiteral( "&View" ) ) };
        viewMenu->addAction( _explorerDock->toggleViewAction( ) );
        viewMenu->addAction( _hexDock->toggleViewAction( ) );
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

        // Options menu (Demangle options & Checksum load policy)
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

        // Help menu
        QMenu* const helpMenu { menuBar( )->addMenu( QStringLiteral( "&Help" ) ) };
        helpMenu->addAction( QStringLiteral( "&About OMF Explorer" ), this, &MainWindow::_OnAboutDialog );

        // Main Toolbar
        QToolBar* const toolbar { addToolBar( QStringLiteral( "Main Toolbar" ) ) };
        toolbar->setObjectName( QStringLiteral( "MainToolBar" ) );
        toolbar->addAction( openAct );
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
        settings.setValue( QStringLiteral( "MainWindow/Geometry" ),     saveGeometry( ) );
        settings.setValue( QStringLiteral( "MainWindow/State" ),        saveState( ) );
        settings.setValue( QStringLiteral( "Workspace/RecentFiles" ),   _recentFiles );
    }

    void MainWindow::_ResetDockLayout( ) {
        addDockWidget( Qt::LeftDockWidgetArea,   _explorerDock );
        addDockWidget( Qt::BottomDockWidgetArea, _hexDock      );
        addDockWidget( Qt::RightDockWidgetArea,  _catalogDock  );
        _explorerDock->setFloating( false );
        _hexDock->setFloating( false );
        _catalogDock->setFloating( false );
        _explorerDock->show( );
        _hexDock->show( );
        _catalogDock->show( );
    }

    void MainWindow::_RebuildRecentFilesMenu( ) {
        _recentFilesMenu->clear( );
        if ( _recentFiles.isEmpty( ) ) {
            QAction* const emptyAct { _recentFilesMenu->addAction( QStringLiteral( "(No recent files)" ) ) };
            emptyAct->setEnabled( false );
            return;
        }
        for ( QString const& path : _recentFiles ) {
            _recentFilesMenu->addAction( path, this, [this, path]( ) {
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
        std::size_t warnCount { };
        for ( int d { }; d < docCount; ++d ) {
            if ( auto const* doc { _workspace->GetDocument( d ) }; doc != nullptr ) {
                modCount  += doc->GetFile( ).GetModules( ).size( );
                recCount  += doc->GetFile( ).GetRecords( ).size( );
                warnCount += doc->GetLoadChecksumWarnings( ).size( );
            }
        }

        if ( docCount == 0 ) {
            _statusSummary->setText( QStringLiteral( "No files open" ) );
        } else {
            QString text { QStringLiteral( "%1 file(s) | %2 module(s) | %3 record(s)" ).arg( docCount ).arg( modCount ).arg( recCount ) };
            if ( warnCount > 0u ) {
                text.append( QStringLiteral( " | %1 bad checksum(s)" ).arg( warnCount ) );
            }
            _statusSummary->setText( text );
        }
    }

    void MainWindow::OpenFiles( QStringList const& filePaths ) {
        int lastOpened { -1 };
        for ( QString const& path : filePaths ) {
            QString err;
            int const idx { _workspace->OpenFile( path, &err ) };
            if ( idx < 0 ) {
                QMessageBox::warning( this, QStringLiteral( "Failed to Open OMF File" ), QStringLiteral( "%1\n\n%2" ).arg( path, err ) );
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

    void MainWindow::_OnCloseCurrentDocument( ) {
        if ( _activeDocIndex < 0 ) {
            return;
        }
        _workspace->CloseDocument( _activeDocIndex );
        _activeDocIndex = -1;
        _inspector->Clear( );
        _hexWidget->Clear( );
    }

    void MainWindow::_OnTreeSelectionChanged( ) {
        QModelIndex const proxyIdx { _treeView->currentIndex( ) };
        if ( !proxyIdx.isValid( ) ) {
            _inspector->Clear( );
            _hexWidget->Clear( );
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
                _inspector->ShowDecodedRecord( RecordSchema::DecodeRecord( *doc, loc, settings ) );
                _hexWidget->ShowRecord( doc->GetRecordAt( loc ), doc->ComputeRecordOffset( loc ), settings );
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
    }

    void MainWindow::_OnTreeContextMenu( QPoint const& pos ) {
        QModelIndex const proxyIdx { _treeView->indexAt( pos ) };
        if ( !proxyIdx.isValid( ) ) {
            return;
        }
        QModelIndex const srcIdx { _treeProxy->mapToSource( proxyIdx ) };
        auto const        kind   { srcIdx.data( WorkspaceTreeModel::NodeKindRole ).value<WorkspaceNodeKind>( ) };
        int const         docIdx { srcIdx.data( WorkspaceTreeModel::DocumentIndexRole ).toInt( ) };

        if ( kind == WorkspaceNodeKind::Document ) {
            QMenu menu( this );
            menu.addAction( QStringLiteral( "Close File" ), this, [this, docIdx]( ) {
                _workspace->CloseDocument( docIdx );
                _inspector->Clear( );
                _hexWidget->Clear( );
            } );
            menu.exec( _treeView->viewport( )->mapToGlobal( pos ) );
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
            _treeView->setCurrentIndex( proxyIdx );
            _treeView->setFocus( );
        }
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

