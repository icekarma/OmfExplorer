#include "ui/NewLibDialog.h"

#include "core/OmfTypes.h"

#include <array>

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QVBoxLayout>

namespace OmfExplorer {

    //=========================================================================
    // NewObjDialog
    //=========================================================================

    NewObjDialog::NewObjDialog( Omf::CodePage const codePage, QWidget* const parent ):
        QDialog   { parent   },
        _codePage { codePage }
    {
        setWindowTitle( QStringLiteral( "New OMF Object File (.OBJ)" ) );
        resize( 420, 170 );

        auto* const layout { new QVBoxLayout( this ) };
        auto* const form   { new QFormLayout( ) };

        _fileNameEdit = new QLineEdit( QStringLiteral( "untitled.obj" ), this );
        _moduleNameEdit = new QLineEdit( QStringLiteral( "UNTITLED.C" ), this );
        form->addRow( QStringLiteral( "Display Name:" ),       _fileNameEdit   );
        form->addRow( QStringLiteral( "THEADR Module Name:" ), _moduleNameEdit );
        layout->addLayout( form );

        _statusLabel = new QLabel( this );
        layout->addWidget( _statusLabel );

        _buttons = new QDialogButtonBox( QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this );
        layout->addWidget( _buttons );

        connect( _moduleNameEdit, &QLineEdit::textChanged, this, &NewObjDialog::_Validate );
        connect( _fileNameEdit,   &QLineEdit::textChanged, this, &NewObjDialog::_Validate );
        connect( _buttons, &QDialogButtonBox::accepted, this, &QDialog::accept );
        connect( _buttons, &QDialogButtonBox::rejected, this, &QDialog::reject );

        _Validate( );
    }

    QString NewObjDialog::GetDisplayName( ) const {
        QString const text { _fileNameEdit->text( ).trimmed( ) };
        return text.isEmpty( ) ? QStringLiteral( "untitled.obj" ) : text;
    }

    void NewObjDialog::_Validate( ) {
        QString const modText { _moduleNameEdit->text( ) };
        auto const    enc     { Omf::EncodeOmfStringUtf8( modText.toStdString( ), _codePage ) };
        bool          ok      { true };

        if ( !enc.has_value( ) ) {
            _statusLabel->setText( QStringLiteral( "Module name contains characters unsupported by active code page." ) );
            ok = false;
        } else if ( enc->size( ) > 255u ) {
            _statusLabel->setText( QStringLiteral( "Module name exceeds 255-byte OMF string limit (%1)." ).arg( FormatByteCount( enc->size( ) ) ) );
            ok = false;
        } else {
            _encodedModuleName = *enc;
            _statusLabel->setText( QStringLiteral( "Valid THEADR name (%1)." ).arg( FormatByteCount( enc->size( ) ) ) );
        }

        if ( auto* const okBtn { _buttons->button( QDialogButtonBox::Ok ) }; okBtn != nullptr ) {
            okBtn->setEnabled( ok );
        }
    }

    //=========================================================================
    // NewLibDialog
    //=========================================================================

    NewLibDialog::NewLibDialog( QWidget* const parent ):
        QDialog { parent }
    {
        setWindowTitle( QStringLiteral( "New MS-DOS OMF Library Archive (.LIB)" ) );
        resize( 420, 175 );

        auto* const layout { new QVBoxLayout( this ) };
        auto* const form   { new QFormLayout( ) };

        _fileNameEdit = new QLineEdit( QStringLiteral( "untitled.lib" ), this );
        _pageSizeCombo = new QComboBox( this );
        constexpr std::array<std::uint16_t, 6> kPageSizes { 16u, 32u, 64u, 128u, 256u, 512u };
        for ( std::uint16_t const ps : kPageSizes ) {
            _pageSizeCombo->addItem( QStringLiteral( "%1 bytes" ).arg( ps ), static_cast<int>( ps ) );
        }
        _pageSizeCombo->setCurrentIndex( 0 ); // 16 bytes default

        _caseSensitiveChk = new QCheckBox( QStringLiteral( "Case-sensitive hashed dictionary (flags = 0x01)" ), this );
        _caseSensitiveChk->setChecked( true );

        form->addRow( QStringLiteral( "Display Name:" ), _fileNameEdit     );
        form->addRow( QStringLiteral( "Page Size:" ),    _pageSizeCombo    );
        form->addRow( QString { },                       _caseSensitiveChk );
        layout->addLayout( form );

        auto* const buttons { new QDialogButtonBox( QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this ) };
        layout->addWidget( buttons );

        connect( buttons, &QDialogButtonBox::accepted, this, &QDialog::accept );
        connect( buttons, &QDialogButtonBox::rejected, this, &QDialog::reject );
    }

    QString NewLibDialog::GetDisplayName( ) const {
        QString const text { _fileNameEdit->text( ).trimmed( ) };
        return text.isEmpty( ) ? QStringLiteral( "untitled.lib" ) : text;
    }

    std::uint16_t NewLibDialog::GetPageSize( ) const noexcept {
        return static_cast<std::uint16_t>( _pageSizeCombo->currentData( ).toUInt( ) );
    }

    bool NewLibDialog::IsCaseSensitive( ) const noexcept {
        return _caseSensitiveChk->isChecked( );
    }

} // namespace OmfExplorer

