#pragma once

#include <omf/OmfCodePage.h>

#include <cstdint>

#include <string>

#include <QDialog>
#include <QString>

class QCheckBox;
class QComboBox;
class QDialogButtonBox;
class QLabel;
class QLineEdit;

namespace OmfExplorer {

    //=========================================================================
    // NewObjDialog - Creates a new empty .OBJ file with validated THEADR name
    //=========================================================================

    class NewObjDialog final:
        public QDialog
    {

        Q_OBJECT

    public:

        explicit NewObjDialog( Omf::CodePage const codePage, QWidget* const parent = nullptr );

        QString     GetDisplayName( ) const;
        std::string GetEncodedModuleName( ) const { return _encodedModuleName; }

    private:

        void _Validate( );

        Omf::CodePage     _codePage;
        std::string       _encodedModuleName;
        QLineEdit*        _fileNameEdit   { nullptr };
        QLineEdit*        _moduleNameEdit { nullptr };
        QLabel*           _statusLabel    { nullptr };
        QDialogButtonBox* _buttons        { nullptr };

    };

    //=========================================================================
    // NewLibDialog - Creates a new empty MS-DOS .LIB archive
    //=========================================================================

    class NewLibDialog final:
        public QDialog
    {

        Q_OBJECT

    public:

        explicit NewLibDialog( QWidget* const parent = nullptr );

        QString       GetDisplayName( ) const;
        std::uint16_t GetPageSize( ) const noexcept;
        bool          IsCaseSensitive( ) const noexcept;

    private:

        QLineEdit* _fileNameEdit      { nullptr };
        QComboBox* _pageSizeCombo     { nullptr };
        QCheckBox* _caseSensitiveChk  { nullptr };

    };

} // namespace OmfExplorer

