#pragma once

#include "core/OmfDocument.h"
#include "core/OmfTypes.h"
#include "core/OmfWorkspace.h"
#include "core/RecordSchema.h"

#include <QWidget>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QSpinBox;
class QTableWidget;

namespace OmfExplorer {

    //=========================================================================
    // SegdefDesignerWidget - Interactive ACBP bitfield & name picker designer
    //=========================================================================

    class SegdefDesignerWidget final:
        public QWidget
    {

        Q_OBJECT

    public:

        explicit SegdefDesignerWidget( OmfWorkspace* const workspace, QWidget* const parent = nullptr );

        void LoadRecord( RecordLocation const& location );

    signals:

        void RecordModified( RecordLocation location );

    private:

        void _UpdateAcbpPreview( );
        void _ApplyChanges( );

        OmfWorkspace*  _workspace       { nullptr };
        RecordLocation _location        {         };
        bool           _loading         { false   };

        QCheckBox*     _is32BitCheck    { nullptr };
        QComboBox*     _alignCombo      { nullptr };
        QComboBox*     _combineCombo    { nullptr };
        QCheckBox*     _bigCheck        { nullptr };
        QCheckBox*     _use32Check      { nullptr };
        QLineEdit*     _absFrameEdit    { nullptr };
        QLineEdit*     _absOffsetEdit   { nullptr };
        QLineEdit*     _lengthEdit      { nullptr };
        QComboBox*     _segNameCombo    { nullptr };
        QComboBox*     _classNameCombo  { nullptr };
        QComboBox*     _ovlNameCombo    { nullptr };
        QLabel*        _acbpByteLabel   { nullptr };
        QPushButton*   _applyBtn        { nullptr };

    };

    //=========================================================================
    // FixuppBuilderWidget - Interactive FIXUPP Thread & Relocation builder
    //=========================================================================

    class FixuppBuilderWidget final:
        public QWidget
    {

        Q_OBJECT

    public:

        explicit FixuppBuilderWidget( OmfWorkspace* const workspace, QWidget* const parent = nullptr );

        void LoadRecord( RecordLocation const& location );

    signals:

        void RecordModified( RecordLocation location );

    private:

        void _RebuildTable( );
        void _LoadSubrecordForm( int const row );
        void _ApplySubrecordEdit( );
        void _AddThread( );
        void _AddFixup( );
        void _RemoveSelected( );

        OmfWorkspace*  _workspace          { nullptr };
        RecordLocation _location           {         };
        int            _selectedRow        { -1      };
        bool           _loading            { false   };

        QTableWidget*  _table              { nullptr };
        QComboBox*     _modeCombo          { nullptr }; // Thread vs Fixup info
        QCheckBox*     _segRelOrFrameCheck { nullptr };
        QComboBox*     _locOrThreadCombo   { nullptr };
        QLineEdit*     _dataOffsetEdit     { nullptr };
        QCheckBox*     _frameThreadCheck   { nullptr };
        QSpinBox*      _frameMethodSpin    { nullptr };
        QLineEdit*     _frameDatumEdit     { nullptr };
        QCheckBox*     _targetThreadCheck  { nullptr };
        QSpinBox*      _targetMethodSpin   { nullptr };
        QLineEdit*     _targetDatumEdit    { nullptr };
        QCheckBox*     _hasDispCheck       { nullptr };
        QLineEdit*     _dispEdit           { nullptr };
        QPushButton*   _applySubBtn        { nullptr };

    };

    //=========================================================================
    // ComentEditorWidget - Comment class decoder & text/flags editor
    //=========================================================================

    class ComentEditorWidget final:
        public QWidget
    {

        Q_OBJECT

    public:

        explicit ComentEditorWidget( OmfWorkspace* const workspace, QWidget* const parent = nullptr );

        void LoadRecord( RecordLocation const& location );

    signals:

        void RecordModified( RecordLocation location );

    private:

        void _ApplyChanges( );

        OmfWorkspace*   _workspace     { nullptr };
        RecordLocation  _location      {         };
        bool            _loading       { false   };

        QCheckBox*      _noPurgeCheck  { nullptr };
        QCheckBox*      _noListCheck   { nullptr };
        QComboBox*      _classPreset   { nullptr };
        QSpinBox*       _classRawSpin  { nullptr };
        QPlainTextEdit* _textEdit      { nullptr };
        QPushButton*    _applyBtn      { nullptr };

    };

    //=========================================================================
    // DataFixupOverlayWidget - Attached FIXUPP relocations for LEDATA/COMDAT
    //=========================================================================

    class DataFixupOverlayWidget final:
        public QWidget
    {

        Q_OBJECT

    public:

        explicit DataFixupOverlayWidget( OmfWorkspace* const workspace, QWidget* const parent = nullptr );

        void LoadRecord( RecordLocation const& location );

    signals:

        void NavigateToLocation( RecordLocation location );

    private:

        OmfWorkspace*                  _workspace { nullptr };
        QLabel*                        _infoLabel { nullptr };
        QTableWidget*                  _table     { nullptr };
        std::vector<AttachedFixupSpan> _spans;

    };

} // namespace OmfExplorer

