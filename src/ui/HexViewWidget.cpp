#include "ui/HexViewWidget.h"

#include <cstddef>
#include <cstdint>

#include <algorithm>
#include <string>
#include <utility>
#include <variant>

#include <QButtonGroup>
#include <QFontDatabase>
#include <QFontMetrics>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPalette>
#include <QRadioButton>
#include <QScrollBar>
#include <QVBoxLayout>

namespace OmfExplorer {

    namespace {

        QString DecodeHexGutterByte( std::byte const b, Omf::CodePage const cp ) {
            unsigned char const v { static_cast<unsigned char>( b ) };
            if ( ( v < 0x20u ) || ( v == 0x7Fu ) ) {
                return QStringLiteral( "." );
            }
            char const ch { static_cast<char>( v ) };
            QString const decoded { DecodeToQString( std::string_view( &ch, 1u ), cp ) };
            return decoded.isEmpty( ) ? QStringLiteral( "." ) : decoded;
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
        _baseOffset     = baseOffset;
        _highlightFrame = highlightFrame;
        _checksumValid  = checksumValid;
        verticalScrollBar( )->setValue( 0 );
        horizontalScrollBar( )->setValue( 0 );
        _UpdateScrollbars( );
        viewport( )->update( );
    }

    void HexViewWidget::Clear( ) {
        _bytes.clear( );
        _baseOffset     = 0u;
        _highlightFrame = false;
        _checksumValid  = true;
        _UpdateScrollbars( );
        viewport( )->update( );
    }

    void HexViewWidget::SetCodePage( Omf::CodePage const codePage ) {
        if ( _codePage == codePage ) {
            return;
        }
        _codePage = codePage;
        viewport( )->update( );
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

        // 8 offset + 3 sep + 16*3 hex + 2 mid-gap + 2 sep + 16 ascii = ~80 chars
        int const contentWidth { _charWidth * 82 };
        horizontalScrollBar( )->setPageStep( viewport( )->width( ) );
        horizontalScrollBar( )->setRange( 0, std::max( 0, contentWidth - viewport( )->width( ) ) );
    }

    void HexViewWidget::resizeEvent( QResizeEvent* const event ) {
        QAbstractScrollArea::resizeEvent( event );
        _UpdateScrollbars( );
    }

    void HexViewWidget::paintEvent( QPaintEvent* const /*event*/ ) {
        QPainter painter( viewport( ) );
        painter.setFont( font( ) );

        QPalette const& pal { palette( ) };
        if ( _bytes.empty( ) ) {
            painter.setPen( pal.color( QPalette::PlaceholderText ) );
            painter.drawText( viewport( )->rect( ), Qt::AlignCenter, QStringLiteral( "No byte data to display" ) );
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
        QColor const headerBg    { QColor( 60, 120, 216, 48 ) };
        QColor const chksumOkBg  { QColor( 46, 160, 67,  48 ) };
        QColor const chksumBadBg { QColor( 220, 53, 69,  80 ) };

        std::size_t const byteCount { _bytes.size( ) };

        for ( int row { firstRow }; row < lastRow; ++row ) {
            int const         yTop      { ( row - firstRow ) * _RowHeight( ) };
            int const         yBaseline { yTop + ascent + 1 };
            std::size_t const rowStart  { static_cast<std::size_t>( row ) * kBytesPerRow };

            // Offset gutter
            QString const offsetStr { QStringLiteral( "%1:" ).arg( _baseOffset + rowStart, 8, 16, QLatin1Char( '0' ) ).toUpper( ) };
            painter.setPen( offsetColor );
            painter.drawText( xOffsetCol, yBaseline, offsetStr );

            // Hex & text columns
            for ( std::size_t col { }; col < kBytesPerRow; ++col ) {
                std::size_t const idx { rowStart + col };
                if ( idx >= byteCount ) {
                    break;
                }

                int const extraGap { ( col >= 8u ) ? _charWidth : 0 };
                int const xByte    { xHexCol + static_cast<int>( col * 3u ) * _charWidth + extraGap };
                int const xAscii   { xAsciiCol + static_cast<int>( col ) * _charWidth };

                if ( _highlightFrame ) {
                    if ( idx < 3u ) {
                        painter.fillRect( xByte - 2, yTop, ( _charWidth * 2 ) + 4, _RowHeight( ), headerBg );
                    } else if ( idx == ( byteCount - 1u ) ) {
                        painter.fillRect( xByte - 2, yTop, ( _charWidth * 2 ) + 4, _RowHeight( ), _checksumValid ? chksumOkBg : chksumBadBg );
                    }
                }

                painter.setPen( normalColor );
                QString const hexStr { QStringLiteral( "%1" ).arg( static_cast<unsigned>( _bytes[idx] ), 2, 16, QLatin1Char( '0' ) ).toUpper( ) };
                painter.drawText( xByte, yBaseline, hexStr );
                painter.drawText( xAscii, yBaseline, DecodeHexGutterByte( _bytes[idx], _codePage ) );
            }
        }
    }

    //=========================================================================
    // HexDockWidget
    //=========================================================================

    HexDockWidget::HexDockWidget( QWidget* const parent ):
        QWidget { parent }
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

        _statusLabel = new QLabel( QStringLiteral( "No selection" ), this );
        _statusLabel->setTextInteractionFlags( Qt::TextSelectableByMouse );

        barLayout->addWidget( _payloadRadio );
        barLayout->addWidget( _framedRadio );
        barLayout->addWidget( _expandedRadio );
        barLayout->addSpacing( 12 );
        barLayout->addWidget( _statusLabel, 1 );
        mainLayout->addLayout( barLayout );

        _hexView = new HexViewWidget( this );
        mainLayout->addWidget( _hexView, 1 );

        connect( _modeGroup, &QButtonGroup::idClicked, this, [this]( int const id ) {
            _mode = static_cast<ViewMode>( id );
            _RefreshView( );
        } );
    }

