#include "ui/HexViewWidget.h"

#include "core/UndoCommands.h"

#include <cstddef>
#include <cstdint>

#include <algorithm>
#include <exception>
#include <limits>
#include <string>
#include <utility>
#include <variant>

#include <QButtonGroup>
#include <QCheckBox>
#include <QFontDatabase>
#include <QFontMetrics>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPalette>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollBar>
#include <QToolTip>
#include <QVBoxLayout>

namespace OmfExplorer {

    namespace {

        constexpr std::size_t kInvalidByteIdx { std::numeric_limits<std::size_t>::max( ) };

        QString DecodeHexGutterByte( std::byte const b, Omf::CodePage const cp ) {
            unsigned char const v { static_cast<unsigned char>( b ) };
            if ( ( v < 0x20u ) || ( v == 0x7Fu ) ) {
                return QStringLiteral( "." );
            }
            char const ch { static_cast<char>( v ) };
            QString const decoded { DecodeToQString( std::string_view( &ch, 1u ), cp ) };
            return decoded.isEmpty( ) ? QStringLiteral( "." ) : decoded;
        }

        int HexKeyToNibble( int const key ) noexcept {
            if ( ( key >= Qt::Key_0 ) && ( key <= Qt::Key_9 ) ) { return key - Qt::Key_0; }
            if ( ( key >= Qt::Key_A ) && ( key <= Qt::Key_F ) ) { return 10 + ( key - Qt::Key_A ); }
            return -1;
        }

        // Returns byte offset of the actual enumerated data bytes inside an LEDATA/LIDATA payload
        std::size_t ComputeDataStartInPayload( Omf::OmfRecord const& rec ) noexcept {
            if ( auto const* led { rec.As<Omf::OmfLedataRecord>( ) }; led ) {
                std::size_t const idxBytes { ( led->GetSegmentIndex( ).value <= 0x7Fu ) ? 1u : 2u };
                std::size_t const offBytes { led->Is32Bit( ) ? 4u : 2u };
                return idxBytes + offBytes;
            }
            return 0u;
        }

    } // anonymous namespace

    //=========================================================================
    // HexViewWidget
    //=========================================================================

    HexViewWidget::HexViewWidget( QWidget* const parent ):
        QAbstractScrollArea { parent }
    {
        QFont mono { QFontDatabase::systemFont( QFontDatabase::FixedFont ) };
        if ( mono.pointSize( ) < 9 ) {
            mono.setPointSize( 10 );
        }
        setFont( mono );
        QFontMetrics const fm( mono );
        _charWidth  = std::max( 6, fm.horizontalAdvance( QLatin1Char( '0' ) ) );
        _lineHeight = std::max( 14, fm.height( ) + 2 );

        viewport( )->setBackgroundRole( QPalette::Base );
        viewport( )->setAutoFillBackground( true );
        viewport( )->setMouseTracking( true );
        setFocusPolicy( Qt::StrongFocus );
        setVerticalScrollBarPolicy( Qt::ScrollBarAsNeeded );
        setHorizontalScrollBarPolicy( Qt::ScrollBarAsNeeded );
        _UpdateScrollbars( );
    }

    void HexViewWidget::SetData(
        std::vector<std::byte> bytes,
        std::size_t const      baseOffset,
        bool const             highlightFrame,
        bool const             checksumValid
    ) {
        _bytes          = std::move( bytes );
        _originalBytes  = _bytes;
        _baseOffset     = baseOffset;
        _highlightFrame = highlightFrame;
        _checksumValid  = checksumValid;
        _cursorByte     = 0u;
        _lowNibble      = false;
        verticalScrollBar( )->setValue( 0 );
        horizontalScrollBar( )->setValue( 0 );
        _UpdateScrollbars( );
        viewport( )->update( );
        emit PendingEditsChanged( false );
    }

    void HexViewWidget::SetHighlightSpans( std::vector<HexHighlightSpan> spans ) {
        _highlightSpans = std::move( spans );
        viewport( )->update( );
    }

    void HexViewWidget::SetSelectionRange( std::size_t const startByte, std::size_t const length ) {
        _selStart  = startByte;
        _selLength = length;
        if ( ( length > 0u ) && ( startByte < _bytes.size( ) ) ) {
            _cursorByte = startByte;
            _EnsureCursorVisible( );
        }
        viewport( )->update( );
    }

    void HexViewWidget::ClearSelectionRange( ) {
        if ( _selLength > 0u ) {
            _selStart  = 0u;
            _selLength = 0u;
            viewport( )->update( );
        }
    }

