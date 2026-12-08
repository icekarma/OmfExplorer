#include "ui/DisassemblyViewWidget.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QFont>
#include <QFontDatabase>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPalette>
#include <QPushButton>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QVBoxLayout>

namespace OmfExplorer {

    DisassemblyViewWidget::DisassemblyViewWidget( OmfWorkspace* const workspace, QWidget* const parent ):
        QWidget    { parent    },
        _workspace { workspace }
    {
        auto* const layout { new QVBoxLayout( this ) };
        layout->setContentsMargins( 4, 4, 4, 4 );
        layout->setSpacing( 4 );

        auto* const toolbar { new QHBoxLayout( ) };
        toolbar->addWidget( new QLabel( QStringLiteral( "Mode:" ), this ) );
        _bitModeCombo = new QComboBox( this );
        _bitModeCombo->addItem( QStringLiteral( "Auto" ),        static_cast<int>( DisasmBitMode::Auto   ) );
        _bitModeCombo->addItem( QStringLiteral( "16-bit (x86)" ), static_cast<int>( DisasmBitMode::Mode16 ) );
        _bitModeCombo->addItem( QStringLiteral( "32-bit (x86)" ), static_cast<int>( DisasmBitMode::Mode32 ) );
        toolbar->addWidget( _bitModeCombo );

        toolbar->addWidget( new QLabel( QStringLiteral( "Syntax:" ), this ) );
        _syntaxCombo = new QComboBox( this );
        _syntaxCombo->addItem( QStringLiteral( "Intel" ), static_cast<int>( DisasmSyntax::Intel ) );
        _syntaxCombo->addItem( QStringLiteral( "MASM"  ), static_cast<int>( DisasmSyntax::Masm  ) );
        toolbar->addWidget( _syntaxCombo );

        _wholeSegCheck   = new QCheckBox( QStringLiteral( "Whole Segment" ), this );
        _showLabelsCheck = new QCheckBox( QStringLiteral( "Labels" ),        this );
        _showLinesCheck  = new QCheckBox( QStringLiteral( "Line Numbers" ),  this );
        _showLabelsCheck->setChecked( true );
        _showLinesCheck->setChecked( true );

        auto* const copyBtn { new QPushButton( QStringLiteral( "Copy" ), this ) };
        copyBtn->setToolTip( QStringLiteral( "Copy formatted disassembly to clipboard" ) );

        toolbar->addWidget( _wholeSegCheck   );
        toolbar->addWidget( _showLabelsCheck );
        toolbar->addWidget( _showLinesCheck  );
        toolbar->addStretch( 1 );
        toolbar->addWidget( copyBtn );
        layout->addLayout( toolbar );

        _summaryLabel = new QLabel( QStringLiteral( "Select a LEDATA, LIDATA, COMDAT, or SEGDEF record to disassemble." ), this );
        layout->addWidget( _summaryLabel );

        _table = new QTableWidget( this );
        _table->setColumnCount( 4 );
        _table->setHorizontalHeaderLabels( {
            QStringLiteral( "Offset" ),
            QStringLiteral( "Bytes" ),
            QStringLiteral( "Instruction" ),
            QStringLiteral( "Annotations (FIXUPP / Labels)" )
        } );
        _table->setFont( QFontDatabase::systemFont( QFontDatabase::FixedFont ) );
        _table->setEditTriggers( QAbstractItemView::NoEditTriggers );
        _table->setSelectionBehavior( QAbstractItemView::SelectRows );
        _table->setSelectionMode( QAbstractItemView::SingleSelection );
        _table->setAlternatingRowColors( true );
        _table->verticalHeader( )->setVisible( false );
        _table->verticalHeader( )->setDefaultSectionSize( 20 );
        _table->horizontalHeader( )->setStretchLastSection( true );
        _table->setColumnWidth( 0, 95  );
        _table->setColumnWidth( 1, 180 );
        _table->setColumnWidth( 2, 260 );
        layout->addWidget( _table, 1 );

        connect( _bitModeCombo,    &QComboBox::currentIndexChanged, this, &DisassemblyViewWidget::_RebuildDisassembly );
        connect( _syntaxCombo,     &QComboBox::currentIndexChanged, this, &DisassemblyViewWidget::_RebuildDisassembly );
        connect( _wholeSegCheck,   &QCheckBox::toggled,             this, &DisassemblyViewWidget::_RebuildDisassembly );
        connect( _showLabelsCheck, &QCheckBox::toggled,             this, &DisassemblyViewWidget::_PopulateTable      );
        connect( _showLinesCheck,  &QCheckBox::toggled,             this, &DisassemblyViewWidget::_PopulateTable      );
        connect( copyBtn,          &QPushButton::clicked,           this, &DisassemblyViewWidget::_OnCopyDisassembly  );
        connect( _table,           &QTableWidget::itemSelectionChanged, this, &DisassemblyViewWidget::_OnSelectionChanged );
        connect( _table,           &QTableWidget::cellDoubleClicked,    this, &DisassemblyViewWidget::_OnRowDoubleClicked );
    }

