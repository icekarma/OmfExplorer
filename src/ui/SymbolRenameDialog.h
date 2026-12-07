#pragma once

#include "core/OmfWorkspace.h"
#include "core/SymbolRenamer.h"

#include <string_view>

#include <QDialog>

class QCheckBox;
class QComboBox;
class QDialogButtonBox;
class QLabel;
class QLineEdit;
class QTreeWidget;

namespace OmfExplorer {

    //=========================================================================
    // SymbolRenameDialog - Interactive scoped / cross-file symbol rename UI
    //=========================================================================

    class SymbolRenameDialog final:
        public QDialog
    {

        Q_OBJECT

    public:

        SymbolRenameDialog(
            OmfWorkspace const* const workspace,
            int const                 activeDocIndex,
            int const                 activeModuleIndex,
            std::string_view const    initialOldRawName = { },
            QWidget* const            parent            = nullptr
        );

        RenamePlan const& GetPlan( ) const noexcept { return _plan; }

    private:

        void _PopulateSymbolList( );
        void _RebuildPreview( );
        RenameScope _CurrentScope( ) const noexcept;

        OmfWorkspace const* _workspace         { nullptr };
        int                 _activeDocIndex    { -1      };
        int                 _activeModuleIndex { -1      };
        RenamePlan          _plan;

        QComboBox*          _scopeCombo        { nullptr };
        QComboBox*          _oldNameCombo      { nullptr };
        QLineEdit*          _newNameEdit       { nullptr };
        QCheckBox*          _caseInsensCheck   { nullptr };
        QLabel*             _statusLabel       { nullptr };
        QTreeWidget*        _previewTree       { nullptr };
        QDialogButtonBox*   _buttons           { nullptr };

    };

} // namespace OmfExplorer

