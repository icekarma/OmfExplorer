#include "ui/AddRecordDialog.h"

#include <array>

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QVBoxLayout>

namespace OmfExplorer {

    namespace {

        constexpr int kTemplateIndexRole { Qt::UserRole + 1 };

    } // anonymous namespace

    AddRecordDialog::AddRecordDialog( bool const hasSelectedRecord, QWidget* const parent ):
        QDialog { parent }
    {
        setWindowTitle( QStringLiteral( "Add OMF Record" ) );
        resize( 680, 460 );

        auto* const layout { new QVBoxLayout( this ) };
        layout->setSpacing( 6 );

        auto* const filterBar { new QHBoxLayout( ) };
        _filterEdit = new QLineEdit( this );
        _filterEdit->setPlaceholderText( QStringLiteral( "Filter by record name, opcode, or description..." ) );
        _filterEdit->setClearButtonEnabled( true );

        _categoryCombo = new QComboBox( this );
        _categoryCombo->addItem( QStringLiteral( "All Categories" ), -1 );
        constexpr std::array<RecordCategory, 11> kCategories {
            RecordCategory::Header,
            RecordCategory::Names,
            RecordCategory::Segments,
            RecordCategory::Groups,
            RecordCategory::Publics,
            RecordCategory::Externals,
            RecordCategory::Data,
            RecordCategory::Fixups,
            RecordCategory::DebugAndComments,
            RecordCategory::Library,
            RecordCategory::Other
        };
        for ( RecordCategory const cat : kCategories ) {
            _categoryCombo->addItem( GetRecordCategoryName( cat ), static_cast<int>( cat ) );
        }

        filterBar->addWidget( _filterEdit, 1 );
        filterBar->addWidget( _categoryCombo );
        layout->addLayout( filterBar );

        _tree = new QTreeWidget( this );
        _tree->setColumnCount( 4 );
        _tree->setHeaderLabels( {
            QStringLiteral( "Record" ),
            QStringLiteral( "Opcode" ),
            QStringLiteral( "Category" ),
            QStringLiteral( "Description" )
        } );
        _tree->setRootIsDecorated( false );
        _tree->setAlternatingRowColors( true );
        _tree->setUniformRowHeights( true );
        _tree->header( )->setStretchLastSection( true );
        _tree->setColumnWidth( 0, 130 );
        _tree->setColumnWidth( 1, 95  );
        _tree->setColumnWidth( 2, 110 );
        layout->addWidget( _tree, 1 );

        auto* const optionsBar { new QHBoxLayout( ) };
        _use32BitCheck = new QCheckBox( QStringLiteral( "Create 32-bit record variant (odd opcode)" ), this );
        optionsBar->addWidget( _use32BitCheck );
        optionsBar->addStretch( 1 );

        optionsBar->addWidget( new QLabel( QStringLiteral( "Position:" ), this ) );
        _positionCombo = new QComboBox( this );
        if ( hasSelectedRecord ) {
            _positionCombo->addItem( QStringLiteral( "After Selected Record" ),  static_cast<int>( InsertPosition::AfterSelection  ) );
            _positionCombo->addItem( QStringLiteral( "Before Selected Record" ), static_cast<int>( InsertPosition::BeforeSelection ) );
        }
        _positionCombo->addItem( QStringLiteral( "Append to End of Module" ), static_cast<int>( InsertPosition::AppendToModule ) );
        optionsBar->addWidget( _positionCombo );
        layout->addLayout( optionsBar );

        _buttons = new QDialogButtonBox( QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this );
        layout->addWidget( _buttons );

        connect( _filterEdit,    &QLineEdit::textChanged,           this, &AddRecordDialog::_PopulateList );
        connect( _categoryCombo, &QComboBox::currentIndexChanged,   this, &AddRecordDialog::_PopulateList );
        connect( _tree,          &QTreeWidget::currentItemChanged,  this, &AddRecordDialog::_UpdateSelectionState );
        connect( _tree,          &QTreeWidget::itemDoubleClicked,   this, [this]( QTreeWidgetItem* const, int const ) {
            if ( _tree->currentItem( ) != nullptr ) {
                accept( );
            }
        } );
        connect( _buttons, &QDialogButtonBox::accepted, this, &QDialog::accept );
        connect( _buttons, &QDialogButtonBox::rejected, this, &QDialog::reject );

        _PopulateList( );
        _UpdateSelectionState( );
    }