    void DisassemblyViewWidget::LoadRecord( RecordLocation const& location ) {
        _location = location;

        bool isSegdef { false };
        bool isComdat { false };
        if ( ( _workspace != nullptr ) && location.IsValid( ) ) {
            if ( OmfDocument const* const doc { _workspace->GetDocument( location.documentIndex ) }; doc != nullptr ) {
                if ( Omf::OmfRecord const* const rec { doc->GetRecordAt( location ) }; rec != nullptr ) {
                    isSegdef = ( rec->As<Omf::OmfSegdefRecord>( ) != nullptr );
                    isComdat = ( rec->As<Omf::OmfComdatRecord>( ) != nullptr );
                }
            }
        }

        _wholeSegCheck->blockSignals( true );
        if ( isSegdef ) {
            _wholeSegCheck->setChecked( true );
            _wholeSegCheck->setEnabled( false );
        } else if ( isComdat ) {
            _wholeSegCheck->setChecked( false );
            _wholeSegCheck->setEnabled( false );
        } else {
            _wholeSegCheck->setEnabled( true );
        }
        _wholeSegCheck->blockSignals( false );

        _RebuildDisassembly( );
    }

    void DisassemblyViewWidget::Clear( ) {
        _location = RecordLocation { };
        _result   = DisasmResult { };
        _rowToInsnIndex.clear( );
        _table->setRowCount( 0 );
        _summaryLabel->setText( QStringLiteral( "No record selected." ) );
    }

    void DisassemblyViewWidget::_RebuildDisassembly( ) {
        _result = DisasmResult { };
        if ( ( _workspace == nullptr ) || !_location.IsValid( ) ) {
            _PopulateTable( );
            return;
        }
        OmfDocument const* const doc { _workspace->GetDocument( _location.documentIndex ) };
        if ( doc == nullptr ) {
            _PopulateTable( );
            return;
        }

        DisasmOptions opts;
        opts.bitMode         = static_cast<DisasmBitMode>( _bitModeCombo->currentData( ).toInt( ) );
        opts.syntax          = static_cast<DisasmSyntax>( _syntaxCombo->currentData( ).toInt( ) );
        opts.wholeSegment    = _wholeSegCheck->isChecked( );
        opts.displaySettings = _workspace->GetDisplaySettings( );

        _result = X86Disassembler::Disassemble( *doc, _location, opts );
        _PopulateTable( );
    }

