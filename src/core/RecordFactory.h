#pragma once

#include "core/OmfTypes.h"

#include <omf/Omf.h>

#include <memory>
#include <vector>

#include <QString>

namespace OmfExplorer {

    //=========================================================================
    // RecordFactory - Catalog & factory for creating any of the 41 OMF records
    //=========================================================================

    struct RecordTemplateInfo {
        Omf::RecordType opcode16        { Omf::RecordType::Theadr };
        Omf::RecordType opcode32        { Omf::RecordType::Theadr };
        bool            supports32Bit   { false                   };
        RecordCategory  category        { RecordCategory::Other   };
        QString         name;
        QString         description;
    };

    class RecordFactory final {

    public:

        static std::vector<RecordTemplateInfo> const& GetAllTemplates( );

        static std::unique_ptr<Omf::OmfRecord> CreateDefaultRecord( Omf::RecordType const type );

    };

} // namespace OmfExplorer

