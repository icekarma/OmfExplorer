#include "ui/RecordInspectorWidget.h"

#include "core/UndoCommands.h"
#include "disasm/X86Disassembler.h"
#include "ui/DisassemblyViewWidget.h"
#include "ui/SpecializedEditors.h"

#include <algorithm>

#include <QComboBox>
#include <QFont>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPalette>
#include <QPushButton>
#include <QShortcut>
#include <QStyledItemDelegate>
#include <QTabWidget>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>
#include <QVBoxLayout>

namespace OmfExplorer {

    namespace {

        constexpr int kLinkLocationRole { Qt::UserRole + 10 };
        constexpr int kEditSpecRole     { Qt::UserRole + 11 };

        class FieldEditorDelegate final:
            public QStyledItemDelegate
        {

        public:

            explicit FieldEditorDelegate( RecordInspectorWidget* const owner ):
                QStyledItemDelegate { owner },
                _owner              { owner }
            {
                /*empty*/
            }

            QWidget* createEditor( QWidget* const parent, QStyleOptionViewItem const& /*option*/, QModelIndex const& index ) const override {
                if ( index.column( ) != 1 ) {
                    return nullptr;
                }
                QVariant const v { index.siblingAtColumn( 0 ).data( kEditSpecRole ) };
                if ( !v.canConvert<FieldEditSpec>( ) ) {
                    return nullptr;
                }
                FieldEditSpec const spec { v.value<FieldEditSpec>( ) };
                if ( !spec.IsEditable( ) ) {
                    return nullptr;
                }

                if ( spec.kind == FieldEditKind::Bool ) {
                    auto* const combo { new QComboBox( parent ) };
                    combo->addItem( QStringLiteral( "No" ),  false );
                    combo->addItem( QStringLiteral( "Yes" ), true  );
                    return combo;
                }

                if ( spec.kind == FieldEditKind::Enum ) {
                    auto* const combo { new QComboBox( parent ) };
                    for ( auto const& [val, label] : spec.enumOptions ) {
                        combo->addItem( label, static_cast<unsigned int>( val ) );
                    }
                    return combo;
                }

                if ( ( spec.kind == FieldEditKind::NameIndexRef    ) ||
                     ( spec.kind == FieldEditKind::SegmentIndexRef ) ||
                     ( spec.kind == FieldEditKind::GroupIndexRef   ) ||
                     ( spec.kind == FieldEditKind::ExternalIndexRef ) )
                {
                    auto* const combo { new QComboBox( parent ) };
                    combo->addItem( QStringLiteral( "#0 (none)" ), 0u );

                    OmfWorkspace const* const ws  { _owner->GetWorkspace( ) };
                    RecordLocation const&     loc { _owner->GetCurrentLocation( ) };
                    if ( ( ws != nullptr ) && loc.IsValid( ) ) {
                        if ( OmfDocument const* const doc { ws->GetDocument( loc.documentIndex ) }; doc != nullptr ) {
                            std::vector<std::pair<std::uint16_t, QString>> items;
                            if ( spec.kind == FieldEditKind::NameIndexRef ) {
                                items = doc->ListLogicalNames( loc.moduleIndex, ws->GetDisplaySettings( ).codePage );
                            } else if ( spec.kind == FieldEditKind::SegmentIndexRef ) {
                                items = doc->ListSegments( loc.moduleIndex, ws->GetDisplaySettings( ).codePage );
                            } else if ( spec.kind == FieldEditKind::GroupIndexRef ) {
                                items = doc->ListGroups( loc.moduleIndex, ws->GetDisplaySettings( ).codePage );
                            } else {
                                items = doc->ListExternals( loc.moduleIndex, ws->GetDisplaySettings( ) );
                            }
                            for ( auto const& [id, name] : items ) {
                                combo->addItem( QStringLiteral( "#%1 \"%2\"" ).arg( id ).arg( name ), static_cast<unsigned int>( id ) );
                            }
                        }
                    }

                    unsigned int const cur { spec.currentValue.toUInt( ) };
                    if ( ( cur != 0u ) && ( combo->findData( cur ) < 0 ) ) {
                        combo->addItem( QStringLiteral( "#%1 <out-of-range>" ).arg( cur ), cur );
                    }
                    return combo;
                }

                return new QLineEdit( parent );
            }

            void setEditorData( QWidget* const editor, QModelIndex const& index ) const override {
                FieldEditSpec const spec { index.siblingAtColumn( 0 ).data( kEditSpecRole ).value<FieldEditSpec>( ) };
                if ( auto* const combo { qobject_cast<QComboBox*>( editor ) }; combo != nullptr ) {
                    int const pos { combo->findData( spec.currentValue ) };
                    if ( pos >= 0 ) {
                        combo->setCurrentIndex( pos );
                    }
                    return;
                }
                if ( auto* const edit { qobject_cast<QLineEdit*>( editor ) }; edit != nullptr ) {
                    if ( spec.kind == FieldEditKind::String ) {
                        edit->setText( spec.currentValue.toString( ) );
                    } else if ( ( spec.kind == FieldEditKind::UInt8 ) || ( spec.kind == FieldEditKind::UInt16 ) || ( spec.kind == FieldEditKind::UInt32 ) ) {
                        edit->setText( FormatHex( spec.currentValue.toUInt( ) ) );
                    }
                }
            }

            void setModelData( QWidget* const editor, QAbstractItemModel* const /*model*/, QModelIndex const& index ) const override {
                auto const* const tree { qobject_cast<QTreeWidget const*>( parent( )->findChild<QTreeWidget*>( ) ) };
                (void)tree;
                FieldEditSpec const spec { index.siblingAtColumn( 0 ).data( kEditSpecRole ).value<FieldEditSpec>( ) };
                QVariant newVal;

                if ( auto* const combo { qobject_cast<QComboBox*>( editor ) }; combo != nullptr ) {
                    newVal = combo->currentData( );
                } else if ( auto* const edit { qobject_cast<QLineEdit*>( editor ) }; edit != nullptr ) {
                    if ( spec.kind == FieldEditKind::String ) {
                        newVal = edit->text( );
                    } else {
                        QString const trimmed { edit->text( ).trimmed( ) };
                        bool          ok      { false };
                        int const     base    { trimmed.startsWith( QStringLiteral( "0x" ), Qt::CaseInsensitive ) ? 16 : 10 };
                        unsigned long const parsed { trimmed.toULong( &ok, base ) };
                        if ( !ok ) {
                            QMessageBox::warning( _owner, QStringLiteral( "Invalid Number" ), QStringLiteral( "Enter a valid decimal or 0x-prefixed hexadecimal number." ) );
                            return;
                        }
                        newVal = static_cast<unsigned int>( parsed );
                    }
                }

                // Resolve QTreeWidgetItem from the model index via widget lookup
                if ( auto* const tw { _owner->findChild<QTreeWidget*>( ) }; tw != nullptr ) {
                    if ( QTreeWidgetItem* const item { tw->currentItem( ) }; item != nullptr ) {
                        _owner->CommitFieldEdit( item, newVal );
                    }
                }
            }

        private:

            RecordInspectorWidget* _owner;

        };

    } // anonymous namespace