    void DisassemblyViewWidget::_PopulateTable( ) {
        _syncingSelection = true;
        _table->setRowCount( 0 );
        _rowToInsnIndex.clear( );

        if ( _result.instructions.empty( ) ) {
            _summaryLabel->setText(
                _result.headerSummary.isEmpty( )
                    ? QStringLiteral( "No code/data bytes to disassemble." )
                    : ( _result.headerSummary + QStringLiteral( " (empty)" ) )
            );
            _syncingSelection = false;
            return;
        }

        _summaryLabel->setText( _result.headerSummary );

        bool const showLabels  { _showLabelsCheck->isChecked( ) };
        bool const showLines   { _showLinesCheck->isChecked( )  };
        int const  offsetWidth { _result.resolved32Bit ? 8 : 4  };

        QFont boldFont { _table->font( ) };
        boldFont.setBold( true );
        QColor const labelColor { palette( ).color( QPalette::Link ) };
        QColor const lineColor  { palette( ).color( QPalette::PlaceholderText ) };
        QColor const fixupTint  { QColor( 147, 51, 234, 38 ) };

        for ( std::size_t i { }, limit { _result.instructions.size( ) }; i < limit; ++i ) {
            DisasmInstruction const& insn { _result.instructions[i] };

            if ( showLines && !insn.lineNumbers.empty( ) ) {
                QStringList lnStrs;
                for ( std::uint16_t const ln : insn.lineNumbers ) {
                    lnStrs.append( QString::number( ln ) );
                }
                int const row { _table->rowCount( ) };
                _table->insertRow( row );
                _rowToInsnIndex.push_back( -1 );
                auto* const hdr { new QTableWidgetItem( QStringLiteral( "; Line %1" ).arg( lnStrs.join( QStringLiteral( ", " ) ) ) ) };
                hdr->setForeground( lineColor );
                _table->setItem( row, 0, new QTableWidgetItem( ) );
                _table->setItem( row, 1, new QTableWidgetItem( ) );
                _table->setItem( row, 2, hdr );
                _table->setItem( row, 3, new QTableWidgetItem( ) );
            }

            if ( showLabels && !insn.labels.empty( ) ) {
                for ( QString const& lbl : insn.labels ) {
                    int const row { _table->rowCount( ) };
                    _table->insertRow( row );
                    _rowToInsnIndex.push_back( -1 );
                    auto* const lblItem { new QTableWidgetItem( lbl + QLatin1Char( ':' ) ) };
                    lblItem->setFont( boldFont );
                    lblItem->setForeground( labelColor );
                    _table->setItem( row, 0, new QTableWidgetItem( FormatHex( insn.segmentOffset, offsetWidth ) ) );
                    _table->setItem( row, 1, new QTableWidgetItem( ) );
                    _table->setItem( row, 2, lblItem );
                    _table->setItem( row, 3, new QTableWidgetItem( ) );
                }
            }

            QString bytesStr;
            for ( std::size_t b { }, bLim { insn.bytes.size( ) }; b < bLim; ++b ) {
                if ( b > 0u ) { bytesStr.append( QLatin1Char( ' ' ) ); }
                bytesStr.append( QStringLiteral( "%1" ).arg( static_cast<unsigned>( insn.bytes[b] ), 2, 16, QLatin1Char( '0' ) ).toUpper( ) );
            }

            QStringList annots;
            for ( AttachedFixupSpan const& fx : insn.fixups ) {
                annots.append( QStringLiteral( "FIXUPP %1 (%2) -> %3" )
                    .arg( fx.locationLabel, fx.isSegmentRel ? QStringLiteral( "Seg-Rel" ) : QStringLiteral( "Self-Rel" ), fx.targetSummary ) );
            }

            int const row { _table->rowCount( ) };
            _table->insertRow( row );
            _rowToInsnIndex.push_back( static_cast<int>( i ) );

            auto* const offItem  { new QTableWidgetItem( FormatHex( insn.segmentOffset, offsetWidth ) ) };
            auto* const bytItem  { new QTableWidgetItem( bytesStr ) };
            auto* const insItem  { new QTableWidgetItem( insn.text ) };
            auto* const annItem  { new QTableWidgetItem( annots.join( QStringLiteral( " | " ) ) ) };

            if ( !insn.fixups.empty( ) ) {
                offItem->setBackground( fixupTint );
                bytItem->setBackground( fixupTint );
                insItem->setBackground( fixupTint );
                annItem->setBackground( fixupTint );
                annItem->setToolTip( QStringLiteral( "Double-click to jump to FIXUPP record" ) );
            }

            _table->setItem( row, 0, offItem );
            _table->setItem( row, 1, bytItem );
            _table->setItem( row, 2, insItem );
            _table->setItem( row, 3, annItem );
        }

        _table->resizeColumnToContents( 0 );
        _table->resizeColumnToContents( 1 );
        _table->resizeColumnToContents( 2 );
        _syncingSelection = false;
    }

