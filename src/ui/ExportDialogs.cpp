#include "ui/ExportDialogs.h"

#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QDir>
#include <QFileDialog>
#include <QFontDatabase>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QVBoxLayout>

namespace OmfExplorer {

    //=========================================================================
    // ExportDumpDialog
    //=========================================================================

    ExportDumpDialog::ExportDumpDialog(
        OmfDocument const* const document,
        int const                docIndex,
        DisplaySettings const&   settings,
        QWidget* const           parent
    ):
        QDialog   { parent   },
        _document { document },
        _docIndex { docIndex },
        _settings { settings }
    {
        setWindowTitle( QStringLiteral( "Export Record Dump (omfdump)" ) );
        resize( 860, 620 );

        auto* const layout { new QVBoxLayout( this ) };

        auto* const optBar { new QHBoxLayout( ) };
        _verboseCheck   = new QCheckBox( QStringLiteral( "Verbose Decoded Fields" ), this );
        _rawHexCheck    = new QCheckBox( QStringLiteral( "Include Raw Hex" ),        this );
        _expandLidCheck = new QCheckBox( QStringLiteral( "Expand LIDATA/PIDATA" ),   this );
        _offsetsCheck   = new QCheckBox( QStringLiteral( "Include File Offsets" ),   this );
        _verboseCheck->setChecked( true );
        _offsetsCheck->setChecked( true );

        optBar->addWidget( _verboseCheck   );
        optBar->addWidget( _rawHexCheck    );
        optBar->addWidget( _expandLidCheck );
        optBar->addWidget( _offsetsCheck   );
        optBar->addStretch( 1 );
        layout->addLayout( optBar );

        _previewEdit = new QPlainTextEdit( this );
        _previewEdit->setReadOnly( true );
        _previewEdit->setLineWrapMode( QPlainTextEdit::NoWrap );
        _previewEdit->setFont( QFontDatabase::systemFont( QFontDatabase::FixedFont ) );
        layout->addWidget( _previewEdit, 1 );

        auto* const btnBar  { new QHBoxLayout( ) };
        auto* const copyBtn { new QPushButton( QStringLiteral( "Copy to Clipboard" ), this ) };
        auto* const saveBtn { new QPushButton( QStringLiteral( "Save to File..." ),   this ) };
        auto* const closeBtn { new QPushButton( QStringLiteral( "Close" ),            this ) };
        btnBar->addStretch( 1 );
        btnBar->addWidget( copyBtn  );
        btnBar->addWidget( saveBtn  );
        btnBar->addWidget( closeBtn );
        layout->addLayout( btnBar );

        connect( _verboseCheck,   &QCheckBox::toggled, this, &ExportDumpDialog::_RebuildPreview );
        connect( _rawHexCheck,    &QCheckBox::toggled, this, &ExportDumpDialog::_RebuildPreview );
        connect( _expandLidCheck, &QCheckBox::toggled, this, &ExportDumpDialog::_RebuildPreview );
        connect( _offsetsCheck,   &QCheckBox::toggled, this, &ExportDumpDialog::_RebuildPreview );
        connect( copyBtn,  &QPushButton::clicked, this, &ExportDumpDialog::_OnCopyToClipboard );
        connect( saveBtn,  &QPushButton::clicked, this, &ExportDumpDialog::_OnSaveToFile      );
        connect( closeBtn, &QPushButton::clicked, this, &QDialog::accept                      );

        _RebuildPreview( );
    }

    void ExportDumpDialog::_RebuildPreview( ) {
        if ( _document == nullptr ) {
            _previewEdit->clear( );
            return;
        }
        DumpExportOptions opts;
        opts.verbose            = _verboseCheck->isChecked( );
        opts.includeRawHex      = _rawHexCheck->isChecked( );
        opts.expandIterated     = _expandLidCheck->isChecked( );
        opts.includeFileOffsets = _offsetsCheck->isChecked( );
        opts.displaySettings    = _settings;
        _previewEdit->setPlainText( ReportExporter::ExportDocumentDump( *_document, _docIndex, opts ) );
    }

