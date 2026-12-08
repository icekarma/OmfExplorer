#pragma once

#include "core/OmfTypes.h"
#include "core/OmfWorkspace.h"
#include "core/RecordSchema.h"

#include <omf/Omf.h>

#include <cstddef>
#include <cstdint>

#include <vector>

#include <QAbstractScrollArea>
#include <QWidget>

class QButtonGroup;
class QCheckBox;
class QLabel;
class QPushButton;
class QRadioButton;

namespace OmfExplorer {

    struct HexHighlightSpan {
        std::size_t start   { };
        std::size_t length  { };
        QString     tooltip;
    };

    //=========================================================================
    // HexViewWidget - Virtualized monospace hex viewer & live nibble editor
    //=========================================================================

    class HexViewWidget final:
        public QAbstractScrollArea
    {

        Q_OBJECT

    public:

        explicit HexViewWidget( QWidget* const parent = nullptr );

        void SetData(
            std::vector<std::byte> bytes,
            std::size_t const      baseOffset      = 0u,
            bool const             highlightFrame  = false,
            bool const             checksumValid   = true
        );
        void SetHighlightSpans( std::vector<HexHighlightSpan> spans );
        void SetSelectionRange( std::size_t const startByte, std::size_t const length );
        void ClearSelectionRange( );
        void Clear( );
        void SetCodePage( Omf::CodePage const codePage );

        void SetEditable( bool const editable );
        bool IsEditable( ) const noexcept  { return _editable; }
        bool HasPendingEdits( ) const noexcept { return _bytes != _originalBytes; }

        std::vector<std::byte> const& GetBytes( ) const noexcept { return _bytes; }
        void RevertEdits( );
        void InsertByteAtCursor( std::byte const value = std::byte { 0x00 } );
        void DeleteByteAtCursor( );

    signals:

        void PendingEditsChanged( bool hasPending );
        void ByteClicked( std::size_t byteOffset );

    protected:

        void paintEvent( QPaintEvent* const event ) override;
        void resizeEvent( QResizeEvent* const event ) override;
        void mousePressEvent( QMouseEvent* const event ) override;
        void mouseMoveEvent( QMouseEvent* const event ) override;
        void keyPressEvent( QKeyEvent* const event ) override;

    private:

        void        _UpdateScrollbars( );
        void        _EnsureCursorVisible( );
        int         _RowHeight( ) const noexcept;
        int         _TotalRows( ) const noexcept;
        std::size_t _HitTestByteIndex( QPoint const& pos ) const noexcept;
        QString     _TooltipForByte( std::size_t const byteIdx ) const;

        static constexpr std::size_t kBytesPerRow { 16u };

        std::vector<std::byte>        _bytes;
        std::vector<std::byte>        _originalBytes;
        std::vector<HexHighlightSpan> _highlightSpans;
        std::size_t                   _baseOffset     { 0u    };
        bool                          _highlightFrame { false };
        bool                          _checksumValid  { true  };
        bool                          _editable       { false };
        std::size_t                   _cursorByte     { 0u    };
        std::size_t                   _selStart       { 0u    };
        std::size_t                   _selLength      { 0u    };
        bool                          _lowNibble      { false };
        Omf::CodePage                 _codePage       {       };
        int                           _charWidth      { 8     };
        int                           _lineHeight     { 16    };

    };

    //=========================================================================
    // HexDockWidget - Synchronized hex dock with live re-parse & FIXUPP spans
    //=========================================================================

    class HexDockWidget final:
        public QWidget
    {

        Q_OBJECT

    public:

        enum class ViewMode:
            std::uint8_t
        {
            Payload,
            FramedRecord,
            ExpandedIterated
        };

        explicit HexDockWidget( OmfWorkspace* const workspace, QWidget* const parent = nullptr );

        void ShowRecord(
            RecordLocation const&       location,
            Omf::OmfRecord const* const record,
            std::size_t const           fileOffset,
            DisplaySettings const&      settings
        );

        void ShowRawBlock(
            QString const&             title,
            std::span<std::byte const> bytes,
            std::size_t const          baseOffset,
            DisplaySettings const&     settings
        );

        void Clear( );
        void SetCodePage( Omf::CodePage const codePage );
        void HighlightDataByteRange( RecordLocation const& dataLocation, std::size_t const dataByteOffset, std::size_t const length );

    signals:

        void RecordModified( RecordLocation location );
        void DataByteSelected( RecordLocation location, std::size_t dataByteOffset );

    private:

        void _RefreshView( );
        void _UpdateEditControls( );
        void _OnApplyHexEdits( );
        void _OnRevertHexEdits( );

        OmfWorkspace*                 _workspace      { nullptr };
        RecordLocation                _location       {         };
        Omf::RecordType               _recordType     { Omf::RecordType::Theadr };

        HexViewWidget*                _hexView        { nullptr };
        QLabel*                       _statusLabel    { nullptr };
        QRadioButton*                 _payloadRadio   { nullptr };
        QRadioButton*                 _framedRadio    { nullptr };
        QRadioButton*                 _expandedRadio  { nullptr };
        QButtonGroup*                 _modeGroup      { nullptr };
        QCheckBox*                    _editModeCheck  { nullptr };
        QPushButton*                  _insertByteBtn  { nullptr };
        QPushButton*                  _deleteByteBtn  { nullptr };
        QPushButton*                  _applyBtn       { nullptr };
        QPushButton*                  _revertBtn      { nullptr };

        ViewMode                      _mode           { ViewMode::Payload };
        std::vector<std::byte>        _payloadBytes;
        std::vector<std::byte>        _framedBytes;
        std::vector<std::byte>        _expandedBytes;
        std::vector<HexHighlightSpan> _payloadFixupSpans;
        bool                          _hasExpanded    { false };
        bool                          _expandedTrunc  { false };
        bool                          _isRecordMode   { false };
        bool                          _checksumValid  { true  };
        std::size_t                   _baseOffset      { 0u    };
        std::size_t                   _dataStartOffset { 0u    };
        QString                       _summaryPrefix;

    };

} // namespace OmfExplorer
