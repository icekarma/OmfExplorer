#pragma once

#include "core/OmfTypes.h"
#include "core/RecordSchema.h"

#include <QWidget>

class QLabel;
class QTreeWidget;
class QTreeWidgetItem;

namespace OmfExplorer {

    //=========================================================================
    // RecordInspectorWidget - Hierarchical decoded record & overview inspector
    // with clickable cross-reference jumps
    //=========================================================================

    class RecordInspectorWidget final:
        public QWidget
    {

        Q_OBJECT

    public:

        explicit RecordInspectorWidget( QWidget* const parent = nullptr );

        void ShowDecodedRecord( DecodedRecord const& decoded );
        void Clear( );

    signals:

        void NavigateToLocation( RecordLocation location );

    private:

        void _AddFieldItems( QTreeWidgetItem* const parentItem, std::vector<DecodedField> const& fields );
        void _OnItemActivated( QTreeWidgetItem* const item, int const column );

        QLabel*      _titleLabel    { nullptr };
        QLabel*      _subtitleLabel { nullptr };
        QTreeWidget* _tree          { nullptr };

    };

} // namespace OmfExplorer