    RecordInspectorWidget::RecordInspectorWidget( OmfWorkspace* const workspace, QWidget* const parent ):
        QWidget    { parent    },
        _workspace { workspace }
    {
        auto* const layout { new QVBoxLayout( this ) };
        layout->setContentsMargins( 6, 6, 6, 6 );
        layout->setSpacing( 4 );

        _titleLabel = new QLabel( QStringLiteral( "OMF Explorer" ), this );
        QFont titleFont { _titleLabel->font( ) };
        titleFont.setPointSize( titleFont.pointSize( ) + 3 );
        titleFont.setBold( true );
        _titleLabel->setFont( titleFont );
        _titleLabel->setTextInteractionFlags( Qt::TextSelectableByMouse );

        _subtitleLabel = new QLabel( QStringLiteral( "Open one or more .obj or .lib files to begin inspecting and editing." ), this );
        _subtitleLabel->setTextInteractionFlags( Qt::TextSelectableByMouse );

        layout->addWidget( _titleLabel );
        layout->addWidget( _subtitleLabel );

        _tabs = new QTabWidget( this );
        layout->addWidget( _tabs, 1 );

        // Tab 0: Editable Properties Tree
        auto* const propPage   { new QWidget( _tabs ) };
        auto* const propLayout { new QVBoxLayout( propPage ) };
        propLayout->setContentsMargins( 4, 4, 4, 4 );
        propLayout->setSpacing( 4 );

        auto* const listBar { new QHBoxLayout( ) };
        _addEntryBtn    = new QPushButton( QStringLiteral( "+ &Add Entry" ),    propPage );
        _removeEntryBtn = new QPushButton( QStringLiteral( "- &Remove Entry" ), propPage );
        _moveUpEntryBtn = new QPushButton( QStringLiteral( "Move Entry &Up" ),  propPage );
        _moveDnEntryBtn = new QPushButton( QStringLiteral( "Move Entry &Down" ), propPage );

        _addEntryBtn->setToolTip(    QStringLiteral( "Add a new entry to the selected list (Alt+A, Insert)" )      );
        _removeEntryBtn->setToolTip( QStringLiteral( "Remove the selected list entry (Alt+R, Delete)" )            );
        _moveUpEntryBtn->setToolTip( QStringLiteral( "Move the selected list entry up (Alt+U, Ctrl+Shift+Up)" )    );
        _moveDnEntryBtn->setToolTip( QStringLiteral( "Move the selected list entry down (Alt+D, Ctrl+Shift+Down)" ) );

        // Keep keyboard focus on the Properties tree when clicking list buttons
        _addEntryBtn->setFocusPolicy(    Qt::NoFocus );
        _removeEntryBtn->setFocusPolicy( Qt::NoFocus );
        _moveUpEntryBtn->setFocusPolicy( Qt::NoFocus );
        _moveDnEntryBtn->setFocusPolicy( Qt::NoFocus );

        auto* const hintLbl { new QLabel( QStringLiteral( "Double-click editable values to modify; double-click blue links to jump." ), propPage ) };

        listBar->addWidget( _addEntryBtn );
        listBar->addWidget( _removeEntryBtn );
        listBar->addWidget( _moveUpEntryBtn );
        listBar->addWidget( _moveDnEntryBtn );
        listBar->addSpacing( 8 );
        listBar->addWidget( hintLbl, 1 );
        propLayout->addLayout( listBar );

        _tree = new QTreeWidget( propPage );
        _tree->setColumnCount( 3 );
        _tree->setHeaderLabels( { QStringLiteral( "Field" ), QStringLiteral( "Value" ), QStringLiteral( "Details" ) } );
        _tree->setAlternatingRowColors( true );
        _tree->setUniformRowHeights( true );
        _tree->setSelectionMode( QAbstractItemView::SingleSelection );
        _tree->setEditTriggers( QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed );
        _tree->setItemDelegateForColumn( 1, new FieldEditorDelegate( this ) );
        _tree->header( )->setSectionResizeMode( 0, QHeaderView::ResizeToContents );
        _tree->header( )->setSectionResizeMode( 1, QHeaderView::Stretch );
        _tree->header( )->setSectionResizeMode( 2, QHeaderView::ResizeToContents );
        propLayout->addWidget( _tree, 1 );

        // Scoped keyboard shortcuts for list entry manipulation (safe with inline editors)
        auto* const addShortcut { new QShortcut( QKeySequence( Qt::Key_Insert ), _tree ) };
        addShortcut->setContext( Qt::WidgetShortcut );
        connect( addShortcut, &QShortcut::activated, this, [this]( ) {
            if ( _addEntryBtn->isEnabled( ) ) { _OnAddListEntry( ); }
        } );

        auto* const removeShortcut { new QShortcut( QKeySequence::Delete, _tree ) };
        removeShortcut->setContext( Qt::WidgetShortcut );
        connect( removeShortcut, &QShortcut::activated, this, [this]( ) {
            if ( _removeEntryBtn->isEnabled( ) ) { _OnRemoveListEntry( ); }
        } );

        auto* const moveUpShortcut { new QShortcut( QKeySequence( Qt::CTRL | Qt::SHIFT | Qt::Key_Up ), propPage ) };
        moveUpShortcut->setContext( Qt::WidgetWithChildrenShortcut );
        connect( moveUpShortcut, &QShortcut::activated, this, [this]( ) {
            if ( _moveUpEntryBtn->isEnabled( ) ) { _OnMoveListEntry( -1 ); }
        } );

        auto* const moveDnShortcut { new QShortcut( QKeySequence( Qt::CTRL | Qt::SHIFT | Qt::Key_Down ), propPage ) };
        moveDnShortcut->setContext( Qt::WidgetWithChildrenShortcut );
        connect( moveDnShortcut, &QShortcut::activated, this, [this]( ) {
            if ( _moveDnEntryBtn->isEnabled( ) ) { _OnMoveListEntry( 1 ); }
        } );

        _tabs->addTab( propPage, QStringLiteral( "Properties" ) );

        // Specialized editor widgets (attached dynamically as tabs when matching record is selected)
        _segdefDesigner = new SegdefDesignerWidget( _workspace, this );
        _fixuppBuilder  = new FixuppBuilderWidget( _workspace, this );
        _comentEditor   = new ComentEditorWidget( _workspace, this );
        _dataOverlay    = new DataFixupOverlayWidget( _workspace, this );
        _disasmView     = new DisassemblyViewWidget( _workspace, this );
        _segdefDesigner->hide( );
        _fixuppBuilder->hide( );
        _comentEditor->hide( );
        _dataOverlay->hide( );
        _disasmView->hide( );

        connect( _segdefDesigner, &SegdefDesignerWidget::RecordModified,               this, &RecordInspectorWidget::RecordModified               );
        connect( _fixuppBuilder,  &FixuppBuilderWidget::RecordModified,                this, &RecordInspectorWidget::RecordModified               );
        connect( _comentEditor,   &ComentEditorWidget::RecordModified,                 this, &RecordInspectorWidget::RecordModified               );
        connect( _dataOverlay,    &DataFixupOverlayWidget::NavigateToLocation,         this, &RecordInspectorWidget::NavigateToLocation           );
        connect( _disasmView,     &DisassemblyViewWidget::NavigateToLocation,          this, &RecordInspectorWidget::NavigateToLocation           );
        connect( _disasmView,     &DisassemblyViewWidget::InstructionByteRangeSelected, this, &RecordInspectorWidget::InstructionByteRangeSelected );

        connect( _tree, &QTreeWidget::itemDoubleClicked,    this, &RecordInspectorWidget::_OnItemDoubleClicked );
        connect( _tree, &QTreeWidget::currentItemChanged,   this, [this]( QTreeWidgetItem*, QTreeWidgetItem* ) { _UpdateListButtons( ); } );
        connect( _addEntryBtn,    &QPushButton::clicked,    this, &RecordInspectorWidget::_OnAddListEntry    );
        connect( _removeEntryBtn, &QPushButton::clicked,    this, &RecordInspectorWidget::_OnRemoveListEntry );
        connect( _moveUpEntryBtn, &QPushButton::clicked,    this, [this]( ) { _OnMoveListEntry( -1 ); } );
        connect( _moveDnEntryBtn, &QPushButton::clicked,    this, [this]( ) { _OnMoveListEntry(  1 ); } );

        _UpdateListButtons( );
    }