    void HexViewWidget::Clear( ) {
        _bytes.clear( );
        _originalBytes.clear( );
        _highlightSpans.clear( );
        _baseOffset     = 0u;
        _highlightFrame = false;
        _checksumValid  = true;
        _cursorByte     = 0u;
        _selStart       = 0u;
        _selLength      = 0u;
        _lowNibble      = false;
        _UpdateScrollbars( );
        viewport( )->update( );
        emit PendingEditsChanged( false );
    }

    void HexViewWidget::SetCodePage( Omf::CodePage const codePage ) {
        if ( _codePage == codePage ) {
            return;
        }
        _codePage = codePage;
        viewport( )->update( );
    }

    void HexViewWidget::SetEditable( bool const editable ) {
        if ( _editable == editable ) {
            return;
        }
        _editable  = editable;
        _lowNibble = false;
        viewport( )->update( );
    }

    void HexViewWidget::RevertEdits( ) {
        _bytes      = _originalBytes;
        _cursorByte = std::min( _cursorByte, _bytes.empty( ) ? 0u : ( _bytes.size( ) - 1u ) );
        _lowNibble  = false;
        _UpdateScrollbars( );
        viewport( )->update( );
        emit PendingEditsChanged( false );
    }

    void HexViewWidget::InsertByteAtCursor( std::byte const value ) {
        if ( !_editable ) {
            return;
        }
        std::size_t const pos { std::min( _cursorByte, _bytes.size( ) ) };
        _bytes.insert( _bytes.begin( ) + static_cast<std::ptrdiff_t>( pos ), value );
        _cursorByte = pos;
        _lowNibble  = false;
        _UpdateScrollbars( );
        _EnsureCursorVisible( );
        viewport( )->update( );
        emit PendingEditsChanged( HasPendingEdits( ) );
    }

    void HexViewWidget::DeleteByteAtCursor( ) {
        if ( !_editable || _bytes.empty( ) ) {
            return;
        }
        std::size_t const pos { std::min( _cursorByte, _bytes.size( ) - 1u ) };
        _bytes.erase( _bytes.begin( ) + static_cast<std::ptrdiff_t>( pos ) );
        if ( _cursorByte >= _bytes.size( ) && !_bytes.empty( ) ) {
            _cursorByte = _bytes.size( ) - 1u;
        }
        _lowNibble = false;
        _UpdateScrollbars( );
        _EnsureCursorVisible( );
        viewport( )->update( );
        emit PendingEditsChanged( HasPendingEdits( ) );
    }

    int HexViewWidget::_RowHeight( ) const noexcept {
        return _lineHeight;
    }

    int HexViewWidget::_TotalRows( ) const noexcept {
        if ( _bytes.empty( ) ) {
            return 0;
        }
        return static_cast<int>( ( _bytes.size( ) + kBytesPerRow - 1u ) / kBytesPerRow );
    }

    void HexViewWidget::_UpdateScrollbars( ) {
        int const totalRows   { _TotalRows( ) };
        int const visibleRows { std::max( 1, viewport( )->height( ) / _RowHeight( ) ) };
        verticalScrollBar( )->setPageStep( visibleRows );
        verticalScrollBar( )->setRange( 0, std::max( 0, totalRows - visibleRows ) );

        int const contentWidth { _charWidth * 82 };
        horizontalScrollBar( )->setPageStep( viewport( )->width( ) );
        horizontalScrollBar( )->setRange( 0, std::max( 0, contentWidth - viewport( )->width( ) ) );
    }

    void HexViewWidget::_EnsureCursorVisible( ) {
        if ( _bytes.empty( ) ) {
            return;
        }
        int const cursorRow   { static_cast<int>( _cursorByte / kBytesPerRow ) };
        int const firstRow    { verticalScrollBar( )->value( ) };
        int const visibleRows { std::max( 1, viewport( )->height( ) / _RowHeight( ) ) };
        if ( cursorRow < firstRow ) {
            verticalScrollBar( )->setValue( cursorRow );
        } else if ( cursorRow >= ( firstRow + visibleRows ) ) {
            verticalScrollBar( )->setValue( cursorRow - visibleRows + 1 );
        }
    }

    std::size_t HexViewWidget::_HitTestByteIndex( QPoint const& pos ) const noexcept {
        if ( _bytes.empty( ) ) {
            return kInvalidByteIdx;
        }
        int const row { verticalScrollBar( )->value( ) + ( pos.y( ) / _RowHeight( ) ) };
        if ( ( row < 0 ) || ( row >= _TotalRows( ) ) ) {
            return kInvalidByteIdx;
        }
        int const xShift     { -horizontalScrollBar( )->value( ) };
        int const xOffsetCol { xShift + _charWidth };
        int const xHexCol    { xOffsetCol + ( _charWidth * 11 ) };
        int const xAsciiCol  { xHexCol + ( _charWidth * 51 ) };

        for ( std::size_t col { }; col < kBytesPerRow; ++col ) {
            int const extraGap { ( col >= 8u ) ? _charWidth : 0 };
            int const xByte    { xHexCol + static_cast<int>( col * 3u ) * _charWidth + extraGap };
            int const xAscii   { xAsciiCol + static_cast<int>( col ) * _charWidth };
            bool const inHex   { ( pos.x( ) >= ( xByte - 2 ) ) && ( pos.x( ) < ( xByte + ( _charWidth * 2 ) + 2 ) ) };
            bool const inAscii { ( pos.x( ) >= xAscii ) && ( pos.x( ) < ( xAscii + _charWidth ) ) };
            if ( inHex || inAscii ) {
                std::size_t const idx { static_cast<std::size_t>( row ) * kBytesPerRow + col };
                return ( idx < _bytes.size( ) ) ? idx : kInvalidByteIdx;
            }
        }
        return kInvalidByteIdx;
    }