    void AddRecordDialog::_PopulateList( ) {
        _tree->clear( );
        QString const filter   { _filterEdit->text( ).trimmed( ) };
        int const     catFilter { _categoryCombo->currentData( ).toInt( ) };

        auto const& templates { RecordFactory::GetAllTemplates( ) };
        for ( std::size_t i { }, limit { templates.size( ) }; i < limit; ++i ) {
            RecordTemplateInfo const& tmpl { templates[i] };
            if ( ( catFilter >= 0 ) && ( static_cast<int>( tmpl.category ) != catFilter ) ) {
                continue;
            }

            QString const opcodeStr { tmpl.supports32Bit
                ? QStringLiteral( "0x%1 / 0x%2" )
                    .arg( static_cast<unsigned>( tmpl.opcode16 ), 2, 16, QLatin1Char( '0' ) )
                    .arg( static_cast<unsigned>( tmpl.opcode32 ), 2, 16, QLatin1Char( '0' ) )
                    .toUpper( )
                : QStringLiteral( "0x%1" )
                    .arg( static_cast<unsigned>( tmpl.opcode16 ), 2, 16, QLatin1Char( '0' ) )
                    .toUpper( ) };
            QString const catName { GetRecordCategoryName( tmpl.category ) };

            if ( !filter.isEmpty( ) ) {
                bool const matches {
                    tmpl.name.contains( filter, Qt::CaseInsensitive ) ||
                    opcodeStr.contains( filter, Qt::CaseInsensitive ) ||
                    catName.contains( filter, Qt::CaseInsensitive ) ||
                    tmpl.description.contains( filter, Qt::CaseInsensitive )
                };
                if ( !matches ) {
                    continue;
                }
            }

            auto* const item { new QTreeWidgetItem( _tree ) };
            item->setText( 0, tmpl.name        );
            item->setText( 1, opcodeStr        );
            item->setText( 2, catName          );
            item->setText( 3, tmpl.description );
            item->setData( 0, kTemplateIndexRole, static_cast<int>( i ) );
        }

        if ( _tree->topLevelItemCount( ) > 0 ) {
            _tree->setCurrentItem( _tree->topLevelItem( 0 ) );
        }
        _UpdateSelectionState( );
    }

    void AddRecordDialog::_UpdateSelectionState( ) {
        QTreeWidgetItem const* const item { _tree->currentItem( ) };
        auto const& templates { RecordFactory::GetAllTemplates( ) };
        if ( item == nullptr ) {
            _use32BitCheck->setEnabled( false );
            _use32BitCheck->setChecked( false );
            if ( auto* const okBtn { _buttons->button( QDialogButtonBox::Ok ) }; okBtn != nullptr ) {
                okBtn->setEnabled( false );
            }
            return;
        }

        int const idx { item->data( 0, kTemplateIndexRole ).toInt( ) };
        if ( ( idx >= 0 ) && ( static_cast<std::size_t>( idx ) < templates.size( ) ) ) {
            bool const can32 { templates[static_cast<std::size_t>( idx )].supports32Bit };
            _use32BitCheck->setEnabled( can32 );
            if ( !can32 ) {
                _use32BitCheck->setChecked( false );
            }
        }

        if ( auto* const okBtn { _buttons->button( QDialogButtonBox::Ok ) }; okBtn != nullptr ) {
            okBtn->setEnabled( true );
        }
    }

    Omf::RecordType AddRecordDialog::GetSelectedRecordType( ) const noexcept {
        QTreeWidgetItem const* const item { _tree->currentItem( ) };
        auto const& templates { RecordFactory::GetAllTemplates( ) };
        if ( item == nullptr ) {
            return Omf::RecordType::Coment;
        }
        int const idx { item->data( 0, kTemplateIndexRole ).toInt( ) };
        if ( ( idx < 0 ) || ( static_cast<std::size_t>( idx ) >= templates.size( ) ) ) {
            return Omf::RecordType::Coment;
        }
        RecordTemplateInfo const& tmpl { templates[static_cast<std::size_t>( idx )] };
        return ( tmpl.supports32Bit && _use32BitCheck->isChecked( ) ) ? tmpl.opcode32 : tmpl.opcode16;
    }

    AddRecordDialog::InsertPosition AddRecordDialog::GetInsertPosition( ) const noexcept {
        return static_cast<InsertPosition>( _positionCombo->currentData( ).toInt( ) );
    }

} // namespace OmfExplorer