    void RecordInspectorWidget::ShowDecodedRecord( DecodedRecord const& decoded, RecordLocation const& location ) {
        bool const sameRecord { _location.IsValid( ) && ( _location == location ) };
        if ( !sameRecord ) {
            _pendingListKey.clear( );
            _pendingFieldKey.clear( );
            _pendingItemIndex  = -1;
            _pendingSelectLast = false;
            _restoreTreeFocus  = false;
        }

        _location = location;
        if ( !decoded.expandedTypeName.isEmpty( ) ) {
            int const titlePt { _titleLabel->font( ).pointSize( ) };
            _titleLabel->setTextFormat( Qt::RichText );
            if ( titlePt > 0 ) {
                int const detailPt { std::max( 8, titlePt - 2 ) };
                _titleLabel->setText( QStringLiteral( "%1<span style=\"font-size: %2pt; font-weight: normal;\"> - %3</span>" )
                    .arg( decoded.title.toHtmlEscaped( ) )
                    .arg( detailPt )
                    .arg( decoded.expandedTypeName.toHtmlEscaped( ) ) );
            } else {
                _titleLabel->setText( QStringLiteral( "%1<small style=\"font-weight: normal;\"> - %2</small>" )
                    .arg( decoded.title.toHtmlEscaped( ) )
                    .arg( decoded.expandedTypeName.toHtmlEscaped( ) ) );
            }
        } else {
            _titleLabel->setTextFormat( Qt::PlainText );
            _titleLabel->setText( decoded.title );
        }
        _subtitleLabel->setText( decoded.subtitle );

        _tree->clear( );
        _AddFieldItems( nullptr, decoded.fields );
        _tree->expandToDepth( 1 );
        _tree->resizeColumnToContents( 0 );

        _RestorePendingSelection( );
        _UpdateListButtons( );
        _UpdateSpecializedTab( );
    }

