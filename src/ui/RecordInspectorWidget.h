#pragma once

#include "core/OmfTypes.h"
#include "core/OmfWorkspace.h"
#include "core/RecordSchema.h"

#include <QWidget>

class QLabel;
class QPushButton;
class QTabWidget;
class QTreeWidget;
class QTreeWidgetItem;

namespace OmfExplorer {

    class ComentEditorWidget;
    class DataFixupOverlayWidget;
    class DisassemblyViewWidget;
    class FixuppBuilderWidget;
    class SegdefDesignerWidget;

    //=========================================================================
    // RecordInspectorWidget - Editable typed property grid (all 41 records)
    // + contextual specialized editors (SEGDEF / FIXUPP / COMENT / Data Fixups)
    //=========================================================================

    class RecordInspectorWidget final:
        public QWidget
    {

        Q_OBJECT

    public:

        explicit RecordInspectorWidget( OmfWorkspace* const workspace, QWidget* const parent = nullptr );

        void ShowDecodedRecord( DecodedRecord const& decoded, RecordLocation const& location = { } );
        void Clear( );
        void SelectDisasmInstructionForDataOffset( RecordLocation const& dataLocation, std::size_t const dataByteOffset );

        // Used internally by the typed item delegate
        bool CommitFieldEdit( QTreeWidgetItem* const item, QVariant const& newValue );

        OmfWorkspace*         GetWorkspace( ) const noexcept       { return _workspace; }
        RecordLocation const& GetCurrentLocation( ) const noexcept { return _location;  }

    signals:

        void NavigateToLocation( RecordLocation location );
        void RecordModified( RecordLocation location );
        void InstructionByteRangeSelected( RecordLocation dataLocation, std::size_t dataByteOffset, std::size_t length );

    private:

        void             _AddFieldItems( QTreeWidgetItem* const parentItem, std::vector<DecodedField> const& fields );
        QTreeWidgetItem* _FindListRoot( QString const& listKey ) const;
        QTreeWidgetItem* _FindFieldItem( QString const& fieldKey, int const itemIndex ) const;
        void             _RestorePendingSelection( );
        void             _UpdateListButtons( );
        void             _UpdateSpecializedTab( );
        void             _OnItemDoubleClicked( QTreeWidgetItem* const item, int const column );
        void             _OnAddListEntry( );
        void             _OnRemoveListEntry( );
        void             _OnMoveListEntry( int const delta );

        OmfWorkspace*           _workspace          { nullptr };
        RecordLocation          _location           {         };

        QLabel*                 _titleLabel         { nullptr };
        QLabel*                 _subtitleLabel      { nullptr };
        QTabWidget*             _tabs               { nullptr };
        QTreeWidget*            _tree               { nullptr };
        QPushButton*            _addEntryBtn        { nullptr };
        QPushButton*            _removeEntryBtn     { nullptr };
        QPushButton*            _moveUpEntryBtn     { nullptr };
        QPushButton*            _moveDnEntryBtn     { nullptr };

        SegdefDesignerWidget*   _segdefDesigner     { nullptr };
        FixuppBuilderWidget*    _fixuppBuilder      { nullptr };
        ComentEditorWidget*     _comentEditor       { nullptr };
        DataFixupOverlayWidget* _dataOverlay        { nullptr };
        DisassemblyViewWidget*  _disasmView         { nullptr };

        QString                 _pendingListKey;
        QString                 _pendingFieldKey;
        int                     _pendingItemIndex   { -1      };
        bool                    _pendingSelectLast  { false   };
        bool                    _restoreTreeFocus   { false   };

    };

} // namespace OmfExplorer
