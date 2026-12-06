#include "ui/SpecializedEditors.h"

#include "core/UndoCommands.h"

#include <cstddef>
#include <cstdint>

#include <string>
#include <utility>
#include <variant>
#include <vector>

#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QTableWidget>
#include <QVBoxLayout>

namespace OmfExplorer {

    namespace {

        bool ParseUInt32Input( QString const& text, std::uint32_t& outVal ) {
            QString const trimmed { text.trimmed( ) };
            if ( trimmed.isEmpty( ) ) {
                return false;
            }
            bool ok { false };
            int const base { trimmed.startsWith( QStringLiteral( "0x" ), Qt::CaseInsensitive ) ? 16 : 10 };
            unsigned long const val { trimmed.toULong( &ok, base ) };
            if ( !ok ) {
                return false;
            }
            outVal = static_cast<std::uint32_t>( val );
            return true;
        }

        void PopulateNameCombo(
            QComboBox* const                                     combo,
            std::vector<std::pair<std::uint16_t, QString>> const& names,
            std::uint16_t const                                  selectedValue
        ) {
            combo->clear( );
            combo->addItem( QStringLiteral( "#0 (none)" ), 0u );
            int selIdx { 0 };
            for ( auto const& [idx, name] : names ) {
                combo->addItem( QStringLiteral( "#%1 \"%2\"" ).arg( idx ).arg( name ), static_cast<unsigned int>( idx ) );
                if ( idx == selectedValue ) {
                    selIdx = combo->count( ) - 1;
                }
            }
            if ( ( selectedValue != 0u ) && ( selIdx == 0 ) ) {
                combo->addItem( QStringLiteral( "#%1 <out-of-range>" ).arg( selectedValue ), static_cast<unsigned int>( selectedValue ) );
                selIdx = combo->count( ) - 1;
            }
            combo->setCurrentIndex( selIdx );
        }

    } // anonymous namespace

    //=========================================================================
    // SegdefDesignerWidget
    //=========================================================================

    SegdefDesignerWidget::SegdefDesignerWidget( OmfWorkspace* const workspace, QWidget* const parent ):
        QWidget    { parent    },
        _workspace { workspace }
    {
        auto* const mainLayout { new QVBoxLayout( this ) };
        auto* const form       { new QFormLayout( ) };

        _is32BitCheck = new QCheckBox( QStringLiteral( "32-bit SEGDEF32 (0x99)" ), this );

        _alignCombo = new QComboBox( this );
        _alignCombo->addItem( QStringLiteral( "0 - Absolute (Frame + Offset)" ), 0u );
        _alignCombo->addItem( QStringLiteral( "1 - Byte Relocatable" ),          1u );
        _alignCombo->addItem( QStringLiteral( "2 - Word Relocatable (2B)" ),     2u );
        _alignCombo->addItem( QStringLiteral( "3 - Paragraph Relocatable (16B)" ), 3u );
        _alignCombo->addItem( QStringLiteral( "4 - Page Relocatable (256B)" ),   4u );
        _alignCombo->addItem( QStringLiteral( "5 - Dword Relocatable (4B)" ),    5u );
        _alignCombo->addItem( QStringLiteral( "6 - LTL Paragraph" ),             6u );

        _combineCombo = new QComboBox( this );
        _combineCombo->addItem( QStringLiteral( "0 - Private" ),  0u );
        _combineCombo->addItem( QStringLiteral( "2 - Public" ),   2u );
        _combineCombo->addItem( QStringLiteral( "4 - Public" ),   4u );
        _combineCombo->addItem( QStringLiteral( "5 - Stack" ),    5u );
        _combineCombo->addItem( QStringLiteral( "6 - Common" ),   6u );
        _combineCombo->addItem( QStringLiteral( "7 - Public" ),   7u );

        _bigCheck      = new QCheckBox( QStringLiteral( "Big (B=1: 64 KiB for 16-bit / 4 GiB for 32-bit)" ), this );
        _use32Check    = new QCheckBox( QStringLiteral( "Use32 (P=1: 32-bit segment)" ), this );
        _absFrameEdit  = new QLineEdit( this );
        _absOffsetEdit = new QLineEdit( this );
        _lengthEdit    = new QLineEdit( this );
        _segNameCombo  = new QComboBox( this );
        _classNameCombo = new QComboBox( this );
        _ovlNameCombo  = new QComboBox( this );
        _acbpByteLabel = new QLabel( QStringLiteral( "ACBP Byte: 0x00" ), this );

        form->addRow( QStringLiteral( "Format:" ),          _is32BitCheck   );
        form->addRow( QStringLiteral( "Alignment (A):" ),   _alignCombo     );
        form->addRow( QStringLiteral( "Combination (C):" ), _combineCombo   );
        form->addRow( QStringLiteral( "Big Bit (B):" ),     _bigCheck       );
        form->addRow( QStringLiteral( "Use32 Bit (P):" ),   _use32Check     );
        form->addRow( QStringLiteral( "Encoded ACBP:" ),    _acbpByteLabel  );
        form->addRow( QStringLiteral( "Absolute Frame:" ),  _absFrameEdit   );
        form->addRow( QStringLiteral( "Absolute Offset:" ), _absOffsetEdit  );
        form->addRow( QStringLiteral( "Segment Length:" ),  _lengthEdit     );
        form->addRow( QStringLiteral( "Segment Name:" ),    _segNameCombo   );
        form->addRow( QStringLiteral( "Class Name:" ),      _classNameCombo );
        form->addRow( QStringLiteral( "Overlay Name:" ),    _ovlNameCombo   );

        mainLayout->addLayout( form );

        _applyBtn = new QPushButton( QStringLiteral( "Apply SEGDEF Changes" ), this );
        mainLayout->addWidget( _applyBtn, 0, Qt::AlignRight );
        mainLayout->addStretch( 1 );

        connect( _alignCombo,   &QComboBox::currentIndexChanged, this, &SegdefDesignerWidget::_UpdateAcbpPreview );
        connect( _combineCombo, &QComboBox::currentIndexChanged, this, &SegdefDesignerWidget::_UpdateAcbpPreview );
        connect( _bigCheck,     &QCheckBox::toggled,             this, &SegdefDesignerWidget::_UpdateAcbpPreview );
        connect( _use32Check,   &QCheckBox::toggled,             this, &SegdefDesignerWidget::_UpdateAcbpPreview );
        connect( _applyBtn,     &QPushButton::clicked,           this, &SegdefDesignerWidget::_ApplyChanges      );
    }

