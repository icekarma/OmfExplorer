#include "ui/DiffDialog.h"

#include <algorithm>
#include <span>

#include <QAbstractItemView>
#include <QCheckBox>
#include <QColor>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFontDatabase>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QScrollBar>
#include <QSplitter>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QTabWidget>
#include <QTextEdit>
#include <QVBoxLayout>

namespace OmfExplorer {

    namespace {

        QString DiffKindLabel( DiffKind const kind ) {
            switch ( kind ) {
                case DiffKind::Unchanged: return QStringLiteral( "Same"     );
                case DiffKind::Modified:  return QStringLiteral( "Modified" );
                case DiffKind::Added:     return QStringLiteral( "Added"    );
                case DiffKind::Removed:   return QStringLiteral( "Removed"  );
            }
            return { };
        }

        QColor DiffKindTint( DiffKind const kind ) {
            switch ( kind ) {
                case DiffKind::Unchanged: return QColor( 0, 0, 0, 0 );
                case DiffKind::Modified:  return QColor( 245, 158, 11, 50 );
                case DiffKind::Added:     return QColor(  34, 197, 94, 50 );
                case DiffKind::Removed:   return QColor( 239,  68, 68, 50 );
            }
            return QColor( 0, 0, 0, 0 );
        }

        QString HtmlEscapeChar( QChar const ch ) {
            if ( ch == QLatin1Char( '&' ) ) { return QStringLiteral( "&amp;"  ); }
            if ( ch == QLatin1Char( '<' ) ) { return QStringLiteral( "&lt;"   ); }
            if ( ch == QLatin1Char( '>' ) ) { return QStringLiteral( "&gt;"   ); }
            if ( ch == QLatin1Char( ' ' ) ) { return QStringLiteral( "&nbsp;" ); }
            return QString( ch );
        }

        QString BuildHexDiffHtml(
            std::span<std::byte const> const primary,
            std::span<std::byte const> const other,
            Omf::CodePage const              codePage,
            bool const                       isLeftSide
        ) {
            constexpr std::size_t kCols     { 16u };
            constexpr std::size_t kMaxBytes { 16384u }; // keep HTML snappy on huge payloads
            std::size_t const     maxLen    { std::min<std::size_t>( std::max( primary.size( ), other.size( ) ), kMaxBytes ) };

            QString html;
            html.reserve( static_cast<qsizetype>( maxLen * 12u ) );
            html.append( QStringLiteral( "<pre style=\"margin:0;\">" ) );

            QString const diffBg    { isLeftSide ? QStringLiteral( "rgba(239,68,68,0.32)" ) : QStringLiteral( "rgba(34,197,94,0.32)" ) };
            QString const modBg     { QStringLiteral( "rgba(245,158,11,0.38)" ) };

            for ( std::size_t rowOff { }; rowOff < maxLen; rowOff += kCols ) {
                html.append( QStringLiteral( "<span style=\"color:#888888;\">%1:</span> " )
                    .arg( rowOff, 6, 16, QLatin1Char( '0' ) ).toUpper( ) );

                QString asciiHtml;
                for ( std::size_t c { }; c < kCols; ++c ) {
                    if ( c == 8u ) {
                        html.append( QLatin1Char( ' ' ) );
                    }
                    std::size_t const idx { rowOff + c };
                    bool const        hasPrim  { idx < primary.size( ) };
                    bool const        hasOther { idx < other.size( )   };

                    if ( !hasPrim ) {
                        if ( hasOther ) {
                            html.append( QStringLiteral( "<span style=\"background:%1;\">--</span> " ).arg( diffBg ) );
                            asciiHtml.append( QStringLiteral( "<span style=\"background:%1;\">&nbsp;</span>" ).arg( diffBg ) );
                        } else {
                            html.append( QStringLiteral( "   " ) );
                            asciiHtml.append( QStringLiteral( "&nbsp;" ) );
                        }
                        continue;
                    }

                    auto const    v       { static_cast<std::uint8_t>( primary[idx] ) };
                    QString const hexByte { QStringLiteral( "%1" ).arg( v, 2, 16, QLatin1Char( '0' ) ).toUpper( ) };
                    QChar         gutter  { QLatin1Char( '.' ) };
                    if ( ( v >= 0x20u ) && ( v <= 0x7Eu ) ) {
                        gutter = QLatin1Char( static_cast<char>( v ) );
                    } else if ( v >= 0x80u ) {
                        char const    rawCh { static_cast<char>( v ) };
                        QString const dec   { DecodeToQString( std::string_view { &rawCh, 1u }, codePage ) };
                        if ( ( dec.size( ) == 1 ) && dec[0].isPrint( ) ) {
                            gutter = dec[0];
                        }
                    }

                    if ( !hasOther ) {
                        html.append( QStringLiteral( "<span style=\"background:%1;font-weight:bold;\">%2</span> " ).arg( diffBg, hexByte ) );
                        asciiHtml.append( QStringLiteral( "<span style=\"background:%1;font-weight:bold;\">%2</span>" ).arg( diffBg, HtmlEscapeChar( gutter ) ) );
                    } else if ( primary[idx] != other[idx] ) {
                        html.append( QStringLiteral( "<span style=\"background:%1;font-weight:bold;\">%2</span> " ).arg( modBg, hexByte ) );
                        asciiHtml.append( QStringLiteral( "<span style=\"background:%1;font-weight:bold;\">%2</span>" ).arg( modBg, HtmlEscapeChar( gutter ) ) );
                    } else {
                        html.append( hexByte );
                        html.append( QLatin1Char( ' ' ) );
                        asciiHtml.append( HtmlEscapeChar( gutter ) );
                    }
                }

                html.append( QStringLiteral( " |" ) );
                html.append( asciiHtml );
                html.append( QStringLiteral( "|\n" ) );
            }

            if ( std::max( primary.size( ), other.size( ) ) > kMaxBytes ) {
                html.append( QStringLiteral( "\n... (display truncated at %1) ..." ).arg( FormatByteCount( kMaxBytes ) ) );
            }
            html.append( QStringLiteral( "</pre>" ) );
            return html;
        }

    } // anonymous namespace