    QString HexViewWidget::_TooltipForByte( std::size_t const byteIdx ) const {
        if ( byteIdx == kInvalidByteIdx ) {
            return { };
        }
        for ( auto const& span : _highlightSpans ) {
            if ( ( byteIdx >= span.start ) && ( byteIdx < ( span.start + span.length ) ) ) {
                return span.tooltip;
            }
        }
        return { };
    }

    void HexViewWidget::resizeEvent( QResizeEvent* const event ) {
        QAbstractScrollArea::resizeEvent( event );
        _UpdateScrollbars( );
    }

    void HexViewWidget::mousePressEvent( QMouseEvent* const event ) {
        if ( event->button( ) == Qt::LeftButton ) {
            if ( std::size_t const idx { _HitTestByteIndex( event->pos( ) ) }; idx != kInvalidByteIdx ) {
                _cursorByte = idx;
                _lowNibble  = false;
                setFocus( );
                viewport( )->update( );
                emit ByteClicked( idx );
            }
        }
        QAbstractScrollArea::mousePressEvent( event );
    }

    void HexViewWidget::mouseMoveEvent( QMouseEvent* const event ) {
        std::size_t const idx { _HitTestByteIndex( event->pos( ) ) };
        QString const     tip { _TooltipForByte( idx ) };
        if ( !tip.isEmpty( ) ) {
            QToolTip::showText( event->globalPosition( ).toPoint( ), tip, this );
        } else {
            QToolTip::hideText( );
        }
        QAbstractScrollArea::mouseMoveEvent( event );
    }

    void HexViewWidget::keyPressEvent( QKeyEvent* const event ) {
        if ( !_editable ) {
            QAbstractScrollArea::keyPressEvent( event );
            return;
        }

        if ( event->key( ) == Qt::Key_Insert ) {
            InsertByteAtCursor( std::byte { 0x00 } );
            return;
        }
        if ( ( event->key( ) == Qt::Key_Delete ) || ( event->key( ) == Qt::Key_Backspace ) ) {
            if ( ( event->key( ) == Qt::Key_Backspace ) && ( _cursorByte > 0u ) ) {
                --_cursorByte;
            }
            DeleteByteAtCursor( );
            return;
        }

        if ( _bytes.empty( ) ) {
            if ( int const nib { HexKeyToNibble( event->key( ) ) }; nib >= 0 ) {
                _bytes.push_back( static_cast<std::byte>( nib << 4u ) );
                _cursorByte = 0u;
                _lowNibble  = true;
                _UpdateScrollbars( );
                viewport( )->update( );
                emit PendingEditsChanged( HasPendingEdits( ) );
                return;
            }
            QAbstractScrollArea::keyPressEvent( event );
            return;
        }

        switch ( event->key( ) ) {
            case Qt::Key_Left:
                if ( _cursorByte > 0u ) { --_cursorByte; }
                _lowNibble = false;
                _EnsureCursorVisible( );
                viewport( )->update( );
                return;
            case Qt::Key_Right:
                if ( ( _cursorByte + 1u ) < _bytes.size( ) ) { ++_cursorByte; }
                _lowNibble = false;
                _EnsureCursorVisible( );
                viewport( )->update( );
                return;
            case Qt::Key_Up:
                if ( _cursorByte >= kBytesPerRow ) { _cursorByte -= kBytesPerRow; }
                _lowNibble = false;
                _EnsureCursorVisible( );
                viewport( )->update( );
                return;
            case Qt::Key_Down:
                _cursorByte = std::min( _bytes.size( ) - 1u, _cursorByte + kBytesPerRow );
                _lowNibble = false;
                _EnsureCursorVisible( );
                viewport( )->update( );
                return;
            case Qt::Key_Home:
                _cursorByte = 0u;
                _lowNibble  = false;
                _EnsureCursorVisible( );
                viewport( )->update( );
                return;
            case Qt::Key_End:
                _cursorByte = _bytes.size( ) - 1u;
                _lowNibble  = false;
                _EnsureCursorVisible( );
                viewport( )->update( );
                return;
            default:
                break;
        }

        if ( int const nib { HexKeyToNibble( event->key( ) ) }; nib >= 0 ) {
            std::uint8_t cur { static_cast<std::uint8_t>( _bytes[_cursorByte] ) };
            if ( !_lowNibble ) {
                cur = static_cast<std::uint8_t>( ( nib << 4u ) | ( cur & 0x0Fu ) );
                _bytes[_cursorByte] = static_cast<std::byte>( cur );
                _lowNibble          = true;
            } else {
                cur = static_cast<std::uint8_t>( ( cur & 0xF0u ) | nib );
                _bytes[_cursorByte] = static_cast<std::byte>( cur );
                _lowNibble          = false;
                if ( ( _cursorByte + 1u ) < _bytes.size( ) ) {
                    ++_cursorByte;
                }
            }
            _EnsureCursorVisible( );
            viewport( )->update( );
            emit PendingEditsChanged( HasPendingEdits( ) );
            return;
        }

        QAbstractScrollArea::keyPressEvent( event );
    }

