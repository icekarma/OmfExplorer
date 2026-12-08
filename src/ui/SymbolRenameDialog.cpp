#include "ui/SymbolRenameDialog.h"

#include <omf/OmfCodePage.h>

#include <map>

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QVBoxLayout>

namespace OmfExplorer {

    SymbolRenameDialog::SymbolRenameDialog(
        OmfWorkspace const* const workspace,
        int const                 activeDocIndex,
        int const                 activeModuleIndex,
        std::string_view const    initialOldRawName,
        QWidget* const            parent
    ):
        QDialog            { parent            },
        _workspace         { workspace         },
        _activeDocIndex    { activeDocIndex    },
        _activeModuleIndex { activeModuleIndex }
    {
        setWindowTitle( QStringLiteral( "Rename OMF Symbol" ) );
        resize( 740, 520 );

        auto* const layout { new QVBoxLayout( this ) };
        auto* const form   { new QFormLayout( ) };

        _scopeCombo = new QComboBox( this );
        _scopeCombo->addItem( QStringLiteral( "All Open Workspace Files" ), static_cast<int>( RenameScope::AllOpenFiles ) );
        if ( ( _workspace != nullptr ) && ( _activeDocIndex >= 0 ) && ( _activeDocIndex < _workspace->GetDocumentCount( ) ) ) {
            OmfDocument const* const doc { _workspace->GetDocument( _activeDocIndex ) };
            _scopeCombo->addItem(
                QStringLiteral( "Current File (%1)" ).arg( doc->GetDisplayName( ) ),
                static_cast<int>( RenameScope::CurrentFile )
            );
            if ( ( _activeModuleIndex >= 0 ) &&
                 ( static_cast<std::size_t>( _activeModuleIndex ) < doc->GetFile( ).GetModules( ).size( ) ) ) {
                QString const modName {
                    ResolveModuleDisplayName(
                        doc->GetFile( ).GetModules( )[static_cast<std::size_t>( _activeModuleIndex )],
                        static_cast<std::size_t>( _activeModuleIndex ),
                        _workspace->GetDisplaySettings( ).codePage
                    )
                };
                _scopeCombo->addItem(
                    QStringLiteral( "Current Module (%1)" ).arg( modName ),
                    static_cast<int>( RenameScope::CurrentModule )
                );
            }
        }

        _oldNameCombo = new QComboBox( this );
        _oldNameCombo->setEditable( true );
        _oldNameCombo->setInsertPolicy( QComboBox::NoInsert );

        _newNameEdit = new QLineEdit( this );
        _newNameEdit->setPlaceholderText( QStringLiteral( "Enter replacement symbol name (max 255 bytes)..." ) );

        _caseInsensCheck = new QCheckBox( QStringLiteral( "Match symbol name case-insensitively" ), this );

        form->addRow( QStringLiteral( "Scope:" ),       _scopeCombo      );
        form->addRow( QStringLiteral( "Old Symbol:" ),  _oldNameCombo    );
        form->addRow( QStringLiteral( "New Symbol:" ),  _newNameEdit     );
        form->addRow( QString { },                      _caseInsensCheck );
        layout->addLayout( form );

        _statusLabel = new QLabel( this );
        _statusLabel->setWordWrap( true );
        layout->addWidget( _statusLabel );

        _previewTree = new QTreeWidget( this );
        _previewTree->setColumnCount( 3 );
        _previewTree->setHeaderLabels( {
            QStringLiteral( "File / Module / Record" ),
            QStringLiteral( "Affected Field" ),
            QStringLiteral( "Module" )
        } );
        _previewTree->setAlternatingRowColors( true );
        _previewTree->setUniformRowHeights( true );
        _previewTree->header( )->setStretchLastSection( true );
        _previewTree->setColumnWidth( 0, 280 );
        _previewTree->setColumnWidth( 1, 240 );
        layout->addWidget( _previewTree, 1 );

        _buttons = new QDialogButtonBox( QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this );
        if ( auto* const okBtn { _buttons->button( QDialogButtonBox::Ok ) }; okBtn != nullptr ) {
            okBtn->setText( QStringLiteral( "Rename" ) );
        }
        layout->addWidget( _buttons );

        _PopulateSymbolList( );

        if ( !initialOldRawName.empty( ) && ( _workspace != nullptr ) ) {
            QString const initDisp { DecodeToQString( initialOldRawName, _workspace->GetDisplaySettings( ).codePage ) };
            int const     foundIdx { _oldNameCombo->findText( initDisp ) };
            if ( foundIdx >= 0 ) {
                _oldNameCombo->setCurrentIndex( foundIdx );
            } else {
                _oldNameCombo->setEditText( initDisp );
            }
            _newNameEdit->setText( initDisp );
            _newNameEdit->selectAll( );
        }

        connect( _scopeCombo, &QComboBox::currentIndexChanged, this, [this]( int const ) {
            QString const prevText { _oldNameCombo->currentText( ) };
            _PopulateSymbolList( );
            int const idx { _oldNameCombo->findText( prevText ) };
            if ( idx >= 0 ) {
                _oldNameCombo->setCurrentIndex( idx );
            } else {
                _oldNameCombo->setEditText( prevText );
            }
            _RebuildPreview( );
        } );
        connect( _oldNameCombo,    &QComboBox::currentTextChanged, this, &SymbolRenameDialog::_RebuildPreview );
        connect( _newNameEdit,     &QLineEdit::textChanged,        this, &SymbolRenameDialog::_RebuildPreview );
        connect( _caseInsensCheck, &QCheckBox::toggled,            this, &SymbolRenameDialog::_RebuildPreview );
        connect( _buttons, &QDialogButtonBox::accepted, this, &QDialog::accept );
        connect( _buttons, &QDialogButtonBox::rejected, this, &QDialog::reject );

        _RebuildPreview( );
        _newNameEdit->setFocus( );
    }