    DiffDialog::DiffDialog(
        OmfWorkspace const* const workspace,
        CompareMode const         initialMode,
        int const                 activeDocIndex,
        QWidget* const            parent
    ):
        QDialog         { parent         },
        _workspace      { workspace      },
        _activeDocIndex { activeDocIndex }
    {
        setWindowTitle( QStringLiteral( "OMF Side-by-Side Diff" ) );
        resize( 1180, 780 );

        auto* const layout { new QVBoxLayout( this ) };
        layout->setSpacing( 6 );

        // Top selector bar
        auto* const topBar { new QHBoxLayout( ) };
        topBar->addWidget( new QLabel( QStringLiteral( "Mode:" ), this ) );
        _modeCombo = new QComboBox( this );
        _modeCombo->addItem( QStringLiteral( "File vs. Original On-Disk" ), static_cast<int>( CompareMode::AgainstOriginal ) );
        _modeCombo->addItem( QStringLiteral( "Compare Two Open Files" ),    static_cast<int>( CompareMode::TwoFiles        ) );
        _modeCombo->addItem( QStringLiteral( "Compare Two Modules" ),       static_cast<int>( CompareMode::TwoModules      ) );
        topBar->addWidget( _modeCombo );

        topBar->addSpacing( 8 );
        topBar->addWidget( new QLabel( QStringLiteral( "Left:" ), this ) );
        _leftDocCombo = new QComboBox( this );
        _leftModCombo = new QComboBox( this );
        topBar->addWidget( _leftDocCombo );
        topBar->addWidget( _leftModCombo );

        topBar->addSpacing( 8 );
        topBar->addWidget( new QLabel( QStringLiteral( "Right:" ), this ) );
        _rightDocCombo = new QComboBox( this );
        _rightModCombo = new QComboBox( this );
        topBar->addWidget( _rightDocCombo );
        topBar->addWidget( _rightModCombo );

        topBar->addStretch( 1 );
        _diffsOnlyCheck = new QCheckBox( QStringLiteral( "Differences Only" ), this );
        topBar->addWidget( _diffsOnlyCheck );
        layout->addLayout( topBar );

        _summaryLabel = new QLabel( this );
        layout->addWidget( _summaryLabel );

        // Main vertical splitter: upper record alignment table, lower field/hex diff tabs
        auto* const vSplitter { new QSplitter( Qt::Vertical, this ) };

        _recordTable = new QTableWidget( vSplitter );
        _recordTable->setColumnCount( 5 );
        _recordTable->setHorizontalHeaderLabels( {
            QStringLiteral( "Section" ),
            QStringLiteral( "Left Record" ),
            QStringLiteral( "Status" ),
            QStringLiteral( "Right Record" ),
            QStringLiteral( "Byte Diffs" )
        } );
        _recordTable->setEditTriggers( QAbstractItemView::NoEditTriggers );
        _recordTable->setSelectionBehavior( QAbstractItemView::SelectRows );
        _recordTable->setSelectionMode( QAbstractItemView::SingleSelection );
        _recordTable->setAlternatingRowColors( true );
        _recordTable->verticalHeader( )->setVisible( false );
        _recordTable->verticalHeader( )->setDefaultSectionSize( 22 );
        _recordTable->horizontalHeader( )->setStretchLastSection( true );
        _recordTable->setColumnWidth( 0, 190 );
        _recordTable->setColumnWidth( 1, 320 );
        _recordTable->setColumnWidth( 2, 85  );
        _recordTable->setColumnWidth( 3, 320 );
        vSplitter->addWidget( _recordTable );

        _detailTabs = new QTabWidget( vSplitter );

        // Tab 0: Decoded Field Diff
        _fieldTable = new QTableWidget( _detailTabs );
        _fieldTable->setColumnCount( 4 );
        _fieldTable->setHorizontalHeaderLabels( {
            QStringLiteral( "Field" ),
            QStringLiteral( "Left Value" ),
            QStringLiteral( "Status" ),
            QStringLiteral( "Right Value" )
        } );
        _fieldTable->setEditTriggers( QAbstractItemView::NoEditTriggers );
        _fieldTable->setSelectionBehavior( QAbstractItemView::SelectRows );
        _fieldTable->setAlternatingRowColors( true );
        _fieldTable->verticalHeader( )->setVisible( false );
        _fieldTable->verticalHeader( )->setDefaultSectionSize( 21 );
        _fieldTable->horizontalHeader( )->setStretchLastSection( true );
        _fieldTable->setColumnWidth( 0, 220 );
        _fieldTable->setColumnWidth( 1, 340 );
        _fieldTable->setColumnWidth( 2, 80  );
        _detailTabs->addTab( _fieldTable, QStringLiteral( "Field Diff" ) );

        // Tab 1: Synchronized Side-by-Side Hex Diff
        auto* const hexSplitter { new QSplitter( Qt::Horizontal, _detailTabs ) };
        QFont const monoFont    { QFontDatabase::systemFont( QFontDatabase::FixedFont ) };

        _leftHexEdit = new QTextEdit( hexSplitter );
        _leftHexEdit->setReadOnly( true );
        _leftHexEdit->setLineWrapMode( QTextEdit::NoWrap );
        _leftHexEdit->setFont( monoFont );

        _rightHexEdit = new QTextEdit( hexSplitter );
        _rightHexEdit->setReadOnly( true );
        _rightHexEdit->setLineWrapMode( QTextEdit::NoWrap );
        _rightHexEdit->setFont( monoFont );

        hexSplitter->addWidget( _leftHexEdit );
        hexSplitter->addWidget( _rightHexEdit );
        _detailTabs->addTab( hexSplitter, QStringLiteral( "Side-by-Side Hex Diff" ) );

        // Synchronize vertical scrollbars of the side-by-side hex panes
        connect( _leftHexEdit->verticalScrollBar( ), &QScrollBar::valueChanged, this, [this]( int const val ) {
            if ( !_syncingScroll ) {
                _syncingScroll = true;
                _rightHexEdit->verticalScrollBar( )->setValue( val );
                _syncingScroll = false;
            }
        } );
        connect( _rightHexEdit->verticalScrollBar( ), &QScrollBar::valueChanged, this, [this]( int const val ) {
            if ( !_syncingScroll ) {
                _syncingScroll = true;
                _leftHexEdit->verticalScrollBar( )->setValue( val );
                _syncingScroll = false;
            }
        } );

        vSplitter->addWidget( _detailTabs );
        vSplitter->setStretchFactor( 0, 3 );
        vSplitter->setStretchFactor( 1, 2 );
        layout->addWidget( vSplitter, 1 );

        auto* const buttons { new QDialogButtonBox( QDialogButtonBox::Close, this ) };
        connect( buttons, &QDialogButtonBox::rejected, this, &QDialog::accept );
        layout->addWidget( buttons );

        _PopulateTargetCombos( );
        int const initModeIdx { _modeCombo->findData( static_cast<int>( initialMode ) ) };
        if ( initModeIdx >= 0 ) {
            _modeCombo->setCurrentIndex( initModeIdx );
        }
        _UpdateControlVisibility( );

        connect( _modeCombo, &QComboBox::currentIndexChanged, this, [this]( int const ) {
            _UpdateControlVisibility( );
            _RunDiff( );
        } );
        connect( _leftDocCombo, &QComboBox::currentIndexChanged, this, [this]( int const ) {
            _PopulateModuleCombo( _leftModCombo, _leftDocCombo->currentData( ).toInt( ) );
            _RunDiff( );
        } );
        connect( _rightDocCombo, &QComboBox::currentIndexChanged, this, [this]( int const ) {
            _PopulateModuleCombo( _rightModCombo, _rightDocCombo->currentData( ).toInt( ) );
            _RunDiff( );
        } );
        connect( _leftModCombo,   &QComboBox::currentIndexChanged, this, &DiffDialog::_RunDiff            );
        connect( _rightModCombo,  &QComboBox::currentIndexChanged, this, &DiffDialog::_RunDiff            );
        connect( _diffsOnlyCheck, &QCheckBox::toggled,             this, &DiffDialog::_PopulateRecordTable );
        connect( _recordTable,    &QTableWidget::itemSelectionChanged, this, &DiffDialog::_OnRecordRowSelected );

        _RunDiff( );
    }