    void HexViewWidget::paintEvent( QPaintEvent* const /*event*/ ) {
        QPainter painter( viewport( ) );
        painter.setFont( font( ) );

        QPalette const& pal { palette( ) };
        if ( _bytes.empty( ) ) {
            painter.setPen( pal.color( QPalette::PlaceholderText ) );
            painter.drawText(
                viewport( )->rect( ),
                Qt::AlignCenter,
                _editable ? QStringLiteral( "Empty payload — press Insert or type hex digits to add bytes" )
                          : QStringLiteral( "No byte data to display" )
            );
            return;
        }

        int const firstRow    { verticalScrollBar( )->value( ) };
        int const visibleRows { ( viewport( )->height( ) / _RowHeight( ) ) + 2 };
        int const totalRows   { _TotalRows( ) };
        int const lastRow     { std::min( totalRows, firstRow + visibleRows ) };
        int const xShift      { -horizontalScrollBar( )->value( ) };
        int const ascent      { QFontMetrics( font( ) ).ascent( ) };

        int const xOffsetCol { xShift + _charWidth };
        int const xHexCol    { xOffsetCol + ( _charWidth * 11 ) };
        int const xAsciiCol  { xHexCol + ( _charWidth * 51 ) };

        QColor const offsetColor { pal.color( QPalette::PlaceholderText ) };
        QColor const normalColor { pal.color( QPalette::Text ) };
        QColor const headerBg    { QColor(  60, 120, 216,  48 ) };
        QColor const chksumOkBg  { QColor(  46, 160,  67,  48 ) };
        QColor const chksumBadBg { QColor( 220,  53,  69,  80 ) };
        QColor const fixupBg     { QColor( 147,  51, 234,  55 ) };
        QColor const selectionBg { QColor(  37,  99, 235,  85 ) };
        QColor const modifiedBg  { QColor( 245, 158,  11,  75 ) };
        QColor const cursorBg    { pal.color( QPalette::Highlight ) };
        QColor const cursorFg    { pal.color( QPalette::HighlightedText ) };

        std::size_t const byteCount { _bytes.size( ) };

        auto isFixupByte = [this]( std::size_t const idx ) noexcept -> bool {
            for ( auto const& span : _highlightSpans ) {
                if ( ( idx >= span.start ) && ( idx < ( span.start + span.length ) ) ) {
                    return true;
                }
            }
            return false;
        };

        for ( int row { firstRow }; row < lastRow; ++row ) {
            int const         yTop      { ( row - firstRow ) * _RowHeight( ) };
            int const         yBaseline { yTop + ascent + 1 };
            std::size_t const rowStart  { static_cast<std::size_t>( row ) * kBytesPerRow };

            QString const offsetStr { QStringLiteral( "%1:" ).arg( _baseOffset + rowStart, 8, 16, QLatin1Char( '0' ) ).toUpper( ) };
            painter.setPen( offsetColor );
            painter.drawText( xOffsetCol, yBaseline, offsetStr );

            for ( std::size_t col { }; col < kBytesPerRow; ++col ) {
                std::size_t const idx { rowStart + col };
                if ( idx >= byteCount ) {
                    break;
                }

                int const extraGap { ( col >= 8u ) ? _charWidth : 0 };
                int const xByte    { xHexCol + static_cast<int>( col * 3u ) * _charWidth + extraGap };
                int const xAscii   { xAsciiCol + static_cast<int>( col ) * _charWidth };

                bool const isCursor   { _editable && ( idx == _cursorByte ) };
                bool const isSelected { ( _selLength > 0u ) && ( idx >= _selStart ) && ( idx < ( _selStart + _selLength ) ) };
                bool const isModified { ( idx >= _originalBytes.size( ) ) || ( _bytes[idx] != _originalBytes[idx] ) };

                if ( isCursor ) {
                    painter.fillRect( xByte - 2, yTop, ( _charWidth * 2 ) + 4, _RowHeight( ), cursorBg );
                    painter.fillRect( xAscii,    yTop, _charWidth,              _RowHeight( ), cursorBg );
                } else if ( isSelected ) {
                    painter.fillRect( xByte - 2, yTop, ( _charWidth * 2 ) + 4, _RowHeight( ), selectionBg );
                    painter.fillRect( xAscii,    yTop, _charWidth,              _RowHeight( ), selectionBg );
                } else if ( isModified ) {
                    painter.fillRect( xByte - 2, yTop, ( _charWidth * 2 ) + 4, _RowHeight( ), modifiedBg );
                } else if ( _highlightFrame ) {
                    if ( idx < 3u ) {
                        painter.fillRect( xByte - 2, yTop, ( _charWidth * 2 ) + 4, _RowHeight( ), headerBg );
                    } else if ( idx == ( byteCount - 1u ) ) {
                        painter.fillRect( xByte - 2, yTop, ( _charWidth * 2 ) + 4, _RowHeight( ), _checksumValid ? chksumOkBg : chksumBadBg );
                    }
                } else if ( isFixupByte( idx ) ) {
                    painter.fillRect( xByte - 2, yTop, ( _charWidth * 2 ) + 4, _RowHeight( ), fixupBg );
                }

                painter.setPen( isCursor ? cursorFg : normalColor );
                QString const hexStr { QStringLiteral( "%1" ).arg( static_cast<unsigned>( _bytes[idx] ), 2, 16, QLatin1Char( '0' ) ).toUpper( ) };
                painter.drawText( xByte, yBaseline, hexStr );
                painter.drawText( xAscii, yBaseline, DecodeHexGutterByte( _bytes[idx], _codePage ) );
            }
        }
    }

