#pragma once

#include "core/OmfTypes.h"
#include "core/RecordFactory.h"

#include <omf/Omf.h>

#include <cstdint>

#include <QDialog>

class QCheckBox;
class QComboBox;
class QDialogButtonBox;
class QLineEdit;
class QTreeWidget;

namespace OmfExplorer {

    //=========================================================================
    // AddRecordDialog - Modal picker for creating any of the 41 OMF records
    //=========================================================================

    class AddRecordDialog final:
        public QDialog
    {

        Q_OBJECT

    public:

        enum class InsertPosition:
            std::uint8_t
        {
            AfterSelection,
            BeforeSelection,
            AppendToModule
        };

        explicit AddRecordDialog( bool const hasSelectedRecord, QWidget* const parent = nullptr );

        Omf::RecordType GetSelectedRecordType( ) const noexcept;
        InsertPosition  GetInsertPosition( ) const noexcept;

    private:

        void _PopulateList( );
        void _UpdateSelectionState( );

        QLineEdit*        _filterEdit       { nullptr };
        QComboBox*        _categoryCombo    { nullptr };
        QTreeWidget*      _tree             { nullptr };
        QCheckBox*        _use32BitCheck    { nullptr };
        QComboBox*        _positionCombo    { nullptr };
        QDialogButtonBox* _buttons          { nullptr };

    };

} // namespace OmfExplorer