    QTreeWidgetItem* RecordInspectorWidget::_FindListRoot( QString const& listKey ) const {
        if ( listKey.isEmpty( ) ) {
            return nullptr;
        }
        QTreeWidgetItemIterator it( _tree );
        while ( *it != nullptr ) {
            FieldEditSpec const spec { ( *it )->data( 0, kEditSpecRole ).value<FieldEditSpec>( ) };
            if ( spec.isListRoot && ( spec.listKey == listKey ) ) {
                return *it;
            }
            ++it;
        }
        return nullptr;
    }

    QTreeWidgetItem* RecordInspectorWidget::_FindFieldItem( QString const& fieldKey, int const itemIndex ) const {
        if ( fieldKey.isEmpty( ) ) {
            return nullptr;
        }
        QTreeWidgetItemIterator it( _tree );
        while ( *it != nullptr ) {
            FieldEditSpec const spec { ( *it )->data( 0, kEditSpecRole ).value<FieldEditSpec>( ) };
            if ( ( spec.fieldKey == fieldKey ) && ( spec.itemIndex == itemIndex ) ) {
                return *it;
            }
            ++it;
        }
        return nullptr;
    }

    void RecordInspectorWidget::_RestorePendingSelection( ) {
        bool const    wantFocus  { _restoreTreeFocus  };
        QString const listKey    { _pendingListKey    };
        QString const fieldKey   { _pendingFieldKey   };
        int const     itemIndex  { _pendingItemIndex  };
        bool const    selectLast { _pendingSelectLast };

        _pendingListKey.clear( );
        _pendingFieldKey.clear( );
        _pendingItemIndex  = -1;
        _pendingSelectLast = false;
        _restoreTreeFocus  = false;

        QTreeWidgetItem* target { nullptr };
        if ( !listKey.isEmpty( ) ) {
            if ( QTreeWidgetItem* const root { _FindListRoot( listKey ) }; root != nullptr ) {
                root->setExpanded( true );
                int const count { root->childCount( ) };
                if ( count > 0 ) {
                    int const idx { selectLast ? ( count - 1 ) : std::clamp( itemIndex, 0, count - 1 ) };
                    target = root->child( idx );
                } else {
                    target = root;
                }
            }
        } else if ( !fieldKey.isEmpty( ) ) {
            target = _FindFieldItem( fieldKey, itemIndex );
        }

        if ( target != nullptr ) {
            for ( QTreeWidgetItem* p { target->parent( ) }; p != nullptr; p = p->parent( ) ) {
                p->setExpanded( true );
            }
            _tree->setCurrentItem( target );
            _tree->scrollToItem( target );
        }
        if ( wantFocus ) {
            _tree->setFocus( );
        }
    }