    void DiffDialog::_PopulateTargetCombos( ) {
        _leftDocCombo->clear( );
        _rightDocCombo->clear( );
        if ( _workspace == nullptr ) {
            return;
        }
        int const docCount { _workspace->GetDocumentCount( ) };
        for ( int d { }; d < docCount; ++d ) {
            if ( OmfDocument const* const doc { _workspace->GetDocument( d ) }; doc != nullptr ) {
                QString const label { QStringLiteral( "[%1] %2" ).arg( d ).arg( doc->GetDisplayName( ) ) };
                _leftDocCombo->addItem( label, d );
                _rightDocCombo->addItem( label, d );
            }
        }
        if ( ( _activeDocIndex >= 0 ) && ( _activeDocIndex < docCount ) ) {
            _leftDocCombo->setCurrentIndex( _activeDocIndex );
            _rightDocCombo->setCurrentIndex( ( docCount > 1 ) ? ( ( _activeDocIndex + 1 ) % docCount ) : _activeDocIndex );
        } else if ( docCount > 1 ) {
            _rightDocCombo->setCurrentIndex( 1 );
        }

        _PopulateModuleCombo( _leftModCombo,  _leftDocCombo->currentData( ).toInt( )  );
        _PopulateModuleCombo( _rightModCombo, _rightDocCombo->currentData( ).toInt( ) );
        if ( _rightModCombo->count( ) > 1 ) {
            _rightModCombo->setCurrentIndex( 1 );
        }
    }

