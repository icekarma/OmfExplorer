#pragma once

#include "core/OmfDocument.h"
#include "core/UndoCommands.h"

#include <omf/Omf.h>

#include <cstddef>
#include <cstdint>

#include <optional>
#include <unordered_map>

#include <QString>

namespace OmfExplorer {

    //=========================================================================
    // IndexRenumberer - Smart 1-based OMF index remapping for record edits
    //=========================================================================

    enum class IndexSpace:
        std::uint8_t
    {
        Name,
        Segment,
        Group,
        External
    };

    struct IndexRemapPlan {
        IndexSpace                                       space               { IndexSpace::Name };
        std::unordered_map<std::uint16_t, std::uint16_t> oldToNew;           // 0 = deleted/dangling
        int                                              affectedRecordCount { };
        int                                              updatedRefCount     { };
        int                                              danglingRefCount    { };
        QString                                          summary;

        bool HasAnyChanges( ) const noexcept {
            return ( updatedRefCount > 0 ) || ( danglingRefCount > 0 );
        }
    };

    class IndexRenumberer final {

    public:

        static std::optional<IndexSpace> GetIndexSpaceForRecord( Omf::OmfRecord const& rec ) noexcept;
        static std::size_t               GetEntryCountForRecord( Omf::OmfRecord const& rec ) noexcept;
        static QString                   GetIndexSpaceName( IndexSpace const space );

        static std::optional<IndexRemapPlan> PlanForRemove(
            Omf::OmfModule const& module,
            std::size_t const     removeRecordIndex
        );

        static std::optional<IndexRemapPlan> PlanForInsert(
            Omf::OmfModule const& module,
            std::size_t const     insertRecordIndex,
            Omf::OmfRecord const& insertedRecord
        );

        static std::optional<IndexRemapPlan> PlanForMove(
            Omf::OmfModule const& module,
            std::size_t const     fromIndex,
            std::size_t const     toIndex
        );

        // Applies the remap plan to moduleIndex in document, pushing ModifyRecordCommands
        // onto document.GetUndoStack() (caller should wrap in BeginMacro/EndMacro alongside the structural edit).
        static void ApplyPlan(
            OmfDocument&          document,
            int const             docIndex,
            int const             moduleIndex,
            IndexRemapPlan const& plan
        );

    };

} // namespace OmfExplorer

