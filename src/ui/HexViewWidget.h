#pragma once

#include "core/OmfTypes.h"

#include <omf/Omf.h>

#include <cstddef>
#include <cstdint>

#include <vector>

#include <QAbstractScrollArea>
#include <QWidget>

class QButtonGroup;
class QLabel;
class QRadioButton;

namespace OmfExplorer {

    //=========================================================================
    // HexViewWidget - Virtualized monospace hex + code-page text viewer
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
        void Clear( );
        void SetCodePage( Omf::CodePage const codePage );

    protected:

        void paintEvent( QPaintEvent* const event ) override;
        void resizeEvent( QResizeEvent* const event ) override;

    private:

        void _UpdateScrollbars( );
        int  _RowHeight( ) const noexcept;
        int  _TotalRows( ) const noexcept;

        static constexpr std::size_t kBytesPerRow { 16u };

        std::vector<std::byte> _bytes;
        std::size_t            _baseOffset     { 0u    };
        bool                   _highlightFrame { false };
        bool                   _checksumValid  { true  };
        Omf::CodePage          _codePage       {       };
        int                    _charWidth      { 8     };
        int                    _lineHeight     { 16    };

    };

    //=========================================================================
    // HexDockWidget - Hex viewer with Payload / Framed / Expanded LIDATA tabs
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

        explicit HexDockWidget( QWidget* const parent = nullptr );

        void ShowRecord(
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

    private:

        void _RefreshView( );

        HexViewWidget*         _hexView         { nullptr };
        QLabel*                _statusLabel     { nullptr };
        QRadioButton*          _payloadRadio    { nullptr };
        QRadioButton*          _framedRadio     { nullptr };
        QRadioButton*          _expandedRadio   { nullptr };
        QButtonGroup*          _modeGroup       { nullptr };

        ViewMode               _mode            { ViewMode::Payload };
        std::vector<std::byte> _payloadBytes;
        std::vector<std::byte> _framedBytes;
        std::vector<std::byte> _expandedBytes;
        bool                   _hasExpanded     { false };
        bool                   _expandedTrunc   { false };
        bool                   _isRecordMode    { false };
        bool                   _checksumValid   { true  };
        std::size_t            _baseOffset      { 0u    };
        QString                _summaryPrefix;

    };

} // namespace OmfExplorer

