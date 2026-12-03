#pragma once

#include "core/OmfTypes.h"
#include "core/OmfWorkspace.h"

#include <cstddef>
#include <cstdint>

#include <memory>
#include <vector>

#include <QAbstractItemModel>
#include <QString>

namespace OmfExplorer {

    //=========================================================================
    // WorkspaceTreeModel - Multi-file tree (Flat Record Order vs. Categorized)
    //=========================================================================

    class WorkspaceTreeModel final:
        public QAbstractItemModel
    {

        Q_OBJECT

    public:

        enum Column:
            int
        {
            ColName   = 0,
            ColInfo   = 1,
            ColOffset = 2,
            ColStatus = 3,
            ColCount  = 4
        };

        enum CustomRole:
            int
        {
            NodeKindRole       = Qt::UserRole + 1,
            RecordLocationRole = Qt::UserRole + 2,
            DocumentIndexRole  = Qt::UserRole + 3,
            ModuleIndexRole    = Qt::UserRole + 4,
            HasBadChecksumRole = Qt::UserRole + 5,
            IsDirtyRole        = Qt::UserRole + 6
        };

        explicit WorkspaceTreeModel( OmfWorkspace* const workspace, QObject* const parent = nullptr );
        ~WorkspaceTreeModel( ) override;

        TreeViewMode GetViewMode( ) const noexcept { return _viewMode; }
        void         SetViewMode( TreeViewMode const mode );

        void Rebuild( );

        QModelIndex FindIndexForLocation( RecordLocation const& loc ) const;
        QModelIndex FindIndexForDocument( int const docIndex ) const;
        QModelIndex FindIndexForModule( int const docIndex, int const moduleIndex ) const;

        // QAbstractItemModel overrides
        QModelIndex   index( int const row, int const column, QModelIndex const& parent = QModelIndex( ) ) const override;
        QModelIndex   parent( QModelIndex const& child ) const override;
        int           rowCount( QModelIndex const& parent = QModelIndex( ) ) const override;
        int           columnCount( QModelIndex const& parent = QModelIndex( ) ) const override;
        QVariant      data( QModelIndex const& idx, int const role = Qt::DisplayRole ) const override;
        QVariant      headerData( int const section, Qt::Orientation const orientation, int const role = Qt::DisplayRole ) const override;
        Qt::ItemFlags flags( QModelIndex const& idx ) const override;

    private:

        struct TreeNode {
            WorkspaceNodeKind                      kind           { WorkspaceNodeKind::Invalid };
            TreeNode*                              parent         { nullptr                    };
            int                                    rowInParent    {                            };
            int                                    documentIndex  { -1                         };
            int                                    moduleIndex    { -1                         };
            RecordCategory                         category       { RecordCategory::Other      };
            RecordLocation                         location       {                            };
            QString                                label;
            QString                                info;
            QString                                offsetOrSize;
            QString                                status;
            bool                                   hasBadChecksum { false                      };
            bool                                   isDirty        { false                      };
            std::vector<std::unique_ptr<TreeNode>> children;
        };

        TreeNode const* _NodeFromIndex( QModelIndex const& idx ) const noexcept;
        QModelIndex     _IndexFromNode( TreeNode const* const node, int const column = 0 ) const;
        TreeNode const* _FindNodeByLocation( TreeNode const* const node, RecordLocation const& loc ) const noexcept;

        static TreeNode* _AddChild( TreeNode* const parent, std::unique_ptr<TreeNode> child );

        OmfWorkspace*             _workspace { nullptr            };
        TreeViewMode              _viewMode  { TreeViewMode::Flat };
        std::unique_ptr<TreeNode> _root;

    };

} // namespace OmfExplorer

