#include "ui/SymbolCatalogWidget.h"

#include <QCheckBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QSortFilterProxyModel>
#include <QTabWidget>
#include <QTableView>
#include <QVBoxLayout>

namespace OmfExplorer {

    SymbolCatalogWidget::SymbolCatalogWidget( OmfWorkspace* const workspace, QWidget* const parent ):
        QWidget    { parent    },
        _workspace { workspace }
    {
        auto* const layout { new QVBoxLayout( this ) };
        layout->setContentsMargins( 4, 4, 4, 4 );
        layout->setSpacing( 4 );

        auto* const filterRow { new QHBoxLayout( ) };
        _filterEdit = new QLineEdit( this );
        _filterEdit->setPlaceholderText( QStringLiteral( "Filter symbols..." ) );
        _filterEdit->setClearButtonEnabled( true );

        _excludeLocalsCheck    = new QCheckBox( QStringLiteral( "Exclude locals" ), this );
        _showUnrefExternsCheck = new QCheckBox( QStringLiteral( "Unreferenced externs" ), this );

        filterRow->addWidget( _filterEdit, 1 );
        filterRow->addWidget( _excludeLocalsCheck );
        filterRow->addWidget( _showUnrefExternsCheck );
        layout->addLayout( filterRow );

        _summaryLabel = new QLabel( QStringLiteral( "0 defined, 0 unresolved" ), this );
        layout->addWidget( _summaryLabel );

        _definedModel    = new SymbolCatalogModel( SymbolCatalogModel::Mode::Defined,    this );
        _unresolvedModel = new SymbolCatalogModel( SymbolCatalogModel::Mode::Unresolved, this );

        _definedProxy = new QSortFilterProxyModel( this );
        _definedProxy->setSourceModel( _definedModel );
        _definedProxy->setFilterCaseSensitivity( Qt::CaseInsensitive );
        _definedProxy->setFilterKeyColumn( -1 );

        _unresolvedProxy = new QSortFilterProxyModel( this );
        _unresolvedProxy->setSourceModel( _unresolvedModel );
        _unresolvedProxy->setFilterCaseSensitivity( Qt::CaseInsensitive );
        _unresolvedProxy->setFilterKeyColumn( -1 );

        auto configureTable = []( QTableView* const tv ) {
            tv->setSortingEnabled( true );
            tv->setSelectionBehavior( QAbstractItemView::SelectRows );
            tv->setSelectionMode( QAbstractItemView::SingleSelection );
            tv->setAlternatingRowColors( true );
            tv->setContextMenuPolicy( Qt::CustomContextMenu );
            tv->verticalHeader( )->setVisible( false );
            tv->verticalHeader( )->setDefaultSectionSize( 22 );
            tv->horizontalHeader( )->setStretchLastSection( true );
        };

        _definedView = new QTableView( this );
        _definedView->setModel( _definedProxy );
        configureTable( _definedView );

        _unresolvedView = new QTableView( this );
        _unresolvedView->setModel( _unresolvedProxy );
        configureTable( _unresolvedView );

        _tabs = new QTabWidget( this );
        _tabs->addTab( _definedView,    QStringLiteral( "Defined (0)"    ) );
        _tabs->addTab( _unresolvedView, QStringLiteral( "Unresolved (0)" ) );
        layout->addWidget( _tabs, 1 );

        connect( _filterEdit, &QLineEdit::textChanged, this, [this]( QString const& text ) {
            _definedProxy->setFilterFixedString( text );
            _unresolvedProxy->setFilterFixedString( text );
        } );
        connect( _excludeLocalsCheck, &QCheckBox::toggled, this, [this]( bool const checked ) {
            _options.excludeLocals = checked;
            RebuildCatalog( );
        } );
        connect( _showUnrefExternsCheck, &QCheckBox::toggled, this, [this]( bool const checked ) {
            _options.showUnreferencedExterns = checked;
            RebuildCatalog( );
        } );
        connect( _definedView,    &QTableView::doubleClicked, this, &SymbolCatalogWidget::_OnDefinedActivated    );
        connect( _unresolvedView, &QTableView::doubleClicked, this, &SymbolCatalogWidget::_OnUnresolvedActivated );
        connect( _definedView, &QTableView::customContextMenuRequested, this, [this]( QPoint const& pos ) {
            _OnTableContextMenu( _definedView, _definedProxy, _definedModel, pos );
        } );
        connect( _unresolvedView, &QTableView::customContextMenuRequested, this, [this]( QPoint const& pos ) {
            _OnTableContextMenu( _unresolvedView, _unresolvedProxy, _unresolvedModel, pos );
        } );

        if ( _workspace != nullptr ) {
            connect( _workspace, &OmfWorkspace::DocumentAdded,          this, &SymbolCatalogWidget::RebuildCatalog );
            connect( _workspace, &OmfWorkspace::DocumentRemoved,        this, &SymbolCatalogWidget::RebuildCatalog );
            connect( _workspace, &OmfWorkspace::DocumentChanged,        this, &SymbolCatalogWidget::RebuildCatalog );
            connect( _workspace, &OmfWorkspace::DisplaySettingsChanged, this, &SymbolCatalogWidget::RebuildCatalog );
            connect( _workspace, &OmfWorkspace::WorkspaceReset,         this, &SymbolCatalogWidget::RebuildCatalog );
        }

        RebuildCatalog( );
    }