    void SegdefDesignerWidget::LoadRecord( RecordLocation const& location ) {
        _location = location;
        if ( _workspace == nullptr ) {
            return;
        }
        OmfDocument const* const doc { _workspace->GetDocument( location.documentIndex ) };
        if ( doc == nullptr ) {
            return;
        }
        Omf::OmfSegdefRecord const* const seg { doc->GetRecordAt( location ) ? doc->GetRecordAt( location )->As<Omf::OmfSegdefRecord>( ) : nullptr };
        if ( seg == nullptr ) {
            return;
        }

        _loading = true;
        _is32BitCheck->setChecked( seg->Is32Bit( ) );

        int const aIdx { _alignCombo->findData( static_cast<unsigned int>( seg->GetAlignment( ) ) ) };
        if ( aIdx >= 0 ) { _alignCombo->setCurrentIndex( aIdx ); }

        int const cIdx { _combineCombo->findData( static_cast<unsigned int>( seg->GetCombination( ) ) ) };
        if ( cIdx >= 0 ) { _combineCombo->setCurrentIndex( cIdx ); }

        _bigCheck->setChecked( seg->IsMaxLength( ) );
        _use32Check->setChecked( seg->IsUse32( ) );
        _absFrameEdit->setText( QStringLiteral( "0x%1" ).arg( seg->GetAbsoluteFrame( ).value_or( 0u ), 4, 16, QLatin1Char( '0' ) ).toUpper( ) );
        _absOffsetEdit->setText( QStringLiteral( "0x%1" ).arg( seg->GetAbsoluteOffset( ).value_or( 0u ), 2, 16, QLatin1Char( '0' ) ).toUpper( ) );
        _lengthEdit->setText( QStringLiteral( "0x%1" ).arg( seg->GetSegmentLength( ), 0, 16 ).toUpper( ) );

        auto const names { doc->ListLogicalNames( location.moduleIndex, _workspace->GetDisplaySettings( ).codePage ) };
        PopulateNameCombo( _segNameCombo,   names, seg->GetSegmentNameIndex( ).value );
        PopulateNameCombo( _classNameCombo, names, seg->GetClassNameIndex( ).value   );
        PopulateNameCombo( _ovlNameCombo,   names, seg->GetOverlayNameIndex( ).value );

        _loading = false;
        _UpdateAcbpPreview( );
    }

    void SegdefDesignerWidget::_UpdateAcbpPreview( ) {
        std::uint8_t const a { static_cast<std::uint8_t>( _alignCombo->currentData( ).toUInt( ) & 0x07u )   };
        std::uint8_t const c { static_cast<std::uint8_t>( _combineCombo->currentData( ).toUInt( ) & 0x07u ) };
        std::uint8_t const b { static_cast<std::uint8_t>( _bigCheck->isChecked( )   ? 1u : 0u ) };
        std::uint8_t const p { static_cast<std::uint8_t>( _use32Check->isChecked( ) ? 1u : 0u ) };
        std::uint8_t const acbp { static_cast<std::uint8_t>( ( a << 5u ) | ( c << 2u ) | ( b << 1u ) | p ) };

        _acbpByteLabel->setText( QStringLiteral( "ACBP = 0x%1 (binary %2)" )
            .arg( acbp, 2, 16, QLatin1Char( '0' ) ).toUpper( )
            .arg( acbp, 8,  2, QLatin1Char( '0' ) ) );

        bool const isAbs { a == 0u };
        _absFrameEdit->setEnabled( isAbs );
        _absOffsetEdit->setEnabled( isAbs );
    }