    void DiffDialog::_PopulateModuleCombo( QComboBox* const modCombo, int const docIndex ) {
        modCombo->blockSignals( true );
        modCombo->clear( );
        if ( _workspace != nullptr ) {
            if ( OmfDocument const* const doc { _workspace->GetDocument( docIndex ) }; doc != nullptr ) {
                auto const  cp   { _workspace->GetDisplaySettings( ).codePage };
                auto const& mods { doc->GetFile( ).GetModules( ) };
                for ( std::size_t m { }, lim { mods.size( ) }; m < lim; ++m ) {
                    modCombo->addItem(
                        QStringLiteral( "#%1 %2" ).arg( m ).arg( ResolveModuleDisplayName( mods[m], m, cp ) ),
                        static_cast<int>( m )
                    );
                }
            }
        }
        modCombo->blockSignals( false );
    }

    void DiffDialog::_UpdateControlVisibility( ) {
        auto const mode { static_cast<CompareMode>( _modeCombo->currentData( ).toInt( ) ) };
        bool const showRightDoc { mode != CompareMode::AgainstOriginal };
        bool const showMods     { mode == CompareMode::TwoModules      };
        _rightDocCombo->setVisible( showRightDoc );
        _leftModCombo->setVisible( showMods );
        _rightModCombo->setVisible( showMods );
    }