    void RecordInspectorWidget::Clear( ) {
        _location = RecordLocation { };
        _titleLabel->setTextFormat( Qt::PlainText );
        _titleLabel->setText( QStringLiteral( "OMF Explorer" ) );
        _subtitleLabel->setText( QStringLiteral( "Open one or more .obj or .lib files to begin inspecting and editing." ) );
        _tree->clear( );
        _disasmView->Clear( );
        _UpdateListButtons( );
        _UpdateSpecializedTab( );
    }

    void RecordInspectorWidget::SelectDisasmInstructionForDataOffset( RecordLocation const& dataLocation, std::size_t const dataByteOffset ) {
        if ( _disasmView != nullptr ) {
            _disasmView->SelectInstructionForDataOffset( dataLocation, dataByteOffset );
        }
    }

    void RecordInspectorWidget::_AddFieldItems( QTreeWidgetItem* const parentItem, std::vector<DecodedField> const& fields ) {
        QColor const linkColor { palette( ).color( QPalette::Link ) };

        for ( auto const& f : fields ) {
            auto* const item {
                ( parentItem != nullptr )
                    ? new QTreeWidgetItem( parentItem )
                    : new QTreeWidgetItem( _tree )
            };
            item->setText( 0, f.name );
            item->setText( 1, f.value );
            item->setText( 2, f.detail );
            item->setData( 0, kEditSpecRole, QVariant::fromValue( f.edit ) );

            if ( f.edit.IsEditable( ) ) {
                item->setFlags( item->flags( ) | Qt::ItemIsEditable );
            }

            if ( f.linkTarget.has_value( ) && f.linkTarget->IsValid( ) ) {
                item->setData( 0, kLinkLocationRole, QVariant::fromValue( *f.linkTarget ) );
                item->setForeground( 1, linkColor );
                QFont linkFont { item->font( 1 ) };
                linkFont.setUnderline( true );
                item->setFont( 1, linkFont );
                item->setToolTip( 2, QStringLiteral( "Double-click Field or Details column to jump to target record" ) );
            }

            if ( !f.children.empty( ) ) {
                _AddFieldItems( item, f.children );
            }
        }
    }

