#pragma once

#include "core/IntegrityValidator.h"
#include "core/OmfTypes.h"
#include "core/OmfWorkspace.h"

#include <QWidget>

class QLabel;
class QLineEdit;
class QSortFilterProxyModel;
class QTableView;

namespace OmfExplorer {

    //=========================================================================
    // DiagnosticsWidget - Live Integrity Diagnostics dock
    //=========================================================================

    class DiagnosticsWidget final:
        public QWidget
    {

        Q_OBJECT

    public:

        explicit DiagnosticsWidget( OmfWorkspace* const workspace, QWidget* const parent = nullptr );

        void RebuildDiagnostics( );

        int GetErrorCount( ) const noexcept   { return _model->GetErrorCount( );   }
        int GetWarningCount( ) const noexcept { return _model->GetWarningCount( ); }

    signals:

        void NavigateToLocation( RecordLocation location );
        void NavigateToModule( int docIndex, int moduleIndex );

    private:

        void _OnRowActivated( QModelIndex const& proxyIndex );

        OmfWorkspace*          _workspace    { nullptr };
        DiagnosticsModel*      _model        { nullptr };
        QSortFilterProxyModel* _proxy        { nullptr };
        QLineEdit*             _filterEdit   { nullptr };
        QLabel*                _summaryLabel { nullptr };
        QTableView*            _tableView    { nullptr };

    };

} // namespace OmfExplorer