    void SegdefDesignerWidget::_ApplyChanges( ) {
        if ( _loading || ( _workspace == nullptr ) ) {
            return;
        }
        OmfDocument* const doc { _workspace->GetDocument( _location.documentIndex ) };
        if ( doc == nullptr ) {
            return;
        }
        Omf::OmfRecord const* const cur { doc->GetRecordAt( _location ) };
        if ( ( cur == nullptr ) || ( cur->As<Omf::OmfSegdefRecord>( ) == nullptr ) ) {
            return;
        }

        std::uint32_t segLen { };
        if ( !ParseUInt32Input( _lengthEdit->text( ), segLen ) ) {
            QMessageBox::warning( this, QStringLiteral( "Invalid Segment Length" ), QStringLiteral( "Enter a valid decimal or 0x-prefixed hexadecimal length." ) );
            return;
        }

        auto cloned { cur->Clone( ) };
        auto* const seg { cloned->As<Omf::OmfSegdefRecord>( ) };
        seg->SetIs32Bit( _is32BitCheck->isChecked( ) );
        seg->SetAlignment( static_cast<Omf::OmfSegdefRecord::Alignment>( _alignCombo->currentData( ).toUInt( ) ) );
        seg->SetCombination( static_cast<Omf::OmfSegdefRecord::Combination>( _combineCombo->currentData( ).toUInt( ) ) );
        seg->SetMaxLength( _bigCheck->isChecked( ) );
        seg->SetUse32( _use32Check->isChecked( ) );
        seg->SetSegmentLength( segLen );
        seg->SetSegmentNameIndex( Omf::NameIndex { static_cast<std::uint16_t>( _segNameCombo->currentData( ).toUInt( ) ) } );
        seg->SetClassNameIndex(   Omf::NameIndex { static_cast<std::uint16_t>( _classNameCombo->currentData( ).toUInt( ) ) } );
        seg->SetOverlayNameIndex( Omf::NameIndex { static_cast<std::uint16_t>( _ovlNameCombo->currentData( ).toUInt( ) ) } );

        if ( seg->GetAlignment( ) == Omf::OmfSegdefRecord::Alignment::Absolute ) {
            std::uint32_t frame { };
            std::uint32_t off   { };
            if ( !ParseUInt32Input( _absFrameEdit->text( ), frame ) || !ParseUInt32Input( _absOffsetEdit->text( ), off ) ) {
                QMessageBox::warning( this, QStringLiteral( "Invalid Absolute Address" ), QStringLiteral( "Enter valid hex or decimal frame and offset values." ) );
                return;
            }
            seg->SetAbsoluteAddress( static_cast<std::uint16_t>( frame & 0xFFFFu ), static_cast<std::uint8_t>( off & 0xFFu ) );
        }

        doc->GetUndoStack( ).Push(
            std::make_unique<ModifyRecordCommand>( doc, _location, std::move( cloned ), QStringLiteral( "Edit SEGDEF" ) )
        );
        _workspace->NotifyDocumentChanged( _location.documentIndex );
        emit RecordModified( _location );
    }

    //=========================================================================
    // FixuppBuilderWidget
    //=========================================================================

    FixuppBuilderWidget::FixuppBuilderWidget( OmfWorkspace* const workspace, QWidget* const parent ):
        QWidget    { parent    },
        _workspace { workspace }
    {
        auto* const mainLayout { new QVBoxLayout( this ) };

        auto* const btnRow { new QHBoxLayout( ) };
        auto* const addThreadBtn { new QPushButton( QStringLiteral( "+ Thread" ), this ) };
        auto* const addFixupBtn  { new QPushButton( QStringLiteral( "+ Fixup"  ), this ) };
        auto* const removeBtn    { new QPushButton( QStringLiteral( "Remove"   ), this ) };
        btnRow->addWidget( addThreadBtn );
        btnRow->addWidget( addFixupBtn );
        btnRow->addWidget( removeBtn );
        btnRow->addStretch( 1 );
        mainLayout->addLayout( btnRow );

        _table = new QTableWidget( this );
        _table->setColumnCount( 4 );
        _table->setHorizontalHeaderLabels( { QStringLiteral( "#" ), QStringLiteral( "Kind" ), QStringLiteral( "Offset / Thread" ), QStringLiteral( "Details" ) } );
        _table->setSelectionBehavior( QAbstractItemView::SelectRows );
        _table->setSelectionMode( QAbstractItemView::SingleSelection );
        _table->setEditTriggers( QAbstractItemView::NoEditTriggers );
        _table->horizontalHeader( )->setStretchLastSection( true );
        _table->verticalHeader( )->setVisible( false );
        mainLayout->addWidget( _table, 1 );

        auto* const form { new QFormLayout( ) };
        _modeCombo          = new QComboBox( this );
        _modeCombo->addItem( QStringLiteral( "Fixup Subrecord"  ), 0 );
        _modeCombo->addItem( QStringLiteral( "Thread Subrecord" ), 1 );
        _modeCombo->setEnabled( false );

        _segRelOrFrameCheck = new QCheckBox( QStringLiteral( "Segment-Relative (or Frame Thread)" ), this );
        _locOrThreadCombo   = new QComboBox( this );
        _locOrThreadCombo->addItem( QStringLiteral( "0 - LowByte / Thread 0" ),          0u );
        _locOrThreadCombo->addItem( QStringLiteral( "1 - Offset16 / Thread 1" ),         1u );
        _locOrThreadCombo->addItem( QStringLiteral( "2 - SegmentBase / Thread 2" ),      2u );
        _locOrThreadCombo->addItem( QStringLiteral( "3 - FarPtr 16:16 / Thread 3" ),     3u );
        _locOrThreadCombo->addItem( QStringLiteral( "4 - HighByte" ),                    4u );
        _locOrThreadCombo->addItem( QStringLiteral( "5 - LoaderResolved16" ),            5u );
        _locOrThreadCombo->addItem( QStringLiteral( "9 - Offset32" ),                    9u );
        _locOrThreadCombo->addItem( QStringLiteral( "11 - FarPtr 16:32" ),              11u );
        _locOrThreadCombo->addItem( QStringLiteral( "13 - LoaderResolved32" ),          13u );

        _dataOffsetEdit    = new QLineEdit( this );
        _frameThreadCheck  = new QCheckBox( QStringLiteral( "Frame uses thread" ), this );
        _frameMethodSpin   = new QSpinBox( this );  _frameMethodSpin->setRange( 0, 5 );
        _frameDatumEdit    = new QLineEdit( this );
        _targetThreadCheck = new QCheckBox( QStringLiteral( "Target uses thread" ), this );
        _targetMethodSpin  = new QSpinBox( this );  _targetMethodSpin->setRange( 0, 7 );
        _targetDatumEdit   = new QLineEdit( this );
        _hasDispCheck      = new QCheckBox( QStringLiteral( "Has Target Displacement" ), this );
        _dispEdit          = new QLineEdit( this );

        form->addRow( QStringLiteral( "Subrecord:" ),        _modeCombo          );
        form->addRow( QStringLiteral( "Mode Flag:" ),        _segRelOrFrameCheck );
        form->addRow( QStringLiteral( "Location / Thd#:" ),  _locOrThreadCombo   );
        form->addRow( QStringLiteral( "Data Offset:" ),      _dataOffsetEdit     );
        form->addRow( QStringLiteral( "Frame Thread:" ),     _frameThreadCheck   );
        form->addRow( QStringLiteral( "Frame Method/Thd:" ), _frameMethodSpin    );
        form->addRow( QStringLiteral( "Frame Datum:" ),      _frameDatumEdit     );
        form->addRow( QStringLiteral( "Target Thread:" ),    _targetThreadCheck  );
        form->addRow( QStringLiteral( "Target Method/Thd:" ),_targetMethodSpin   );
        form->addRow( QStringLiteral( "Target Datum:" ),     _targetDatumEdit    );
        form->addRow( QStringLiteral( "Displacement:" ),     _hasDispCheck       );
        form->addRow( QStringLiteral( "Disp Value:" ),       _dispEdit           );
        mainLayout->addLayout( form );

        _applySubBtn = new QPushButton( QStringLiteral( "Apply Subrecord Edit" ), this );
        _applySubBtn->setEnabled( false );
        mainLayout->addWidget( _applySubBtn, 0, Qt::AlignRight );

        connect( addThreadBtn, &QPushButton::clicked, this, &FixuppBuilderWidget::_AddThread );
        connect( addFixupBtn,  &QPushButton::clicked, this, &FixuppBuilderWidget::_AddFixup );
        connect( removeBtn,    &QPushButton::clicked, this, &FixuppBuilderWidget::_RemoveSelected );
        connect( _applySubBtn, &QPushButton::clicked, this, &FixuppBuilderWidget::_ApplySubrecordEdit );
        connect( _table, &QTableWidget::currentCellChanged, this, [this]( int const row, int, int, int ) {
            _LoadSubrecordForm( row );
        } );
    }