    void RecordInspectorWidget::_UpdateListButtons( ) {
        bool canAdd      { false };
        bool canRemove   { false };
        bool canMoveUp   { false };
        bool canMoveDown { false };

        if ( _location.IsValid( ) ) {
            if ( QTreeWidgetItem const* const item { _tree->currentItem( ) }; item != nullptr ) {
                FieldEditSpec const spec { item->data( 0, kEditSpecRole ).value<FieldEditSpec>( ) };
                QTreeWidgetItem const* listItemNode { nullptr };
                if ( spec.isListRoot ) {
                    canAdd = true;
                } else if ( spec.isListItem ) {
                    listItemNode = item;
                } else if ( item->parent( ) != nullptr ) {
                    FieldEditSpec const pSpec { item->parent( )->data( 0, kEditSpecRole ).value<FieldEditSpec>( ) };
                    if ( pSpec.isListItem ) {
                        listItemNode = item->parent( );
                    }
                }

                if ( listItemNode != nullptr ) {
                    FieldEditSpec const itemSpec { listItemNode->data( 0, kEditSpecRole ).value<FieldEditSpec>( ) };
                    int const           sibCount { ( listItemNode->parent( ) != nullptr ) ? listItemNode->parent( )->childCount( ) : 0 };
                    canAdd      = true;
                    canRemove   = true;
                    canMoveUp   = ( itemSpec.itemIndex > 0 );
                    canMoveDown = ( itemSpec.itemIndex >= 0 ) && ( ( itemSpec.itemIndex + 1 ) < sibCount );
                }
            }
        }

        _addEntryBtn->setEnabled(    canAdd      );
        _removeEntryBtn->setEnabled( canRemove   );
        _moveUpEntryBtn->setEnabled( canMoveUp   );
        _moveDnEntryBtn->setEnabled( canMoveDown );
    }

    void RecordInspectorWidget::_UpdateSpecializedTab( ) {
        QString const prevTabTitle { ( _tabs->currentIndex( ) >= 0 ) ? _tabs->tabText( _tabs->currentIndex( ) ) : QString { } };
        while ( _tabs->count( ) > 1 ) {
            QWidget* const w { _tabs->widget( 1 ) };
            _tabs->removeTab( 1 );
            if ( w != nullptr ) {
                w->hide( );
            }
        }

        if ( !_location.IsValid( ) || ( _workspace == nullptr ) ) {
            return;
        }
        OmfDocument const* const doc { _workspace->GetDocument( _location.documentIndex ) };
        if ( doc == nullptr ) {
            return;
        }
        Omf::OmfRecord const* const rec { doc->GetRecordAt( _location ) };
        if ( rec == nullptr ) {
            return;
        }

        if ( rec->As<Omf::OmfSegdefRecord>( ) != nullptr ) {
            _segdefDesigner->LoadRecord( _location );
            _segdefDesigner->show( );
            _tabs->addTab( _segdefDesigner, QStringLiteral( "SEGDEF Designer" ) );
        } else if ( rec->As<Omf::OmfFixuppRecord>( ) != nullptr ) {
            _fixuppBuilder->LoadRecord( _location );
            _fixuppBuilder->show( );
            _tabs->addTab( _fixuppBuilder, QStringLiteral( "FIXUPP Builder" ) );
        } else if ( rec->As<Omf::OmfComentRecord>( ) != nullptr ) {
            _comentEditor->LoadRecord( _location );
            _comentEditor->show( );
            _tabs->addTab( _comentEditor, QStringLiteral( "COMENT Editor" ) );
        } else if ( ( rec->As<Omf::OmfLedataRecord>( ) != nullptr ) ||
                    ( rec->As<Omf::OmfLidataRecord>( ) != nullptr ) ||
                    ( rec->As<Omf::OmfComdatRecord>( ) != nullptr ) )
        {
            _dataOverlay->LoadRecord( _location );
            _dataOverlay->show( );
            _tabs->addTab( _dataOverlay, QStringLiteral( "Attached Fixups" ) );
        }

        if ( X86Disassembler::CanDisassembleRecord( rec ) ) {
            _disasmView->LoadRecord( _location );
            _disasmView->show( );
            _tabs->addTab( _disasmView, QStringLiteral( "Disassembly" ) );
        }

        for ( int t { 1 }; t < _tabs->count( ); ++t ) {
            if ( _tabs->tabText( t ) == prevTabTitle ) {
                _tabs->setCurrentIndex( t );
                break;
            }
        }
    }

