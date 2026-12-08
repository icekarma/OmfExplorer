#include "ui/DiagnosticsWidget.h"

#include <QAbstractItemView>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QSortFilterProxyModel>
#include <QTableView>
#include <QVBoxLayout>

namespace OmfExplorer {

    DiagnosticsWidget::DiagnosticsWidget( OmfWorkspace* const workspace, QWidget* const parent ):
        QWidget    { parent    },
        _workspace { workspace }
    {
        auto* const layout { new QVBoxLayout( this ) };
        layout->setContentsMargins( 4, 4, 4, 4 );
        layout->setSpacing( 4 );

        auto* const topBar { new QHBoxLayout( ) };
        _filterEdit = new QLineEdit( this );
        _filterEdit->setPlaceholderText( QStringLiteral( "Filter diagnostics by code, file, module, or message..." ) );
        _filterEdit->setClearButtonEnabled( true );

        _summaryLabel = new QLabel( QStringLiteral( "0 errors, 0 warnings" ), this );
        topBar->addWidget( _filterEdit, 1 );
        topBar->addWidget( _summaryLabel );
        layout->addLayout( topBar );

        _model = new DiagnosticsModel( this );
        _proxy = new QSortFilterProxyModel( this );
        _proxy->setSourceModel( _model );
        _proxy->setFilterCaseSensitivity( Qt::CaseInsensitive );
        _proxy->setFilterKeyColumn( -1 );

        _tableView = new QTableView( this );
        _tableView->setModel( _proxy );
        _tableView->setSelectionBehavior( QAbstractItemView::SelectRows );
        _tableView->setSelectionMode( QAbstractItemView::SingleSelection );
        _tableView->setEditTriggers( QAbstractItemView::NoEditTriggers );
        _tableView->setAlternatingRowColors( true );
        _tableView->setSortingEnabled( true );
        _tableView->verticalHeader( )->setVisible( false );
        _tableView->verticalHeader( )->setDefaultSectionSize( 22 );
        _tableView->horizontalHeader( )->setStretchLastSection( true );
        _tableView->setColumnWidth( DiagnosticsModel::ColSeverity, 70  );
        _tableView->setColumnWidth( DiagnosticsModel::ColCode,     70  );
        _tableView->setColumnWidth( DiagnosticsModel::ColFile,     150 );
        _tableView->setColumnWidth( DiagnosticsModel::ColModule,   120 );
        _tableView->setColumnWidth( DiagnosticsModel::ColRecord,   130 );
        layout->addWidget( _tableView, 1 );

        connect( _filterEdit, &QLineEdit::textChanged, _proxy, &QSortFilterProxyModel::setFilterFixedString );
        connect( _tableView,  &QTableView::activated,  this,   &DiagnosticsWidget::_OnRowActivated );

        if ( _workspace != nullptr ) {
            connect( _workspace, &OmfWorkspace::DocumentAdded,          this, &DiagnosticsWidget::RebuildDiagnostics );
            connect( _workspace, &OmfWorkspace::DocumentRemoved,        this, &DiagnosticsWidget::RebuildDiagnostics );
            connect( _workspace, &OmfWorkspace::DocumentChanged,        this, &DiagnosticsWidget::RebuildDiagnostics );
            connect( _workspace, &OmfWorkspace::DisplaySettingsChanged, this, &DiagnosticsWidget::RebuildDiagnostics );
            connect( _workspace, &OmfWorkspace::WorkspaceReset,         this, &DiagnosticsWidget::RebuildDiagnostics );
        }

        RebuildDiagnostics( );
    }

    void DiagnosticsWidget::RebuildDiagnostics( ) {
        if ( _workspace == nullptr ) {
            _model->SetDiagnostics( { } );
        } else {
            _model->SetDiagnostics( IntegrityValidator::ValidateWorkspace( *_workspace ) );
        }

        int const errors   { _model->GetErrorCount( )   };
        int const warnings { _model->GetWarningCount( ) };
        int const total    { _model->rowCount( )        };

        if ( total == 0 ) {
            _summaryLabel->setText( QStringLiteral( "No issues detected" ) );
        } else {
            _summaryLabel->setText( QStringLiteral( "%1, %2" )
                .arg( tr( "%n error(s)", "", errors ), tr( "%n warning(s)", "", warnings ) ) );
        }
    }

    void DiagnosticsWidget::_OnRowActivated( QModelIndex const& proxyIndex ) {
        QModelIndex const     srcIdx { _proxy->mapToSource( proxyIndex ) };
        DiagnosticItem const* item   { _model->GetItem( srcIdx.row( ) )  };
        if ( item == nullptr ) {
            return;
        }
        if ( item->location.IsValid( ) ) {
            emit NavigateToLocation( item->location );
        } else if ( item->documentIndex >= 0 ) {
            emit NavigateToModule( item->documentIndex, item->moduleIndex );
        }
    }

} // namespace OmfExplorer