    void FixuppBuilderWidget::LoadRecord( RecordLocation const& location ) {
        _location = location;
        _RebuildTable( );
    }

    void FixuppBuilderWidget::_RebuildTable( ) {
        _table->setRowCount( 0 );
        _selectedRow = -1;
        _applySubBtn->setEnabled( false );
        if ( _workspace == nullptr ) { return; }
        OmfDocument const* const doc { _workspace->GetDocument( _location.documentIndex ) };
        if ( doc == nullptr ) { return; }
        Omf::OmfFixuppRecord const* const fix { doc->GetRecordAt( _location ) ? doc->GetRecordAt( _location )->As<Omf::OmfFixuppRecord>( ) : nullptr };
        if ( fix == nullptr ) { return; }

        auto const& subs { fix->GetSubrecords( ) };
        _table->setRowCount( static_cast<int>( subs.size( ) ) );
        for ( std::size_t i { }, limit { subs.size( ) }; i < limit; ++i ) {
            int const row { static_cast<int>( i ) };
            _table->setItem( row, 0, new QTableWidgetItem( QString::number( row ) ) );
            if ( std::holds_alternative<Omf::OmfFixuppRecord::ThreadSubrecord>( subs[i] ) ) {
                auto const& ts { std::get<Omf::OmfFixuppRecord::ThreadSubrecord>( subs[i] ) };
                _table->setItem( row, 1, new QTableWidgetItem( ts.isFrameThread ? QStringLiteral( "FRAME THD" ) : QStringLiteral( "TARGET THD" ) ) );
                _table->setItem( row, 2, new QTableWidgetItem( QStringLiteral( "#%1" ).arg( ts.threadNumber ) ) );
                _table->setItem( row, 3, new QTableWidgetItem( QStringLiteral( "Method %1, Index #%2" ).arg( ts.method ).arg( ts.index ) ) );
            } else {
                auto const& fs { std::get<Omf::OmfFixuppRecord::FixupSubrecord>( subs[i] ) };
                _table->setItem( row, 1, new QTableWidgetItem( fs.isSegmentRelative ? QStringLiteral( "FIXUP (Seg)" ) : QStringLiteral( "FIXUP (Self)" ) ) );
                _table->setItem( row, 2, new QTableWidgetItem( QStringLiteral( "+0x%1" ).arg( fs.dataRecordOffset, 3, 16, QLatin1Char( '0' ) ).toUpper( ) ) );
                _table->setItem( row, 3, new QTableWidgetItem( QStringLiteral( "Loc=%1, F=%2(%3), T=%4(%5)" )
                    .arg( static_cast<unsigned>( fs.location ) )
                    .arg( fs.target.frameMethodOrThread ).arg( fs.target.frameDatum.value_or( 0u ) )
                    .arg( fs.target.targetMethodOrThread ).arg( fs.target.targetDatum.value_or( 0u ) ) ) );
            }
        }
        _table->resizeColumnsToContents( );
        if ( !subs.empty( ) ) {
            _table->selectRow( 0 );
            _LoadSubrecordForm( 0 );
        }
    }