    void DisassemblyViewWidget::SelectInstructionForDataOffset(
        RecordLocation const& dataLocation,
        std::size_t const     dataByteOffset
    ) {
        if ( _syncingSelection ) {
            return;
        }
        for ( std::size_t row { }, limit { _rowToInsnIndex.size( ) }; row < limit; ++row ) {
            int const insnIdx { _rowToInsnIndex[row] };
            if ( insnIdx < 0 ) {
                continue;
            }
            DisasmInstruction const& insn { _result.instructions[static_cast<std::size_t>( insnIdx )] };
            if ( ( insn.sourceDataLocation == dataLocation ) &&
                 ( dataByteOffset >= insn.recordByteOffset ) &&
                 ( dataByteOffset < ( insn.recordByteOffset + insn.length ) ) )
            {
                _syncingSelection = true;
                _table->selectRow( static_cast<int>( row ) );
                _table->scrollToItem( _table->item( static_cast<int>( row ), 0 ) );
                _syncingSelection = false;
                return;
            }
        }
    }

    void DisassemblyViewWidget::_OnSelectionChanged( ) {
        if ( _syncingSelection ) {
            return;
        }
        int const row { _table->currentRow( ) };
        if ( ( row < 0 ) || ( static_cast<std::size_t>( row ) >= _rowToInsnIndex.size( ) ) ) {
            return;
        }
        int const insnIdx { _rowToInsnIndex[static_cast<std::size_t>( row )] };
        if ( ( insnIdx < 0 ) || ( static_cast<std::size_t>( insnIdx ) >= _result.instructions.size( ) ) ) {
            return;
        }
        DisasmInstruction const& insn { _result.instructions[static_cast<std::size_t>( insnIdx )] };
        emit InstructionByteRangeSelected( insn.sourceDataLocation, insn.recordByteOffset, insn.length );
    }

    void DisassemblyViewWidget::_OnRowDoubleClicked( int const row, int const /*column*/ ) {
        if ( ( row < 0 ) || ( static_cast<std::size_t>( row ) >= _rowToInsnIndex.size( ) ) ) {
            return;
        }
        int const insnIdx { _rowToInsnIndex[static_cast<std::size_t>( row )] };
        if ( ( insnIdx < 0 ) || ( static_cast<std::size_t>( insnIdx ) >= _result.instructions.size( ) ) ) {
            return;
        }
        DisasmInstruction const& insn { _result.instructions[static_cast<std::size_t>( insnIdx )] };
        if ( !insn.fixups.empty( ) && insn.fixups.front( ).fixuppLocation.IsValid( ) ) {
            emit NavigateToLocation( insn.fixups.front( ).fixuppLocation );
        }
    }

    void DisassemblyViewWidget::_OnCopyDisassembly( ) {
        if ( QClipboard* const cb { QApplication::clipboard( ) }; cb != nullptr ) {
            cb->setText( X86Disassembler::FormatAsText( _result, _showLabelsCheck->isChecked( ), _showLinesCheck->isChecked( ) ) );
        }
    }

} // namespace OmfExplorer