    //=========================================================================
    // HexDockWidget
    //=========================================================================

    HexDockWidget::HexDockWidget( OmfWorkspace* const workspace, QWidget* const parent ):
        QWidget    { parent    },
        _workspace { workspace }
    {
        auto* const mainLayout { new QVBoxLayout( this ) };
        mainLayout->setContentsMargins( 4, 4, 4, 4 );
        mainLayout->setSpacing( 4 );

        auto* const barLayout { new QHBoxLayout( ) };
        _payloadRadio  = new QRadioButton( QStringLiteral( "Payload" ),         this );
        _framedRadio   = new QRadioButton( QStringLiteral( "Framed Record" ),   this );
        _expandedRadio = new QRadioButton( QStringLiteral( "Expanded LIDATA" ), this );
        _payloadRadio->setChecked( true );
        _expandedRadio->setEnabled( false );

        _modeGroup = new QButtonGroup( this );
        _modeGroup->addButton( _payloadRadio,  static_cast<int>( ViewMode::Payload          ) );
        _modeGroup->addButton( _framedRadio,   static_cast<int>( ViewMode::FramedRecord     ) );
        _modeGroup->addButton( _expandedRadio, static_cast<int>( ViewMode::ExpandedIterated ) );

        _editModeCheck = new QCheckBox( QStringLiteral( "Edit Hex" ), this );
        _insertByteBtn = new QPushButton( QStringLiteral( "+ Byte" ), this );
        _deleteByteBtn = new QPushButton( QStringLiteral( "- Byte" ), this );
        _applyBtn      = new QPushButton( QStringLiteral( "Apply (Re-parse)" ), this );
        _revertBtn     = new QPushButton( QStringLiteral( "Revert" ), this );

        _statusLabel = new QLabel( QStringLiteral( "No selection" ), this );
        _statusLabel->setTextInteractionFlags( Qt::TextSelectableByMouse );

        barLayout->addWidget( _payloadRadio );
        barLayout->addWidget( _framedRadio );
        barLayout->addWidget( _expandedRadio );
        barLayout->addSpacing( 10 );
        barLayout->addWidget( _editModeCheck );
        barLayout->addWidget( _insertByteBtn );
        barLayout->addWidget( _deleteByteBtn );
        barLayout->addWidget( _applyBtn );
        barLayout->addWidget( _revertBtn );
        barLayout->addSpacing( 10 );
        barLayout->addWidget( _statusLabel, 1 );
        mainLayout->addLayout( barLayout );

        _hexView = new HexViewWidget( this );
        mainLayout->addWidget( _hexView, 1 );

        connect( _modeGroup, &QButtonGroup::idClicked, this, [this]( int const id ) {
            _mode = static_cast<ViewMode>( id );
            _RefreshView( );
        } );
        connect( _editModeCheck, &QCheckBox::toggled, this, [this]( bool const checked ) {
            if ( checked && ( _mode != ViewMode::Payload ) ) {
                _mode = ViewMode::Payload;
                _payloadRadio->setChecked( true );
                _RefreshView( );
            }
            _UpdateEditControls( );
        } );
        connect( _insertByteBtn, &QPushButton::clicked, this, [this]( ) { _hexView->InsertByteAtCursor( ); } );
        connect( _deleteByteBtn, &QPushButton::clicked, this, [this]( ) { _hexView->DeleteByteAtCursor( ); } );
        connect( _applyBtn,      &QPushButton::clicked, this, &HexDockWidget::_OnApplyHexEdits  );
        connect( _revertBtn,     &QPushButton::clicked, this, &HexDockWidget::_OnRevertHexEdits );
        connect( _hexView,       &HexViewWidget::PendingEditsChanged, this, [this]( bool ) { _UpdateEditControls( ); } );
        connect( _hexView,       &HexViewWidget::ByteClicked,         this, [this]( std::size_t const idx ) {
            if ( !_isRecordMode || !_location.IsValid( ) ) {
                return;
            }
            if ( _mode == ViewMode::ExpandedIterated ) {
                emit DataByteSelected( _location, idx );
            } else if ( _mode == ViewMode::Payload ) {
                if ( idx >= _dataStartOffset ) {
                    emit DataByteSelected( _location, idx - _dataStartOffset );
                }
            } else if ( _mode == ViewMode::FramedRecord ) {
                std::size_t const start { 3u + _dataStartOffset };
                if ( ( idx >= start ) && ( idx < ( _framedBytes.size( ) - 1u ) ) ) {
                    emit DataByteSelected( _location, idx - start );
                }
            }
        } );

        _UpdateEditControls( );
    }