    void FixuppBuilderWidget::_LoadSubrecordForm( int const row ) {
        _selectedRow = row;
        _applySubBtn->setEnabled( false );
        if ( ( row < 0 ) || ( _workspace == nullptr ) ) { return; }
        OmfDocument const* const doc { _workspace->GetDocument( _location.documentIndex ) };
        if ( doc == nullptr ) { return; }
        Omf::OmfFixuppRecord const* const fix { doc->GetRecordAt( _location ) ? doc->GetRecordAt( _location )->As<Omf::OmfFixuppRecord>( ) : nullptr };
        if ( ( fix == nullptr ) || ( static_cast<std::size_t>( row ) >= fix->GetSubrecords( ).size( ) ) ) { return; }

        _loading = true;
        auto const& sub { fix->GetSubrecords( )[static_cast<std::size_t>( row )] };
        bool const isThread { std::holds_alternative<Omf::OmfFixuppRecord::ThreadSubrecord>( sub ) };
        _modeCombo->setCurrentIndex( isThread ? 1 : 0 );

        _dataOffsetEdit->setEnabled( !isThread );
        _frameThreadCheck->setEnabled( !isThread );
        _frameDatumEdit->setEnabled( !isThread );
        _targetThreadCheck->setEnabled( !isThread );
        _targetMethodSpin->setEnabled( !isThread );
        _hasDispCheck->setEnabled( !isThread );
        _dispEdit->setEnabled( !isThread );

        if ( isThread ) {
            auto const& ts { std::get<Omf::OmfFixuppRecord::ThreadSubrecord>( sub ) };
            _segRelOrFrameCheck->setChecked( ts.isFrameThread );
            int const tIdx { _locOrThreadCombo->findData( static_cast<unsigned int>( ts.threadNumber ) ) };
            if ( tIdx >= 0 ) { _locOrThreadCombo->setCurrentIndex( tIdx ); }
            _frameMethodSpin->setValue( ts.method );
            _targetDatumEdit->setText( QString::number( ts.index ) );
            _dataOffsetEdit->clear( );
            _frameDatumEdit->clear( );
            _hasDispCheck->setChecked( false );
            _dispEdit->clear( );
        } else {
            auto const& fs { std::get<Omf::OmfFixuppRecord::FixupSubrecord>( sub ) };
            _segRelOrFrameCheck->setChecked( fs.isSegmentRelative );
            int const lIdx { _locOrThreadCombo->findData( static_cast<unsigned int>( fs.location ) ) };
            if ( lIdx >= 0 ) { _locOrThreadCombo->setCurrentIndex( lIdx ); }
            _dataOffsetEdit->setText( QStringLiteral( "0x%1" ).arg( fs.dataRecordOffset, 0, 16 ).toUpper( ) );
            _frameThreadCheck->setChecked( fs.target.frameUsesThread );
            _frameMethodSpin->setValue( fs.target.frameMethodOrThread );
            _frameDatumEdit->setText( QString::number( fs.target.frameDatum.value_or( 0u ) ) );
            _targetThreadCheck->setChecked( fs.target.targetUsesThread );
            _targetMethodSpin->setValue( fs.target.targetMethodOrThread );
            _targetDatumEdit->setText( QString::number( fs.target.targetDatum.value_or( 0u ) ) );
            _hasDispCheck->setChecked( fs.target.targetDisplacement.has_value( ) );
            _dispEdit->setText( QStringLiteral( "0x%1" ).arg( fs.target.targetDisplacement.value_or( 0u ), 0, 16 ).toUpper( ) );
        }
        _loading = false;
        _applySubBtn->setEnabled( true );
    }

