#include "ui/RecordInspectorWidget.h"

#include <QFont>
#include <QHeaderView>
#include <QLabel>
#include <QPalette>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace OmfExplorer {

    namespace {

        constexpr int kLinkLocationRole { Qt::UserRole + 10 };

    } // anonymous namespace

    RecordInspectorWidget::RecordInspectorWidget( QWidget* const parent ):
        QWidget { parent }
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

        _subtitleLabel = new QLabel( QStringLiteral( "Open one or more .obj or .lib files to begin inspecting." ), this );
        _subtitleLabel->setTextInteractionFlags( Qt::TextSelectableByMouse );

        _tree = new QTreeWidget( this );
        _tree->setColumnCount( 3 );
        _tree->setHeaderLabels( { QStringLiteral( "Field" ), QStringLiteral( "Value" ), QStringLiteral( "Details" ) } );
        _tree->setAlternatingRowColors( true );
        _tree->setUniformRowHeights( true );
        _tree->setSelectionMode( QAbstractItemView::SingleSelection );
        _tree->header( )->setSectionResizeMode( 0, QHeaderView::ResizeToContents );
        _tree->header( )->setSectionResizeMode( 1, QHeaderView::Stretch );
        _tree->header( )->setSectionResizeMode( 2, QHeaderView::ResizeToContents );

        layout->addWidget( _titleLabel );
        layout->addWidget( _subtitleLabel );
        layout->addWidget( _tree, 1 );

        connect( _tree, &QTreeWidget::itemDoubleClicked, this, &RecordInspectorWidget::_OnItemActivated );
    }

    void RecordInspectorWidget::ShowDecodedRecord( DecodedRecord const& decoded ) {
        _titleLabel->setText( decoded.title );
        _subtitleLabel->setText( decoded.subtitle );

        _tree->clear( );
        _AddFieldItems( nullptr, decoded.fields );
        _tree->expandToDepth( 1 );
        _tree->resizeColumnToContents( 0 );
    }

    void RecordInspectorWidget::Clear( ) {
        _titleLabel->setText( QStringLiteral( "OMF Explorer" ) );
        _subtitleLabel->setText( QStringLiteral( "Open one or more .obj or .lib files to begin inspecting." ) );
        _tree->clear( );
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

            if ( f.linkTarget.has_value( ) && f.linkTarget->IsValid( ) ) {
                item->setData( 0, kLinkLocationRole, QVariant::fromValue( *f.linkTarget ) );
                item->setForeground( 1, linkColor );
                QFont linkFont { item->font( 1 ) };
                linkFont.setUnderline( true );
                item->setFont( 1, linkFont );
                item->setToolTip( 1, QStringLiteral( "Double-click to jump to target record" ) );
            }

            if ( !f.children.empty( ) ) {
                _AddFieldItems( item, f.children );
            }
        }
    }

    void RecordInspectorWidget::_OnItemActivated( QTreeWidgetItem* const item, int const /*column*/ ) {
        if ( item == nullptr ) {
            return;
        }
        QVariant const v { item->data( 0, kLinkLocationRole ) };
        if ( v.canConvert<RecordLocation>( ) ) {
            RecordLocation const loc { v.value<RecordLocation>( ) };
            if ( loc.IsValid( ) ) {
                emit NavigateToLocation( loc );
            }
        }
    }

} // namespace OmfExplorer