    void DiffDialog::_RunDiff( ) {
        _result = OmfDiffResult { };
        if ( ( _workspace == nullptr ) || ( _workspace->GetDocumentCount( ) == 0 ) ) {
            _PopulateRecordTable( );
            return;
        }

        auto const mode     { static_cast<CompareMode>( _modeCombo->currentData( ).toInt( ) ) };
        int const  leftIdx  { _leftDocCombo->currentData( ).toInt( )  };
        int const  rightIdx { _rightDocCombo->currentData( ).toInt( ) };
        OmfDocument const* const leftDoc  { _workspace->GetDocument( leftIdx )  };
        OmfDocument const* const rightDoc { _workspace->GetDocument( rightIdx ) };
        auto const& settings { _workspace->GetDisplaySettings( ) };

        if ( mode == CompareMode::AgainstOriginal ) {
            if ( leftDoc != nullptr ) {
                _result = OmfDiffEngine::DiffAgainstOriginal( *leftDoc, settings );
            }
        } else if ( mode == CompareMode::TwoFiles ) {
            if ( ( leftDoc != nullptr ) && ( rightDoc != nullptr ) ) {
                _result = OmfDiffEngine::DiffDocuments( *leftDoc, *rightDoc, settings );
            }
        } else if ( mode == CompareMode::TwoModules ) {
            if ( ( leftDoc != nullptr ) && ( rightDoc != nullptr ) ) {
                _result = OmfDiffEngine::DiffModules(
                    *leftDoc,
                    _leftModCombo->currentData( ).toInt( ),
                    *rightDoc,
                    _rightModCombo->currentData( ).toInt( ),
                    settings
                );
            }
        }

        _PopulateRecordTable( );
    }