    void FixuppBuilderWidget::_ApplySubrecordEdit( ) {
        if ( _loading || ( _selectedRow < 0 ) || ( _workspace == nullptr ) ) { return; }
        OmfDocument* const doc { _workspace->GetDocument( _location.documentIndex ) };
        if ( doc == nullptr ) { return; }
        Omf::OmfRecord const* const cur { doc->GetRecordAt( _location ) };
        if ( ( cur == nullptr ) || ( cur->As<Omf::OmfFixuppRecord>( ) == nullptr ) ) { return; }

        auto cloned { cur->Clone( ) };
        auto* const fix { cloned->As<Omf::OmfFixuppRecord>( ) };
        auto subs { fix->GetSubrecords( ) };
        if ( static_cast<std::size_t>( _selectedRow ) >= subs.size( ) ) { return; }

        auto& sub { subs[static_cast<std::size_t>( _selectedRow )] };
        if ( std::holds_alternative<Omf::OmfFixuppRecord::ThreadSubrecord>( sub ) ) {
            auto& ts { std::get<Omf::OmfFixuppRecord::ThreadSubrecord>( sub ) };
            std::uint32_t idxVal { };
            ParseUInt32Input( _targetDatumEdit->text( ), idxVal );
            ts.isFrameThread = _segRelOrFrameCheck->isChecked( );
            ts.threadNumber  = static_cast<std::uint8_t>( _locOrThreadCombo->currentData( ).toUInt( ) & 0x03u );
            ts.method        = static_cast<std::uint8_t>( _frameMethodSpin->value( ) & 0x07u );
            ts.index         = static_cast<std::uint16_t>( idxVal & 0xFFFFu );
        } else {
            auto& fs { std::get<Omf::OmfFixuppRecord::FixupSubrecord>( sub ) };
            std::uint32_t offVal { };
            std::uint32_t fDatum { };
            std::uint32_t tDatum { };
            std::uint32_t dVal   { };
            if ( !ParseUInt32Input( _dataOffsetEdit->text( ), offVal ) ) {
                QMessageBox::warning( this, QStringLiteral( "Invalid Data Offset" ), QStringLiteral( "Enter a valid hex or decimal offset (0..1023)." ) );
                return;
            }
            ParseUInt32Input( _frameDatumEdit->text( ),  fDatum );
            ParseUInt32Input( _targetDatumEdit->text( ), tDatum );
            ParseUInt32Input( _dispEdit->text( ),        dVal   );

            fs.isSegmentRelative           = _segRelOrFrameCheck->isChecked( );
            fs.location                    = static_cast<Omf::FixupLocationType>( _locOrThreadCombo->currentData( ).toUInt( ) );
            fs.dataRecordOffset            = static_cast<std::uint16_t>( offVal & 0x03FFu );
            fs.target.frameUsesThread      = _frameThreadCheck->isChecked( );
            fs.target.frameMethodOrThread  = static_cast<std::uint8_t>( _frameMethodSpin->value( ) & 0x07u );
            fs.target.frameDatum           = ( !fs.target.frameUsesThread && ( fs.target.frameMethodOrThread <= 3u ) )
                ? std::optional<std::uint16_t> { static_cast<std::uint16_t>( fDatum & 0xFFFFu ) }
                : std::nullopt;
            fs.target.targetUsesThread     = _targetThreadCheck->isChecked( );
            fs.target.targetMethodOrThread = static_cast<std::uint8_t>( _targetMethodSpin->value( ) & 0x07u );
            fs.target.targetDatum          = !fs.target.targetUsesThread
                ? std::optional<std::uint16_t> { static_cast<std::uint16_t>( tDatum & 0xFFFFu ) }
                : std::nullopt;
            fs.target.targetDisplacement   = _hasDispCheck->isChecked( )
                ? std::optional<std::uint32_t> { dVal }
                : std::nullopt;
        }

        fix->SetSubrecords( std::move( subs ) );
        doc->GetUndoStack( ).Push(
            std::make_unique<ModifyRecordCommand>( doc, _location, std::move( cloned ), QStringLiteral( "Edit FIXUPP Subrecord" ) )
        );
        _workspace->NotifyDocumentChanged( _location.documentIndex );
        emit RecordModified( _location );
        _RebuildTable( );
    }

    void FixuppBuilderWidget::_AddThread( ) {
        if ( _workspace == nullptr ) { return; }
        OmfDocument* const doc { _workspace->GetDocument( _location.documentIndex ) };
        if ( doc == nullptr ) { return; }
        Omf::OmfRecord const* const cur { doc->GetRecordAt( _location ) };
        if ( ( cur == nullptr ) || ( cur->As<Omf::OmfFixuppRecord>( ) == nullptr ) ) { return; }

        auto cloned { cur->Clone( ) };
        Omf::OmfFixuppRecord::ThreadSubrecord ts;
        ts.isFrameThread = true;
        ts.threadNumber  = 0u;
        ts.method        = 0u;
        ts.index         = 1u;
        cloned->As<Omf::OmfFixuppRecord>( )->AddSubrecord( ts );

        doc->GetUndoStack( ).Push(
            std::make_unique<ModifyRecordCommand>( doc, _location, std::move( cloned ), QStringLiteral( "Add FIXUPP Thread" ) )
        );
        _workspace->NotifyDocumentChanged( _location.documentIndex );
        emit RecordModified( _location );
        _RebuildTable( );
    }

    void FixuppBuilderWidget::_AddFixup( ) {
        if ( _workspace == nullptr ) { return; }
        OmfDocument* const doc { _workspace->GetDocument( _location.documentIndex ) };
        if ( doc == nullptr ) { return; }
        Omf::OmfRecord const* const cur { doc->GetRecordAt( _location ) };
        if ( ( cur == nullptr ) || ( cur->As<Omf::OmfFixuppRecord>( ) == nullptr ) ) { return; }

        auto cloned { cur->Clone( ) };
        RecordSchema::AddListEntry( *cloned, QStringLiteral( "subrecords" ) );

        doc->GetUndoStack( ).Push(
            std::make_unique<ModifyRecordCommand>( doc, _location, std::move( cloned ), QStringLiteral( "Add FIXUPP Relocation" ) )
        );
        _workspace->NotifyDocumentChanged( _location.documentIndex );
        emit RecordModified( _location );
        _RebuildTable( );
    }

