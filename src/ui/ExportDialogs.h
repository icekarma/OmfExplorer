#pragma once

#include "core/OmfDocument.h"
#include "core/OmfWorkspace.h"
#include "core/ReportExporter.h"

#include <QDialog>

class QCheckBox;
class QComboBox;
class QPlainTextEdit;

namespace OmfExplorer {

    //=========================================================================
    // ExportDumpDialog - Interactive omfdump-format report preview & exporter
    //=========================================================================

    class ExportDumpDialog final:
        public QDialog
    {

        Q_OBJECT

    public:

        ExportDumpDialog(
            OmfDocument const* const document,
            int const                docIndex,
            DisplaySettings const&   settings,
            QWidget* const           parent = nullptr
        );

    private:

        void _RebuildPreview( );
        void _OnCopyToClipboard( );
        void _OnSaveToFile( );

        OmfDocument const* _document       { nullptr };
        int                _docIndex       { -1      };
        DisplaySettings    _settings       {         };

        QCheckBox*         _verboseCheck   { nullptr };
        QCheckBox*         _rawHexCheck    { nullptr };
        QCheckBox*         _expandLidCheck { nullptr };
        QCheckBox*         _offsetsCheck   { nullptr };
        QPlainTextEdit*    _previewEdit    { nullptr };

    };

    //=========================================================================
    // ExportCatalogDialog - Interactive omfcatalog exporter (Text/CSV/MD)
    //=========================================================================

    class ExportCatalogDialog final:
        public QDialog
    {

        Q_OBJECT

    public:

        explicit ExportCatalogDialog(
            OmfWorkspace const* const workspace,
            QWidget* const            parent = nullptr
        );

    private:

        void _RebuildPreview( );
        void _OnCopyToClipboard( );
        void _OnSaveToFile( );

        OmfWorkspace const* _workspace       { nullptr };

        QComboBox*          _formatCombo     { nullptr };
        QCheckBox*          _definedCheck    { nullptr };
        QCheckBox*          _unresolvedCheck { nullptr };
        QCheckBox*          _exclLocalsCheck { nullptr };
        QCheckBox*          _showUnrefCheck  { nullptr };
        QPlainTextEdit*     _previewEdit     { nullptr };

    };

} // namespace OmfExplorer