    void DiffDialog::_PopulateRecordTable( ) {
        _recordTable->setRowCount( 0 );
        _visibleRowMap.clear( );
        _fieldTable->setRowCount( 0 );
        _leftHexEdit->clear( );
        _rightHexEdit->clear( );

        if ( _result.HasError( ) ) {
            _summaryLabel->setText( _result.errorMessage );
            return;
        }

        _summaryLabel->setText(
            QStringLiteral( "%1  vs.  %2  —  %3 added, %4 removed, %5 modified, %6 unchanged" )
                .arg( _result.leftTitle, _result.rightTitle )
                .arg( _result.addedCount )
                .arg( _result.removedCount )
                .arg( _result.modifiedCount )
                .arg( _result.unchangedCount )
        );

        bool const diffsOnly { _diffsOnlyCheck->isChecked( ) };
        int        firstDiffRow { -1 };

        for ( std::size_t i { }, limit { _result.rows.size( ) }; i < limit; ++i ) {
            RecordDiffRow const& r { _result.rows[i] };
            if ( diffsOnly && ( r.kind == DiffKind::Unchanged ) ) {
                continue;
            }

            int const uiRow { _recordTable->rowCount( ) };
            _recordTable->insertRow( uiRow );
            _visibleRowMap.push_back( static_cast<int>( i ) );

            if ( ( firstDiffRow < 0 ) && ( r.kind != DiffKind::Unchanged ) ) {
                firstDiffRow = uiRow;
            }

            QString const leftText {
                r.leftLabel.isEmpty( ) ? QString { }
                    : ( r.leftSummary.isEmpty( ) ? r.leftLabel : QStringLiteral( "%1 — %2" ).arg( r.leftLabel, r.leftSummary ) )
            };
            QString const rightText {
                r.rightLabel.isEmpty( ) ? QString { }
                    : ( r.rightSummary.isEmpty( ) ? r.rightLabel : QStringLiteral( "%1 — %2" ).arg( r.rightLabel, r.rightSummary ) )
            };
            QString const diffBytesStr {
                ( r.differingByteCount > 0u ) ? FormatByteCount( r.differingByteCount ) : QStringLiteral( "0 bytes" )
            };

            auto* const c0 { new QTableWidgetItem( r.section                  ) };
            auto* const c1 { new QTableWidgetItem( leftText                   ) };
            auto* const c2 { new QTableWidgetItem( DiffKindLabel( r.kind )    ) };
            auto* const c3 { new QTableWidgetItem( rightText                  ) };
            auto* const c4 { new QTableWidgetItem( diffBytesStr               ) };

            if ( r.kind != DiffKind::Unchanged ) {
                QColor const tint { DiffKindTint( r.kind ) };
                c0->setBackground( tint );
                c1->setBackground( tint );
                c2->setBackground( tint );
                c3->setBackground( tint );
                c4->setBackground( tint );
            }

            _recordTable->setItem( uiRow, 0, c0 );
            _recordTable->setItem( uiRow, 1, c1 );
            _recordTable->setItem( uiRow, 2, c2 );
            _recordTable->setItem( uiRow, 3, c3 );
            _recordTable->setItem( uiRow, 4, c4 );
        }

        if ( _recordTable->rowCount( ) > 0 ) {
            int const selectRow { ( firstDiffRow >= 0 ) ? firstDiffRow : 0 };
            _recordTable->selectRow( selectRow );
            _OnRecordRowSelected( );
        }
    }

    void DiffDialog::_OnRecordRowSelected( ) {
        _fieldTable->setRowCount( 0 );
        _leftHexEdit->clear( );
        _rightHexEdit->clear( );

        int const uiRow { _recordTable->currentRow( ) };
        if ( ( uiRow < 0 ) || ( static_cast<std::size_t>( uiRow ) >= _visibleRowMap.size( ) ) ) {
            return;
        }
        RecordDiffRow const& rec { _result.rows[static_cast<std::size_t>( _visibleRowMap[static_cast<std::size_t>( uiRow )] )] };

        // Populate Field Diff table
        auto const fieldRows { OmfDiffEngine::BuildFieldDiff( rec.leftDecoded, rec.rightDecoded ) };
        _fieldTable->setRowCount( static_cast<int>( fieldRows.size( ) ) );
        for ( std::size_t i { }, lim { fieldRows.size( ) }; i < lim; ++i ) {
            int const row { static_cast<int>( i ) };
            FieldDiffRow const& fr { fieldRows[i] };
            auto* const c0 { new QTableWidgetItem( fr.fieldPath              ) };
            auto* const c1 { new QTableWidgetItem( fr.leftValue              ) };
            auto* const c2 { new QTableWidgetItem( DiffKindLabel( fr.kind )  ) };
            auto* const c3 { new QTableWidgetItem( fr.rightValue             ) };
            if ( fr.kind != DiffKind::Unchanged ) {
                QColor const tint { DiffKindTint( fr.kind ) };
                c0->setBackground( tint );
                c1->setBackground( tint );
                c2->setBackground( tint );
                c3->setBackground( tint );
            }
            _fieldTable->setItem( row, 0, c0 );
            _fieldTable->setItem( row, 1, c1 );
            _fieldTable->setItem( row, 2, c2 );
            _fieldTable->setItem( row, 3, c3 );
        }

        // Populate Side-by-Side Hex Diff panes
        Omf::CodePage const cp { ( _workspace != nullptr ) ? _workspace->GetDisplaySettings( ).codePage : Omf::CodePage { } };
        _leftHexEdit->setHtml(  BuildHexDiffHtml( rec.leftPayload,  rec.rightPayload, cp, true  ) );
        _rightHexEdit->setHtml( BuildHexDiffHtml( rec.rightPayload, rec.leftPayload,  cp, false ) );
    }

} // namespace OmfExplorer