    void HexDockWidget::ShowRecord(
        RecordLocation const&       location,
        Omf::OmfRecord const* const record,
        std::size_t const           fileOffset,
        DisplaySettings const&      settings
    ) {
        if ( record == nullptr ) {
            Clear( );
            return;
        }

        _location   = location;
        _recordType = record->GetRecordType( );
        _hexView->SetCodePage( settings.codePage );
        _isRecordMode = true;
        _baseOffset   = fileOffset;

        bool const isMsLib { ( _recordType == Omf::RecordType::MsLibHeader ) || ( _recordType == Omf::RecordType::MsLibEnd ) };
        _checksumValid = isMsLib || record->HasValidChecksum( );

        auto const rawPayload { record->GetRawPayload( ) };
        _payloadBytes.assign( rawPayload.begin( ), rawPayload.end( ) );
        _framedBytes = record->SerializeRecord( Omf::ChecksumPolicy::PreserveOriginal );

        // Build FIXUPP highlight spans and compute payload data start offset
        _payloadFixupSpans.clear( );
        _dataStartOffset = ComputeDataStartInPayload( *record );
        if ( ( _workspace != nullptr ) && ( record->As<Omf::OmfLedataRecord>( ) != nullptr ) ) {
            if ( OmfDocument const* const doc { _workspace->GetDocument( location.documentIndex ) }; doc != nullptr ) {
                auto const fixups { RecordSchema::CollectAttachedFixups( *doc, location, settings ) };
                for ( auto const& f : fixups ) {
                    _payloadFixupSpans.push_back( HexHighlightSpan {
                        _dataStartOffset + f.byteOffset,
                        f.byteLength,
                        QStringLiteral( "FIXUPP @+%1 (%2, %3): %4" )
                            .arg( FormatHex( f.byteOffset, 4 ), f.locationLabel, f.isSegmentRel ? QStringLiteral( "Seg-Rel" ) : QStringLiteral( "Self-Rel" ), f.targetSummary )
                    } );
                }
            }
        }

        _expandedBytes.clear( );
        _hasExpanded   = false;
        _expandedTrunc = false;

        if ( auto const* lid { record->As<Omf::OmfLidataRecord>( ) }; lid ) {
            auto exp { ExpandIteratedBlocks( lid->GetBlocks( ) ) };
            _expandedBytes = std::move( exp.bytes );
            _expandedTrunc = exp.truncated;
            _hasExpanded   = true;
        } else if ( auto const* rid { record->As<Omf::OmfRidataRecord>( ) }; rid ) {
            auto exp { ExpandIteratedBlocks( rid->GetBlocks( ) ) };
            _expandedBytes = std::move( exp.bytes );
            _expandedTrunc = exp.truncated;
            _hasExpanded   = true;
        } else if ( auto const* pid { record->As<Omf::OmfPidataRecord>( ) }; pid ) {
            auto exp { ExpandIteratedBlocks( pid->GetBlocks( ) ) };
            _expandedBytes = std::move( exp.bytes );
            _expandedTrunc = exp.truncated;
            _hasExpanded   = true;
        } else if ( auto const* cd { record->As<Omf::OmfComdatRecord>( ) };
                    cd && std::holds_alternative<std::vector<Omf::OmfLidataRecord::IteratedDataBlock>>( cd->GetDataPayload( ) ) )
        {
            auto exp { ExpandIteratedBlocks( std::get<std::vector<Omf::OmfLidataRecord::IteratedDataBlock>>( cd->GetDataPayload( ) ) ) };
            _expandedBytes = std::move( exp.bytes );
            _expandedTrunc = exp.truncated;
            _hasExpanded   = true;
        }

        _payloadRadio->setEnabled( true );
        _framedRadio->setEnabled( true );
        _expandedRadio->setEnabled( _hasExpanded );
        if ( ( _mode == ViewMode::ExpandedIterated ) && !_hasExpanded ) {
            _mode = ViewMode::Payload;
            _payloadRadio->setChecked( true );
        }

        std::string_view const typeName { GetRecordTypeName( _recordType ) };
        QString const chksumStatus {
            isMsLib
                ? QStringLiteral( "Pad %1" ).arg( FormatHex8( record->GetOriginalChecksum( ) ) )
                : ( record->GetOriginalChecksum( ) == 0u
                    ? QStringLiteral( "Checksum 0x00 (unchecked)" )
                    : ( _checksumValid
                        ? QStringLiteral( "Checksum %1 (OK)" ).arg( FormatHex8( record->GetOriginalChecksum( ) ) )
                        : QStringLiteral( "Checksum %1 (BAD, expected %2)" )
                            .arg( FormatHex8( record->GetOriginalChecksum( ) ), FormatHex8( record->ComputeChecksum( ) ) ) ) )
        };
        _summaryPrefix = QStringLiteral( "%1 | %2" )
            .arg( QString::fromLatin1( typeName.data( ), static_cast<qsizetype>( typeName.size( ) ) ), chksumStatus );

        _RefreshView( );
    }