    void SymbolCatalogWidget::RebuildCatalog( ) {
        if ( _workspace == nullptr ) {
            return;
        }
        _symbolIndex.Rebuild( *_workspace, _options );

        auto const& def   { _symbolIndex.GetDefinedSymbols( )    };
        auto const& unref { _symbolIndex.GetUnresolvedExterns( ) };

        _definedModel->SetEntries( def );
        _unresolvedModel->SetEntries( unref );

        _tabs->setTabText( 0, QStringLiteral( "Defined (%1)" ).arg( def.size( ) ) );
        _tabs->setTabText( 1, QStringLiteral( "Unresolved (%1)" ).arg( unref.size( ) ) );
        _summaryLabel->setText( QStringLiteral( "%1, %2 — double-click to jump" )
            .arg(
                tr( "%n defined symbol(s)",     "", static_cast<int>( def.size( )   ) ),
                tr( "%n unresolved external(s)", "", static_cast<int>( unref.size( ) ) )
            ) );

        _definedView->resizeColumnsToContents( );
        _unresolvedView->resizeColumnsToContents( );
    }

    void SymbolCatalogWidget::_OnDefinedActivated( QModelIndex const& proxyIndex ) {
        QModelIndex const srcIdx { _definedProxy->mapToSource( proxyIndex ) };
        if ( auto const* entry { _definedModel->GetEntry( srcIdx.row( ) ) }; entry && !entry->definitions.empty( ) ) {
            emit NavigateToLocation( entry->definitions.front( ).location );
        }
    }

    void SymbolCatalogWidget::_OnUnresolvedActivated( QModelIndex const& proxyIndex ) {
        QModelIndex const srcIdx { _unresolvedProxy->mapToSource( proxyIndex ) };
        if ( auto const* entry { _unresolvedModel->GetEntry( srcIdx.row( ) ) }; entry && !entry->references.empty( ) ) {
            emit NavigateToLocation( entry->references.front( ).location );
        }
    }

    void SymbolCatalogWidget::_OnTableContextMenu(
        QTableView* const            view,
        QSortFilterProxyModel* const proxy,
        SymbolCatalogModel* const    model,
        QPoint const&                pos
    ) {
        QModelIndex const proxyIdx { view->indexAt( pos ) };
        if ( !proxyIdx.isValid( ) ) {
            return;
        }
        view->selectRow( proxyIdx.row( ) );
        QModelIndex const         srcIdx { proxy->mapToSource( proxyIdx )   };
        SymbolCatalogEntry const* entry  { model->GetEntry( srcIdx.row( ) ) };
        if ( entry == nullptr ) {
            return;
        }

        QMenu menu( this );
        if ( !entry->definitions.empty( ) ) {
            RecordLocation const defLoc { entry->definitions.front( ).location };
            menu.addAction( QStringLiteral( "Jump to Definition" ), this, [this, defLoc]( ) {
                emit NavigateToLocation( defLoc );
            } );
        }
        if ( !entry->references.empty( ) ) {
            RecordLocation const refLoc { entry->references.front( ).location };
            menu.addAction( QStringLiteral( "Jump to First Reference" ), this, [this, refLoc]( ) {
                emit NavigateToLocation( refLoc );
            } );
        }
        menu.addSeparator( );
        QByteArray const rawBytes( entry->rawName.data( ), static_cast<qsizetype>( entry->rawName.size( ) ) );
        menu.addAction( QStringLiteral( "Rename Symbol '%1'..." ).arg( entry->displayName ), this, [this, rawBytes]( ) {
            emit RequestRenameSymbol( rawBytes );
        } );
        menu.exec( view->viewport( )->mapToGlobal( pos ) );
    }

} // namespace OmfExplorer