    void HexDockWidget::ShowRecord(
        Omf::OmfRecord const* const record,
        std::size_t const           fileOffset,
        DisplaySettings const&      settings
    ) {
        if ( record == nullptr ) {
            Clear( );
            return;
        }

        _hexView->SetCodePage( settings.codePage );
        _isRecordMode = true;
        _baseOffset   = fileOffset;

        Omf::RecordType const rt      { record->GetRecordType( ) };
        bool const            isMsLib { ( rt == Omf::RecordType::MsLibHeader ) || ( rt == Omf::RecordType::MsLibEnd ) };
        _checksumValid = isMsLib || record->HasValidChecksum( );

        auto const rawPayload { record->GetRawPayload( ) };
        _payloadBytes.assign( rawPayload.begin( ), rawPayload.end( ) );
        _framedBytes = record->SerializeRecord( Omf::ChecksumPolicy::PreserveOriginal );

        // Check for LIDATA / RIDATA / PIDATA / iterated COMDAT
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

        std::string_view const typeName { GetRecordTypeName( rt ) };
        QString const chksumStatus {
            isMsLib
                ? QStringLiteral( "Pad=0x%1" ).arg( record->GetOriginalChecksum( ), 2, 16, QLatin1Char( '0' ) ).toUpper( )
                : ( record->GetOriginalChecksum( ) == 0u
                    ? QStringLiteral( "Chksum=0x00 (unchecked)" )
                    : ( _checksumValid
                        ? QStringLiteral( "Chksum=0x%1 (OK)" ).arg( record->GetOriginalChecksum( ), 2, 16, QLatin1Char( '0' ) ).toUpper( )
                        : QStringLiteral( "Chksum=0x%1 (BAD, expected 0x%2)" )
                            .arg( record->GetOriginalChecksum( ), 2, 16, QLatin1Char( '0' ) ).toUpper( )
                            .arg( record->ComputeChecksum( ),     2, 16, QLatin1Char( '0' ) ).toUpper( ) ) )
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
        _hexView->SetCodePage( settings.codePage );
        _isRecordMode  = false;
        _baseOffset    = baseOffset;
        _checksumValid = true;
        _payloadBytes.assign( bytes.begin( ), bytes.end( ) );
        _framedBytes.clear( );
        _expandedBytes.clear( );
        _hasExpanded   = false;
        _expandedTrunc = false;

        _mode = ViewMode::Payload;
        _payloadRadio->setChecked( true );
        _payloadRadio->setEnabled( true );
        _framedRadio->setEnabled( false );
        _expandedRadio->setEnabled( false );

        _summaryPrefix = title;
        _RefreshView( );
    }

    void HexDockWidget::Clear( ) {
        _payloadBytes.clear( );
        _framedBytes.clear( );
        _expandedBytes.clear( );
        _hasExpanded   = false;
        _expandedTrunc = false;
        _isRecordMode  = false;
        _summaryPrefix.clear( );
        _payloadRadio->setEnabled( false );
        _framedRadio->setEnabled( false );
        _expandedRadio->setEnabled( false );
        _statusLabel->setText( QStringLiteral( "No selection" ) );
        _hexView->Clear( );
    }

    void HexDockWidget::SetCodePage( Omf::CodePage const codePage ) {
        _hexView->SetCodePage( codePage );
    }

    void HexDockWidget::_RefreshView( ) {
        if ( _mode == ViewMode::FramedRecord && _isRecordMode ) {
            _hexView->SetData( _framedBytes, _baseOffset, true, _checksumValid );
            _statusLabel->setText( QStringLiteral( "%1 | Framed: %2 byte(s)" ).arg( _summaryPrefix ).arg( _framedBytes.size( ) ) );
        } else if ( _mode == ViewMode::ExpandedIterated && _hasExpanded ) {
            _hexView->SetData( _expandedBytes, 0u, false, true );
            _statusLabel->setText( QStringLiteral( "%1 | Expanded: %2 byte(s)%3" )
                .arg( _summaryPrefix )
                .arg( _expandedBytes.size( ) )
                .arg( _expandedTrunc ? QStringLiteral( " (truncated at 1 MiB)" ) : QString { } ) );
        } else {
            std::size_t const payloadBase { _isRecordMode ? ( _baseOffset + 3u ) : _baseOffset };
            _hexView->SetData( _payloadBytes, payloadBase, false, true );
            _statusLabel->setText( QStringLiteral( "%1 | %2 byte(s)" ).arg( _summaryPrefix ).arg( _payloadBytes.size( ) ) );
        }
    }

} // namespace OmfExplorer

