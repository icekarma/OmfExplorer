#pragma once

#include "core/OmfTypes.h"
#include "core/OmfWorkspace.h"

#include <omf/Omf.h>

#include <cstdint>

#include <string>
#include <string_view>
#include <vector>

#include <QString>
#include <QStringList>

namespace OmfExplorer {

    //=========================================================================
    // SymbolRenamer - Scoped / cross-file OMF symbol rename planner & applier
    //=========================================================================

    enum class RenameScope:
        std::uint8_t
    {
        CurrentModule,
        CurrentFile,
        AllOpenFiles
    };

    struct RenameHit {
        int            documentIndex { -1 };
        int            moduleIndex   { -1 };
        RecordLocation location      {    };
        QString        fileName;
        QString        moduleName;
        QString        recordLabel;
        QString        fieldSummary;
    };

    struct RenamePlan {
        RenameScope            scope           { RenameScope::AllOpenFiles };
        bool                   caseInsensitive { false                     };
        std::string            oldRawName;
        std::string            newRawName;
        QString                oldDisplayName;
        QString                newDisplayName;
        QString                validationError;
        std::vector<RenameHit> hits;
        QStringList            msLibFilesToRebuild;

        bool IsValid( ) const noexcept { return validationError.isEmpty( ); }
        bool HasHits( ) const noexcept { return !hits.empty( );             }
        int  GetAffectedDocumentCount( ) const;
    };

    class SymbolRenamer final {

    public:

        // Collects distinct raw symbol names present in the requested scope (sorted).
        static std::vector<std::string> CollectSymbolsInScope(
            OmfWorkspace const& workspace,
            RenameScope const   scope,
            int const           activeDocIndex,
            int const           activeModuleIndex
        );

        // Validates the new symbol name and computes a complete preview of all record hits.
        static RenamePlan PlanRename(
            OmfWorkspace const&    workspace,
            RenameScope const      scope,
            int const              activeDocIndex,
            int const              activeModuleIndex,
            std::string_view const oldRawName,
            QString const&         newDisplayName,
            Omf::CodePage const    codePage,
            bool const             caseInsensitive = false
        );

        // Applies a valid RenamePlan, pushing an atomic Undo macro onto each affected OmfDocument.
        // Returns total number of modified records across all documents.
        static int ApplyPlan(
            OmfWorkspace&     workspace,
            RenamePlan const& plan
        );

    };

} // namespace OmfExplorer

