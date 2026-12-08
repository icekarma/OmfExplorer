#pragma once

#include "core/OmfWorkspace.h"
#include "diff/OmfDiffEngine.h"

#include <cstdint>

#include <vector>

#include <QDialog>

class QCheckBox;
class QComboBox;
class QLabel;
class QTableWidget;
class QTabWidget;
class QTextEdit;

namespace OmfExplorer {

    //=========================================================================
    // DiffDialog - Side-by-side structural, field & byte-level OMF diff view
    //=========================================================================

    class DiffDialog final:
        public QDialog
    {

        Q_OBJECT

    public:

        enum class CompareMode:
            std::uint8_t
        {
            AgainstOriginal,
            TwoFiles,
            TwoModules
        };

        DiffDialog(
            OmfWorkspace const* const workspace,
            CompareMode const         initialMode,
            int const                 activeDocIndex,
            QWidget* const            parent = nullptr
        );

    private:

        void _PopulateTargetCombos( );
        void _PopulateModuleCombo( QComboBox* const modCombo, int const docIndex );
        void _UpdateControlVisibility( );
        void _RunDiff( );
        void _PopulateRecordTable( );
        void _OnRecordRowSelected( );

        OmfWorkspace const* _workspace       { nullptr };
        int                 _activeDocIndex  { -1      };
        OmfDiffResult       _result          {         };
        std::vector<int>    _visibleRowMap;
        bool                _syncingScroll   { false   };

        QComboBox*          _modeCombo       { nullptr };
        QComboBox*          _leftDocCombo    { nullptr };
        QComboBox*          _leftModCombo    { nullptr };
        QComboBox*          _rightDocCombo   { nullptr };
        QComboBox*          _rightModCombo   { nullptr };
        QCheckBox*          _diffsOnlyCheck  { nullptr };
        QLabel*             _summaryLabel    { nullptr };

        QTableWidget*       _recordTable     { nullptr };
        QTabWidget*         _detailTabs      { nullptr };
        QTableWidget*       _fieldTable      { nullptr };
        QTextEdit*          _leftHexEdit     { nullptr };
        QTextEdit*          _rightHexEdit    { nullptr };

    };

} // namespace OmfExplorer