    void HexDockWidget::ShowRawBlock(
        QString const&             title,
        std::span<std::byte const> bytes,
        std::size_t const          baseOffset,
        DisplaySettings const&     settings
    ) {
        _location = RecordLocation { };
        _hexView->SetCodePage( settings.codePage );
        _isRecordMode  = false;
        _baseOffset    = baseOffset;
        _checksumValid = true;
        _payloadBytes.assign( bytes.begin( ), bytes.end( ) );
        _framedBytes.clear( );
        _expandedBytes.clear( );
        _payloadFixupSpans.clear( );
        _hasExpanded   = false;
        _expandedTrunc = false;

        _mode = ViewMode::Payload;
        _payloadRadio->setChecked( true );
        _payloadRadio->setEnabled( true );
        _framedRadio->setEnabled( false );
        _expandedRadio->setEnabled( false );
        _editModeCheck->setChecked( false );

        _summaryPrefix = title;
        _RefreshView( );
    }

    void HexDockWidget::Clear( ) {
        _location = RecordLocation { };
        _payloadBytes.clear( );
        _framedBytes.clear( );
        _expandedBytes.clear( );
        _payloadFixupSpans.clear( );
        _hasExpanded   = false;
        _expandedTrunc = false;
        _isRecordMode  = false;
        _summaryPrefix.clear( );
        _payloadRadio->setEnabled( false );
        _framedRadio->setEnabled( false );
        _expandedRadio->setEnabled( false );
        _editModeCheck->setChecked( false );
        _statusLabel->setText( QStringLiteral( "No selection" ) );
        _hexView->Clear( );
        _UpdateEditControls( );
    }

    void HexDockWidget::SetCodePage( Omf::CodePage const codePage ) {
        _hexView->SetCodePage( codePage );
    }

    void HexDockWidget::HighlightDataByteRange(
        RecordLocation const& dataLocation,
        std::size_t const     dataByteOffset,
        std::size_t const     length
    ) {
        if ( !_isRecordMode || ( dataLocation != _location ) ) {
            return;
        }
        if ( _mode == ViewMode::ExpandedIterated ) {
            _hexView->SetSelectionRange( dataByteOffset, length );
        } else if ( _mode == ViewMode::FramedRecord ) {
            _hexView->SetSelectionRange( 3u + _dataStartOffset + dataByteOffset, length );
        } else {
            _hexView->SetSelectionRange( _dataStartOffset + dataByteOffset, length );
        }
    }