    bool RecordInspectorWidget::CommitFieldEdit( QTreeWidgetItem* const item, QVariant const& newValue ) {
        if ( ( item == nullptr ) || !_location.IsValid( ) || ( _workspace == nullptr ) ) {
            return false;
        }
        OmfDocument* const doc { _workspace->GetDocument( _location.documentIndex ) };
        if ( doc == nullptr ) {
            return false;
        }
        Omf::OmfRecord const* const cur { doc->GetRecordAt( _location ) };
        if ( cur == nullptr ) {
            return false;
        }

        FieldEditSpec const spec { item->data( 0, kEditSpecRole ).value<FieldEditSpec>( ) };
        if ( !spec.IsEditable( ) ) {
            return false;
        }

        auto    cloned { cur->Clone( ) };
        QString err;
        if ( !RecordSchema::ApplyFieldEdit( *cloned, spec, newValue, _workspace->GetDisplaySettings( ).codePage, &err ) ) {
            if ( !err.isEmpty( ) ) {
                QMessageBox::warning( this, QStringLiteral( "Invalid Field Value" ), err );
            }
            return false;
        }

        _pendingFieldKey  = spec.fieldKey;
        _pendingItemIndex = spec.itemIndex;
        _restoreTreeFocus = true;

        doc->GetUndoStack( ).Push(
            std::make_unique<ModifyRecordCommand>(
                doc,
                _location,
                std::move( cloned ),
                QStringLiteral( "Edit %1" ).arg( item->text( 0 ) )
            )
        );
        _workspace->NotifyDocumentChanged( _location.documentIndex );
        emit RecordModified( _location );
        return true;
    }

    void RecordInspectorWidget::_OnItemDoubleClicked( QTreeWidgetItem* const item, int const column ) {
        if ( item == nullptr ) {
            return;
        }
        FieldEditSpec const spec { item->data( 0, kEditSpecRole ).value<FieldEditSpec>( ) };
        // If user double-clicks the Value column on an editable field, let the inline editor open
        if ( ( column == 1 ) && spec.IsEditable( ) ) {
            return;
        }
        // Otherwise, if this row has a cross-reference link, jump to it!
        QVariant const v { item->data( 0, kLinkLocationRole ) };
        if ( v.canConvert<RecordLocation>( ) ) {
            RecordLocation const loc { v.value<RecordLocation>( ) };
            if ( loc.IsValid( ) ) {
                emit NavigateToLocation( loc );
            }
        }
    }

    void RecordInspectorWidget::_OnAddListEntry( ) {
        if ( !_location.IsValid( ) || ( _workspace == nullptr ) ) { return; }
        OmfDocument* const doc { _workspace->GetDocument( _location.documentIndex ) };
        if ( doc == nullptr ) { return; }
        Omf::OmfRecord const* const cur { doc->GetRecordAt( _location ) };
        if ( cur == nullptr ) { return; }

        QTreeWidgetItem const* item { _tree->currentItem( ) };
        if ( item == nullptr ) { return; }
        FieldEditSpec spec { item->data( 0, kEditSpecRole ).value<FieldEditSpec>( ) };
        if ( spec.listKey.isEmpty( ) && ( item->parent( ) != nullptr ) ) {
            spec = item->parent( )->data( 0, kEditSpecRole ).value<FieldEditSpec>( );
        }
        if ( spec.listKey.isEmpty( ) ) { return; }

        auto    cloned { cur->Clone( ) };
        QString err;
        if ( !RecordSchema::AddListEntry( *cloned, spec.listKey, &err ) ) {
            if ( !err.isEmpty( ) ) { QMessageBox::warning( this, QStringLiteral( "Add Entry Failed" ), err ); }
            return;
        }

        _pendingListKey    = spec.listKey;
        _pendingSelectLast = true;
        _restoreTreeFocus  = true;

        doc->GetUndoStack( ).Push(
            std::make_unique<ModifyRecordCommand>( doc, _location, std::move( cloned ), QStringLiteral( "Add %1 entry" ).arg( spec.listKey ) )
        );
        _workspace->NotifyDocumentChanged( _location.documentIndex );
        emit RecordModified( _location );
    }

