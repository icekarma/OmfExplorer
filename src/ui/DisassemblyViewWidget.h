#pragma once

#include "core/OmfTypes.h"
#include "core/OmfWorkspace.h"
#include "disasm/X86Disassembler.h"

#include <cstddef>

#include <vector>

#include <QWidget>

class QCheckBox;
class QComboBox;
class QLabel;
class QTableWidget;

namespace OmfExplorer {

    //=========================================================================
    // DisassemblyViewWidget - Annotated 16/32-bit x86 disassembly tab
    //=========================================================================

    class DisassemblyViewWidget final:
        public QWidget
    {

        Q_OBJECT

    public:

        explicit DisassemblyViewWidget( OmfWorkspace* const workspace, QWidget* const parent = nullptr );

        void LoadRecord( RecordLocation const& location );
        void Clear( );

        // Bidirectional sync from Hex Editor click -> highlights matching instruction
        void SelectInstructionForDataOffset( RecordLocation const& dataLocation, std::size_t const dataByteOffset );

    signals:

        void InstructionByteRangeSelected( RecordLocation dataLocation, std::size_t dataByteOffset, std::size_t length );
        void NavigateToLocation( RecordLocation location );

    private:

        void _RebuildDisassembly( );
        void _PopulateTable( );
        void _OnSelectionChanged( );
        void _OnRowDoubleClicked( int const row, int const column );
        void _OnCopyDisassembly( );

        OmfWorkspace*    _workspace        { nullptr };
        RecordLocation   _location         {         };
        DisasmResult     _result           {         };
        std::vector<int> _rowToInsnIndex;  // -1 for label / line-number header rows
        bool             _syncingSelection { false   };

        QComboBox*       _bitModeCombo     { nullptr };
        QComboBox*       _syntaxCombo      { nullptr };
        QCheckBox*       _wholeSegCheck    { nullptr };
        QCheckBox*       _showLabelsCheck  { nullptr };
        QCheckBox*       _showLinesCheck   { nullptr };
        QLabel*          _summaryLabel     { nullptr };
        QTableWidget*    _table            { nullptr };

    };

} // namespace OmfExplorer