    void HexDockWidget::_RefreshView( ) {
        if ( ( _mode == ViewMode::FramedRecord ) && _isRecordMode ) {
            _hexView->SetHighlightSpans( { } );
            _hexView->SetData( _framedBytes, _baseOffset, true, _checksumValid );
            _statusLabel->setText( QStringLiteral( "%1 | Framed: %2" ).arg( _summaryPrefix, FormatByteCount( _framedBytes.size( ) ) ) );
        } else if ( ( _mode == ViewMode::ExpandedIterated ) && _hasExpanded ) {
            _hexView->SetHighlightSpans( { } );
            _hexView->SetData( _expandedBytes, 0u, false, true );
            _statusLabel->setText( QStringLiteral( "%1 | Expanded: %2%3" )
                .arg( _summaryPrefix, FormatByteCount( _expandedBytes.size( ) ), _expandedTrunc ? QStringLiteral( " (truncated at 1 MiB)" ) : QString { } ) );
        } else {
            std::size_t const payloadBase { _isRecordMode ? ( _baseOffset + 3u ) : _baseOffset };
            _hexView->SetData( _payloadBytes, payloadBase, false, true );
            _hexView->SetHighlightSpans( _payloadFixupSpans );
            QString const fixupSuffix {
                _payloadFixupSpans.empty( )
                    ? QString { }
                    : QStringLiteral( " | %1" ).arg( tr( "%n FIXUPP span(s)", "", static_cast<int>( _payloadFixupSpans.size( ) ) ) )
            };
            _statusLabel->setText( QStringLiteral( "%1 | %2%3" )
                .arg( _summaryPrefix, FormatByteCount( _payloadBytes.size( ) ), fixupSuffix ) );
        }
        _UpdateEditControls( );
    }

    void HexDockWidget::_UpdateEditControls( ) {
        bool const canEditRecord { _isRecordMode && _location.IsValid( ) && !_location.isLeading && !_location.isTrailing };
        _editModeCheck->setEnabled( canEditRecord );
        bool const editing { canEditRecord && _editModeCheck->isChecked( ) && ( _mode == ViewMode::Payload ) };
        _hexView->SetEditable( editing );
        _insertByteBtn->setEnabled( editing );
        _deleteByteBtn->setEnabled( editing && !_hexView->GetBytes( ).empty( ) );
        bool const pending { editing && _hexView->HasPendingEdits( ) };
        _applyBtn->setEnabled( pending );
        _revertBtn->setEnabled( pending );
    }

    void HexDockWidget::_OnApplyHexEdits( ) {
        if ( !_location.IsValid( ) || ( _workspace == nullptr ) ) {
            return;
        }
        OmfDocument* const doc { _workspace->GetDocument( _location.documentIndex ) };
        if ( doc == nullptr ) {
            return;
        }

        auto const& editedBytes { _hexView->GetBytes( ) };
        std::unique_ptr<Omf::OmfRecord> newRec;

        try {
            newRec = Omf::OmfFile::ParseRecord( _recordType, editedBytes, 0u, true, _baseOffset );
        } catch ( Omf::OmfParseException const& ex ) {
            QMessageBox box( this );
            box.setIcon( QMessageBox::Warning );
            box.setWindowTitle( QStringLiteral( "OMF Payload Parse Error" ) );
            box.setText( QStringLiteral( "Edited payload bytes are not valid for opcode %1:\n\n%2" )
                .arg( FormatHex8( static_cast<std::uint8_t>( _recordType ) ), QString::fromUtf8( ex.what( ) ) ) );
            QPushButton* const keepBtn    { box.addButton( QStringLiteral( "Continue Editing" ),       QMessageBox::AcceptRole      ) };
            QPushButton* const unknownBtn { box.addButton( QStringLiteral( "Store as Unknown Record" ), QMessageBox::DestructiveRole ) };
            QPushButton* const revertBtn  { box.addButton( QStringLiteral( "Revert Bytes" ),           QMessageBox::RejectRole      ) };
            box.setDefaultButton( keepBtn );
            box.exec( );

            if ( box.clickedButton( ) == revertBtn ) {
                _hexView->RevertEdits( );
                return;
            }
            if ( box.clickedButton( ) == unknownBtn ) {
                newRec = std::make_unique<Omf::OmfUnknownRecord>( _recordType, editedBytes );
            } else {
                return;
            }
        } catch ( std::exception const& ex ) {
            QMessageBox::warning( this, QStringLiteral( "Hex Edit Failed" ), QString::fromUtf8( ex.what( ) ) );
            return;
        }

        if ( !newRec ) {
            return;
        }

        doc->GetUndoStack( ).Push(
            std::make_unique<ModifyRecordCommand>( doc, _location, std::move( newRec ), QStringLiteral( "Edit Raw Hex Payload" ) )
        );
        _workspace->NotifyDocumentChanged( _location.documentIndex );
        emit RecordModified( _location );
    }

    void HexDockWidget::_OnRevertHexEdits( ) {
        _hexView->RevertEdits( );
    }

} // namespace OmfExplorer