    void ExportDumpDialog::_OnCopyToClipboard( ) {
        if ( QClipboard* const cb { QApplication::clipboard( ) }; cb != nullptr ) {
            cb->setText( _previewEdit->toPlainText( ) );
        }
    }

    void ExportDumpDialog::_OnSaveToFile( ) {
        QString const defaultName {
            ( _document != nullptr ) ? ( _document->GetDisplayName( ) + QStringLiteral( ".dump.txt" ) ) : QStringLiteral( "dump.txt" )
        };
        QString const path {
            QFileDialog::getSaveFileName(
                this,
                QStringLiteral( "Save Record Dump" ),
                defaultName,
                QStringLiteral( "Text Files (*.txt);;All Files (*)" )
            )
        };
        if ( path.isEmpty( ) ) {
            return;
        }
        QString err;
        if ( !ReportExporter::WriteTextToFile( path, _previewEdit->toPlainText( ), &err ) ) {
            QMessageBox::critical( this, QStringLiteral( "Export Failed" ), err );
        } else {
            QMessageBox::information( this, QStringLiteral( "Export Complete" ), QStringLiteral( "Saved record dump to:\n%1" ).arg( QDir::toNativeSeparators( path ) ) );
        }
    }

    //=========================================================================
    // ExportCatalogDialog
    //=========================================================================

    ExportCatalogDialog::ExportCatalogDialog(
        OmfWorkspace const* const workspace,
        QWidget* const            parent
    ):
        QDialog    { parent    },
        _workspace { workspace }
    {
        setWindowTitle( QStringLiteral( "Export Symbol Catalog (omfcatalog)" ) );
        resize( 860, 620 );

        auto* const layout { new QVBoxLayout( this ) };

        auto* const optBar { new QHBoxLayout( ) };
        optBar->addWidget( new QLabel( QStringLiteral( "Format:" ), this ) );
        _formatCombo = new QComboBox( this );
        _formatCombo->addItem( QStringLiteral( "Plain Text (.txt)" ), static_cast<int>( CatalogExportFormat::PlainText ) );
        _formatCombo->addItem( QStringLiteral( "CSV (.csv)" ),        static_cast<int>( CatalogExportFormat::Csv       ) );
        _formatCombo->addItem( QStringLiteral( "Markdown (.md)" ),    static_cast<int>( CatalogExportFormat::Markdown  ) );
        optBar->addWidget( _formatCombo );

        _definedCheck    = new QCheckBox( QStringLiteral( "Defined Symbols" ),         this );
        _unresolvedCheck = new QCheckBox( QStringLiteral( "Unresolved Externals" ),    this );
        _exclLocalsCheck = new QCheckBox( QStringLiteral( "Exclude Local Symbols" ),   this );
        _showUnrefCheck  = new QCheckBox( QStringLiteral( "Show Unreferenced Externs" ), this );
        _definedCheck->setChecked( true );
        _unresolvedCheck->setChecked( true );

        optBar->addWidget( _definedCheck    );
        optBar->addWidget( _unresolvedCheck );
        optBar->addWidget( _exclLocalsCheck );
        optBar->addWidget( _showUnrefCheck  );
        optBar->addStretch( 1 );
        layout->addLayout( optBar );

        _previewEdit = new QPlainTextEdit( this );
        _previewEdit->setReadOnly( true );
        _previewEdit->setLineWrapMode( QPlainTextEdit::NoWrap );
        _previewEdit->setFont( QFontDatabase::systemFont( QFontDatabase::FixedFont ) );
        layout->addWidget( _previewEdit, 1 );

        auto* const btnBar   { new QHBoxLayout( ) };
        auto* const copyBtn  { new QPushButton( QStringLiteral( "Copy to Clipboard" ), this ) };
        auto* const saveBtn  { new QPushButton( QStringLiteral( "Save to File..." ),   this ) };
        auto* const closeBtn { new QPushButton( QStringLiteral( "Close" ),             this ) };
        btnBar->addStretch( 1 );
        btnBar->addWidget( copyBtn  );
        btnBar->addWidget( saveBtn  );
        btnBar->addWidget( closeBtn );
        layout->addLayout( btnBar );

        connect( _formatCombo,     &QComboBox::currentIndexChanged, this, &ExportCatalogDialog::_RebuildPreview );
        connect( _definedCheck,    &QCheckBox::toggled,             this, &ExportCatalogDialog::_RebuildPreview );
        connect( _unresolvedCheck, &QCheckBox::toggled,             this, &ExportCatalogDialog::_RebuildPreview );
        connect( _exclLocalsCheck, &QCheckBox::toggled,             this, &ExportCatalogDialog::_RebuildPreview );
        connect( _showUnrefCheck,  &QCheckBox::toggled,             this, &ExportCatalogDialog::_RebuildPreview );
        connect( copyBtn,  &QPushButton::clicked, this, &ExportCatalogDialog::_OnCopyToClipboard );
        connect( saveBtn,  &QPushButton::clicked, this, &ExportCatalogDialog::_OnSaveToFile      );
        connect( closeBtn, &QPushButton::clicked, this, &QDialog::accept                         );

        _RebuildPreview( );
    }