    void RecordInspectorWidget::_OnRemoveListEntry( ) {
        if ( !_location.IsValid( ) || ( _workspace == nullptr ) ) { return; }
        OmfDocument* const doc { _workspace->GetDocument( _location.documentIndex ) };
        if ( doc == nullptr ) { return; }
        Omf::OmfRecord const* const cur { doc->GetRecordAt( _location ) };
        if ( cur == nullptr ) { return; }

        QTreeWidgetItem const* item { _tree->currentItem( ) };
        if ( item == nullptr ) { return; }
        FieldEditSpec spec { item->data( 0, kEditSpecRole ).value<FieldEditSpec>( ) };
        if ( !spec.isListItem && ( item->parent( ) != nullptr ) ) {
            spec = item->parent( )->data( 0, kEditSpecRole ).value<FieldEditSpec>( );
        }
        if ( !spec.isListItem || ( spec.itemIndex < 0 ) ) { return; }

        auto    cloned { cur->Clone( ) };
        QString err;
        if ( !RecordSchema::RemoveListEntry( *cloned, spec.listKey, spec.itemIndex, &err ) ) {
            if ( !err.isEmpty( ) ) { QMessageBox::warning( this, QStringLiteral( "Remove Entry Failed" ), err ); }
            return;
        }

        _pendingListKey    = spec.listKey;
        _pendingItemIndex  = spec.itemIndex;
        _pendingSelectLast = false;
        _restoreTreeFocus  = true;

        doc->GetUndoStack( ).Push(
            std::make_unique<ModifyRecordCommand>( doc, _location, std::move( cloned ), QStringLiteral( "Remove %1 entry" ).arg( spec.listKey ) )
        );
        _workspace->NotifyDocumentChanged( _location.documentIndex );
        emit RecordModified( _location );
    }

    void RecordInspectorWidget::_OnMoveListEntry( int const delta ) {
        if ( !_location.IsValid( ) || ( _workspace == nullptr ) ) { return; }
        OmfDocument* const doc { _workspace->GetDocument( _location.documentIndex ) };
        if ( doc == nullptr ) { return; }
        Omf::OmfRecord const* const cur { doc->GetRecordAt( _location ) };
        if ( cur == nullptr ) { return; }

        QTreeWidgetItem const* item { _tree->currentItem( ) };
        if ( item == nullptr ) { return; }
        FieldEditSpec spec { item->data( 0, kEditSpecRole ).value<FieldEditSpec>( ) };
        if ( !spec.isListItem && ( item->parent( ) != nullptr ) ) {
            spec = item->parent( )->data( 0, kEditSpecRole ).value<FieldEditSpec>( );
        }
        if ( !spec.isListItem || ( spec.itemIndex < 0 ) ) { return; }

        int const targetIdx { spec.itemIndex + delta };
        auto      cloned    { cur->Clone( ) };
        QString   err;
        if ( !RecordSchema::MoveListEntry( *cloned, spec.listKey, spec.itemIndex, targetIdx, &err ) ) {
            return;
        }

        _pendingListKey    = spec.listKey;
        _pendingItemIndex  = targetIdx;
        _pendingSelectLast = false;
        _restoreTreeFocus  = true;

        doc->GetUndoStack( ).Push(
            std::make_unique<ModifyRecordCommand>( doc, _location, std::move( cloned ), QStringLiteral( "Reorder %1 entry" ).arg( spec.listKey ) )
        );
        _workspace->NotifyDocumentChanged( _location.documentIndex );
        emit RecordModified( _location );
    }

} // namespace OmfExplorer