    void FixuppBuilderWidget::_RemoveSelected( ) {
        if ( ( _selectedRow < 0 ) || ( _workspace == nullptr ) ) { return; }
        OmfDocument* const doc { _workspace->GetDocument( _location.documentIndex ) };
        if ( doc == nullptr ) { return; }
        Omf::OmfRecord const* const cur { doc->GetRecordAt( _location ) };
        if ( ( cur == nullptr ) || ( cur->As<Omf::OmfFixuppRecord>( ) == nullptr ) ) { return; }

        auto cloned { cur->Clone( ) };
        if ( !RecordSchema::RemoveListEntry( *cloned, QStringLiteral( "subrecords" ), _selectedRow ) ) {
            return;
        }
        doc->GetUndoStack( ).Push(
            std::make_unique<ModifyRecordCommand>( doc, _location, std::move( cloned ), QStringLiteral( "Remove FIXUPP Subrecord" ) )
        );
        _workspace->NotifyDocumentChanged( _location.documentIndex );
        emit RecordModified( _location );
        _RebuildTable( );
    }

    //=========================================================================
    // ComentEditorWidget
    //=========================================================================

    ComentEditorWidget::ComentEditorWidget( OmfWorkspace* const workspace, QWidget* const parent ):
        QWidget    { parent    },
        _workspace { workspace }
    {
        auto* const mainLayout { new QVBoxLayout( this ) };
        auto* const form       { new QFormLayout( ) };

        _noPurgeCheck = new QCheckBox( QStringLiteral( "No Purge (NP — preserve during LIB edits)" ), this );
        _noListCheck  = new QCheckBox( QStringLiteral( "No List (NL — hide in listings)" ), this );

        _classPreset = new QComboBox( this );
        _classPreset->addItem( QStringLiteral( "0x00 - Translator" ),                 0x00u );
        _classPreset->addItem( QStringLiteral( "0x9D - Memory Model / Flags" ),       0x9Du );
        _classPreset->addItem( QStringLiteral( "0x9E - DOSSEG Segment Order" ),       0x9Eu );
        _classPreset->addItem( QStringLiteral( "0x9F - Default Library Name" ),       0x9Fu );
        _classPreset->addItem( QStringLiteral( "0xA0 - OMF Extensions" ),             0xA0u );
        _classPreset->addItem( QStringLiteral( "0xA1 - CodeView Symbolic Debug" ),    0xA1u );
        _classPreset->addItem( QStringLiteral( "0xA2 - Link Pass Separator" ),        0xA2u );
        _classPreset->addItem( QStringLiteral( "0xA3 - LIBMOD Library Module Name" ), 0xA3u );
        _classPreset->addItem( QStringLiteral( "0xA4 - EXESTR Executable String" ),   0xA4u );
        _classPreset->addItem( QStringLiteral( "0xA8 - WKEXT Weak Externals" ),       0xA8u );
        _classPreset->addItem( QStringLiteral( "0xE9 - Borland Dependency File" ),    0xE9u );
        _classPreset->addItem( QStringLiteral( "(Custom Class)" ),                    0x100u );

        _classRawSpin = new QSpinBox( this );
        _classRawSpin->setRange( 0, 255 );
        _classRawSpin->setDisplayIntegerBase( 16 );
        _classRawSpin->setPrefix( QStringLiteral( "0x" ) );

        _textEdit = new QPlainTextEdit( this );
        _textEdit->setPlaceholderText( QStringLiteral( "Comment payload text (encoded using active DOS code page)" ) );

        form->addRow( QStringLiteral( "Flags:" ),         _noPurgeCheck );
        form->addRow( QString { },                        _noListCheck  );
        form->addRow( QStringLiteral( "Class Preset:" ),  _classPreset  );
        form->addRow( QStringLiteral( "Class Byte:" ),    _classRawSpin );
        form->addRow( QStringLiteral( "Comment Text:" ),  _textEdit     );
        mainLayout->addLayout( form, 1 );

        _applyBtn = new QPushButton( QStringLiteral( "Apply COMENT Changes" ), this );
        mainLayout->addWidget( _applyBtn, 0, Qt::AlignRight );

        connect( _classPreset, &QComboBox::currentIndexChanged, this, [this]( int const idx ) {
            if ( _loading ) { return; }
            unsigned int const v { _classPreset->itemData( idx ).toUInt( ) };
            if ( v <= 255u ) { _classRawSpin->setValue( static_cast<int>( v ) ); }
        } );
        connect( _applyBtn, &QPushButton::clicked, this, &ComentEditorWidget::_ApplyChanges );
    }

    void ComentEditorWidget::LoadRecord( RecordLocation const& location ) {
        _location = location;
        if ( _workspace == nullptr ) { return; }
        OmfDocument const* const doc { _workspace->GetDocument( location.documentIndex ) };
        if ( doc == nullptr ) { return; }
        Omf::OmfComentRecord const* const c { doc->GetRecordAt( location ) ? doc->GetRecordAt( location )->As<Omf::OmfComentRecord>( ) : nullptr };
        if ( c == nullptr ) { return; }

        _loading = true;
        _noPurgeCheck->setChecked( c->IsNoPurge( ) );
        _noListCheck->setChecked( c->IsNoList( ) );
        _classRawSpin->setValue( c->GetCommentClass( ) );
        int const pIdx { _classPreset->findData( static_cast<unsigned int>( c->GetCommentClass( ) ) ) };
        _classPreset->setCurrentIndex( ( pIdx >= 0 ) ? pIdx : ( _classPreset->count( ) - 1 ) );

        auto const rawSpan { c->GetCommentData( ) };
        std::string_view const rawSv( reinterpret_cast<char const*>( rawSpan.data( ) ), rawSpan.size( ) );
        _textEdit->setPlainText( DecodeToQString( rawSv, _workspace->GetDisplaySettings( ).codePage ) );
        _loading = false;
    }