    void ExportCatalogDialog::_RebuildPreview( ) {
        if ( _workspace == nullptr ) {
            _previewEdit->clear( );
            return;
        }
        CatalogExportOptions opts;
        opts.format                               = static_cast<CatalogExportFormat>( _formatCombo->currentData( ).toInt( ) );
        opts.includeDefined                       = _definedCheck->isChecked( );
        opts.includeUnresolved                    = _unresolvedCheck->isChecked( );
        opts.indexOptions.excludeLocals           = _exclLocalsCheck->isChecked( );
        opts.indexOptions.showUnreferencedExterns = _showUnrefCheck->isChecked( );
        _previewEdit->setPlainText( ReportExporter::ExportSymbolCatalog( *_workspace, opts ) );
    }

    void ExportCatalogDialog::_OnCopyToClipboard( ) {
        if ( QClipboard* const cb { QApplication::clipboard( ) }; cb != nullptr ) {
            cb->setText( _previewEdit->toPlainText( ) );
        }
    }

    void ExportCatalogDialog::_OnSaveToFile( ) {
        auto const fmt { static_cast<CatalogExportFormat>( _formatCombo->currentData( ).toInt( ) ) };
        QString defaultName { QStringLiteral( "symbol_catalog.txt" ) };
        QString filter      { QStringLiteral( "Text Files (*.txt);;All Files (*)" ) };
        if ( fmt == CatalogExportFormat::Csv ) {
            defaultName = QStringLiteral( "symbol_catalog.csv" );
            filter      = QStringLiteral( "CSV Files (*.csv);;All Files (*)" );
        } else if ( fmt == CatalogExportFormat::Markdown ) {
            defaultName = QStringLiteral( "symbol_catalog.md" );
            filter      = QStringLiteral( "Markdown Files (*.md);;All Files (*)" );
        }

        QString const path { QFileDialog::getSaveFileName( this, QStringLiteral( "Save Symbol Catalog" ), defaultName, filter ) };
        if ( path.isEmpty( ) ) {
            return;
        }
        QString err;
        if ( !ReportExporter::WriteTextToFile( path, _previewEdit->toPlainText( ), &err ) ) {
            QMessageBox::critical( this, QStringLiteral( "Export Failed" ), err );
        } else {
            QMessageBox::information( this, QStringLiteral( "Export Complete" ), QStringLiteral( "Saved symbol catalog to:\n%1" ).arg( QDir::toNativeSeparators( path ) ) );
        }
    }

} // namespace OmfExplorer