    RenameScope SymbolRenameDialog::_CurrentScope( ) const noexcept {
        return static_cast<RenameScope>( _scopeCombo->currentData( ).toInt( ) );
    }

    void SymbolRenameDialog::_PopulateSymbolList( ) {
        _oldNameCombo->blockSignals( true );
        _oldNameCombo->clear( );
        if ( _workspace != nullptr ) {
            auto const cp   { _workspace->GetDisplaySettings( ).codePage };
            auto const syms { SymbolRenamer::CollectSymbolsInScope( *_workspace, _CurrentScope( ), _activeDocIndex, _activeModuleIndex ) };
            for ( std::string const& raw : syms ) {
                _oldNameCombo->addItem(
                    DecodeToQString( raw, cp ),
                    QByteArray( raw.data( ), static_cast<qsizetype>( raw.size( ) ) )
                );
            }
        }
        _oldNameCombo->blockSignals( false );
    }

    void SymbolRenameDialog::_RebuildPreview( ) {
        _previewTree->clear( );
        _plan = RenamePlan { };

        if ( _workspace == nullptr ) {
            return;
        }

        Omf::CodePage const cp { _workspace->GetDisplaySettings( ).codePage };

        // Resolve raw bytes of old symbol name (prefer exact stored bytes when selected from combo)
        std::string oldRaw;
        QString const typedOld { _oldNameCombo->currentText( ) };
        int const     curIdx   { _oldNameCombo->currentIndex( ) };
        if ( ( curIdx >= 0 ) && ( _oldNameCombo->itemText( curIdx ) == typedOld ) ) {
            QByteArray const ba { _oldNameCombo->itemData( curIdx ).toByteArray( ) };
            oldRaw.assign( ba.constData( ), static_cast<std::size_t>( ba.size( ) ) );
        } else {
            auto const encOld { Omf::EncodeOmfStringUtf8( typedOld.toStdString( ), cp ) };
            if ( encOld.has_value( ) ) {
                oldRaw = *encOld;
            }
        }

        _plan = SymbolRenamer::PlanRename(
            *_workspace,
            _CurrentScope( ),
            _activeDocIndex,
            _activeModuleIndex,
            oldRaw,
            _newNameEdit->text( ),
            cp,
            _caseInsensCheck->isChecked( )
        );

        // Populate preview tree grouped by File -> Hit
        std::map<int, QTreeWidgetItem*> fileNodes;
        for ( RenameHit const& hit : _plan.hits ) {
            QTreeWidgetItem*& fileItem { fileNodes[hit.documentIndex] };
            if ( fileItem == nullptr ) {
                fileItem = new QTreeWidgetItem( _previewTree );
                fileItem->setText( 0, hit.fileName );
                fileItem->setExpanded( true );
            }
            auto* const hitItem { new QTreeWidgetItem( fileItem ) };
            hitItem->setText( 0, hit.recordLabel  );
            hitItem->setText( 1, hit.fieldSummary );
            hitItem->setText( 2, hit.moduleName   );
        }

        for ( auto const& [docIdx, fileItem] : fileNodes ) {
            (void) docIdx;
            fileItem->setText( 1, tr( "%n hit(s)", "", fileItem->childCount( ) ) );
        }

        bool const canApply { _plan.IsValid( ) && _plan.HasHits( ) };
        if ( !_plan.IsValid( ) ) {
            _statusLabel->setText( _plan.validationError );
        } else if ( !_plan.HasHits( ) ) {
            _statusLabel->setText( QStringLiteral( "No matching symbol occurrences found in the selected scope." ) );
        } else {
            QString msg {
                QStringLiteral( "Preview: %1 across %2." )
                    .arg(
                        tr( "%n occurrence(s)", "", static_cast<int>( _plan.hits.size( ) ) ),
                        tr( "%n file(s)",       "", _plan.GetAffectedDocumentCount( ) )
                    )
            };
            if ( !_plan.msLibFilesToRebuild.isEmpty( ) ) {
                msg.append( QStringLiteral( " MS .LIB hashed dictionary will rebuild automatically for: %1." )
                    .arg( _plan.msLibFilesToRebuild.join( QStringLiteral( ", " ) ) ) );
            }
            _statusLabel->setText( msg );
        }

        if ( auto* const okBtn { _buttons->button( QDialogButtonBox::Ok ) }; okBtn != nullptr ) {
            okBtn->setEnabled( canApply );
        }
    }

} // namespace OmfExplorer