    void ComentEditorWidget::_ApplyChanges( ) {
        if ( _loading || ( _workspace == nullptr ) ) { return; }
        OmfDocument* const doc { _workspace->GetDocument( _location.documentIndex ) };
        if ( doc == nullptr ) { return; }
        Omf::OmfRecord const* const cur { doc->GetRecordAt( _location ) };
        if ( ( cur == nullptr ) || ( cur->As<Omf::OmfComentRecord>( ) == nullptr ) ) { return; }

        QByteArray const utf8 { _textEdit->toPlainText( ).toUtf8( ) };
        auto const encoded { Omf::EncodeOmfStringUtf8( std::string_view( utf8.constData( ), static_cast<std::size_t>( utf8.size( ) ) ), _workspace->GetDisplaySettings( ).codePage ) };
        if ( !encoded.has_value( ) ) {
            QMessageBox::warning( this, QStringLiteral( "Code Page Error" ), QStringLiteral( "Comment text contains characters not representable in the active code page." ) );
            return;
        }

        std::vector<std::byte> bytes;
        bytes.reserve( encoded->size( ) );
        for ( char const ch : *encoded ) {
            bytes.push_back( static_cast<std::byte>( ch ) );
        }

        auto cloned { cur->Clone( ) };
        auto* const c { cloned->As<Omf::OmfComentRecord>( ) };
        c->SetNoPurge( _noPurgeCheck->isChecked( ) );
        c->SetNoList( _noListCheck->isChecked( ) );
        c->SetCommentClass( static_cast<std::uint8_t>( _classRawSpin->value( ) & 0xFF ) );
        c->SetCommentData( std::move( bytes ) );

        doc->GetUndoStack( ).Push(
            std::make_unique<ModifyRecordCommand>( doc, _location, std::move( cloned ), QStringLiteral( "Edit COMENT" ) )
        );
        _workspace->NotifyDocumentChanged( _location.documentIndex );
        emit RecordModified( _location );
    }

    //=========================================================================
    // DataFixupOverlayWidget
    //=========================================================================

    DataFixupOverlayWidget::DataFixupOverlayWidget( OmfWorkspace* const workspace, QWidget* const parent ):
        QWidget    { parent    },
        _workspace { workspace }
    {
        auto* const layout { new QVBoxLayout( this ) };
        _infoLabel = new QLabel( QStringLiteral( "Attached FIXUPP relocations (highlighted in Hex View)" ), this );
        layout->addWidget( _infoLabel );

        _table = new QTableWidget( this );
        _table->setColumnCount( 5 );
        _table->setHorizontalHeaderLabels( { QStringLiteral( "Data Offset" ), QStringLiteral( "Width" ), QStringLiteral( "Mode" ), QStringLiteral( "Location" ), QStringLiteral( "Resolved Target" ) } );
        _table->setSelectionBehavior( QAbstractItemView::SelectRows );
        _table->setSelectionMode( QAbstractItemView::SingleSelection );
        _table->setEditTriggers( QAbstractItemView::NoEditTriggers );
        _table->horizontalHeader( )->setStretchLastSection( true );
        _table->verticalHeader( )->setVisible( false );
        layout->addWidget( _table, 1 );

        connect( _table, &QTableWidget::cellDoubleClicked, this, [this]( int const row, int ) {
            if ( ( row >= 0 ) && ( static_cast<std::size_t>( row ) < _spans.size( ) ) ) {
                emit NavigateToLocation( _spans[static_cast<std::size_t>( row )].fixuppLocation );
            }
        } );
    }

    void DataFixupOverlayWidget::LoadRecord( RecordLocation const& location ) {
        _spans.clear( );
        _table->setRowCount( 0 );
        if ( _workspace == nullptr ) { return; }
        OmfDocument const* const doc { _workspace->GetDocument( location.documentIndex ) };
        if ( doc == nullptr ) { return; }

        _spans = RecordSchema::CollectAttachedFixups( *doc, location, _workspace->GetDisplaySettings( ) );
        _infoLabel->setText( QStringLiteral( "%1 attached FIXUPP relocation(s) — double-click to jump to FIXUPP record" ).arg( _spans.size( ) ) );

        _table->setRowCount( static_cast<int>( _spans.size( ) ) );
        for ( std::size_t i { }, limit { _spans.size( ) }; i < limit; ++i ) {
            int const row { static_cast<int>( i ) };
            auto const& sp { _spans[i] };
            _table->setItem( row, 0, new QTableWidgetItem( QStringLiteral( "+0x%1" ).arg( sp.byteOffset, 4, 16, QLatin1Char( '0' ) ).toUpper( ) ) );
            _table->setItem( row, 1, new QTableWidgetItem( QStringLiteral( "%1 B" ).arg( sp.byteLength ) ) );
            _table->setItem( row, 2, new QTableWidgetItem( sp.isSegmentRel ? QStringLiteral( "Seg-Rel" ) : QStringLiteral( "Self-Rel" ) ) );
            _table->setItem( row, 3, new QTableWidgetItem( sp.locationLabel ) );
            _table->setItem( row, 4, new QTableWidgetItem( sp.targetSummary ) );
        }
        _table->resizeColumnsToContents( );
    }

} // namespace OmfExplorer

