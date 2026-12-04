#include "core/RecordFactory.h"

#include <vector>

namespace OmfExplorer {

    std::vector<RecordTemplateInfo> const& RecordFactory::GetAllTemplates( ) {
        static std::vector<RecordTemplateInfo> const kTemplates {
            // Header & End
            { Omf::RecordType::Theadr,   Omf::RecordType::Theadr,   false, RecordCategory::Header, QStringLiteral( "THEADR"   ), QStringLiteral( "Translator Header (module name)"           ) },
            { Omf::RecordType::Lheadr,   Omf::RecordType::Lheadr,   false, RecordCategory::Header, QStringLiteral( "LHEADR"   ), QStringLiteral( "Library Module Header"                     ) },
            { Omf::RecordType::Modend,   Omf::RecordType::Modend32, true,  RecordCategory::Header, QStringLiteral( "MODEND"   ), QStringLiteral( "Module End & Optional Entry Point"         ) },
            { Omf::RecordType::Vernum,   Omf::RecordType::Vernum,   false, RecordCategory::Header, QStringLiteral( "VERNUM"   ), QStringLiteral( "OMF Version Number"                        ) },
            { Omf::RecordType::Rheadr,   Omf::RecordType::Rheadr,   false, RecordCategory::Header, QStringLiteral( "RHEADR"   ), QStringLiteral( "Legacy Intel Relocatable Module Header"    ) },
            // Logical Names
            { Omf::RecordType::Lnames,   Omf::RecordType::Lnames,   false, RecordCategory::Names,  QStringLiteral( "LNAMES"   ), QStringLiteral( "List of Global Logical Names"              ) },
            { Omf::RecordType::Llnames,  Omf::RecordType::Llnames,  false, RecordCategory::Names,  QStringLiteral( "LLNAMES"  ), QStringLiteral( "List of Local Logical Names"               ) },
            // Segments & Groups
            { Omf::RecordType::Segdef,   Omf::RecordType::Segdef32, true,  RecordCategory::Segments, QStringLiteral( "SEGDEF" ), QStringLiteral( "Segment Definition (ACBP, Length, Names)"  ) },
            { Omf::RecordType::Grpdef,   Omf::RecordType::Grpdef,   false, RecordCategory::Groups,   QStringLiteral( "GRPDEF" ), QStringLiteral( "Group Definition (e.g. DGROUP)"            ) },
            { Omf::RecordType::Ovldef,   Omf::RecordType::Ovldef,   false, RecordCategory::Segments, QStringLiteral( "OVLDEF" ), QStringLiteral( "Legacy Intel Overlay Definition"           ) },
            { Omf::RecordType::Endrec,   Omf::RecordType::Endrec,   false, RecordCategory::Segments, QStringLiteral( "ENDREC" ), QStringLiteral( "Legacy Intel End Record (Overlay/Block)"   ) },
            // Publics & Alias
            { Omf::RecordType::Pubdef,   Omf::RecordType::Pubdef32, true,  RecordCategory::Publics, QStringLiteral( "PUBDEF"  ), QStringLiteral( "Public Names Definition"                   ) },
            { Omf::RecordType::Lpubdef,  Omf::RecordType::Lpubdef32,true,  RecordCategory::Publics, QStringLiteral( "LPUBDEF" ), QStringLiteral( "Local Public Names Definition"             ) },
            { Omf::RecordType::Comdef,   Omf::RecordType::Comdef,   false, RecordCategory::Publics, QStringLiteral( "COMDEF"  ), QStringLiteral( "Communal Names Definition"                 ) },
            { Omf::RecordType::Lcomdef,  Omf::RecordType::Lcomdef,  false, RecordCategory::Publics, QStringLiteral( "LCOMDEF" ), QStringLiteral( "Local Communal Names Definition"           ) },
            { Omf::RecordType::Alias,    Omf::RecordType::Alias,    false, RecordCategory::Publics, QStringLiteral( "ALIAS"   ), QStringLiteral( "Symbol Alias Definition"                   ) },
            // Externals
            { Omf::RecordType::Extdef,   Omf::RecordType::Extdef,   false, RecordCategory::Externals, QStringLiteral( "EXTDEF"  ), QStringLiteral( "External Names Definition"              ) },
            { Omf::RecordType::Lextdef,  Omf::RecordType::Lextdef32,true,  RecordCategory::Externals, QStringLiteral( "LEXTDEF" ), QStringLiteral( "Local External Names Definition"        ) },
            { Omf::RecordType::Cextdef,  Omf::RecordType::Cextdef,  false, RecordCategory::Externals, QStringLiteral( "CEXTDEF" ), QStringLiteral( "COMDAT External Names Definition"       ) },
            // Code & Data
            { Omf::RecordType::Ledata,   Omf::RecordType::Ledata32, true,  RecordCategory::Data, QStringLiteral( "LEDATA" ), QStringLiteral( "Logical Enumerated Data"                       ) },
            { Omf::RecordType::Lidata,   Omf::RecordType::Lidata32, true,  RecordCategory::Data, QStringLiteral( "LIDATA" ), QStringLiteral( "Logical Iterated / Repeating Data"             ) },
            { Omf::RecordType::Comdat,   Omf::RecordType::Comdat32, true,  RecordCategory::Data, QStringLiteral( "COMDAT" ), QStringLiteral( "Initialized Communal / Function-Level Data"    ) },
            { Omf::RecordType::Redata,   Omf::RecordType::Redata,   false, RecordCategory::Data, QStringLiteral( "REDATA" ), QStringLiteral( "Legacy Intel Relocatable Enumerated Data"      ) },
            { Omf::RecordType::Ridata,   Omf::RecordType::Ridata,   false, RecordCategory::Data, QStringLiteral( "RIDATA" ), QStringLiteral( "Legacy Intel Relocatable Iterated Data"        ) },
            { Omf::RecordType::Pedata,   Omf::RecordType::Pedata,   false, RecordCategory::Data, QStringLiteral( "PEDATA" ), QStringLiteral( "Legacy Intel Physical Enumerated Data"         ) },
            { Omf::RecordType::Pidata,   Omf::RecordType::Pidata,   false, RecordCategory::Data, QStringLiteral( "PIDATA" ), QStringLiteral( "Legacy Intel Physical Iterated Data"           ) },
            // Fixups & Backpatches
            { Omf::RecordType::Fixupp,   Omf::RecordType::Fixupp32, true,  RecordCategory::Fixups, QStringLiteral( "FIXUPP" ), QStringLiteral( "Relocation Fixups & Threads"                 ) },
            { Omf::RecordType::Bakpat,   Omf::RecordType::Bakpat32, true,  RecordCategory::Fixups, QStringLiteral( "BAKPAT" ), QStringLiteral( "Segment Backpatch Record"                    ) },
            { Omf::RecordType::Nbkpat,   Omf::RecordType::Nbkpat32, true,  RecordCategory::Fixups, QStringLiteral( "NBKPAT" ), QStringLiteral( "Named Backpatch Record for COMDAT"           ) },
            { Omf::RecordType::Regint,   Omf::RecordType::Regint,   false, RecordCategory::Fixups, QStringLiteral( "REGINT" ), QStringLiteral( "Legacy Intel Register Initialization"          ) },
            // Comments & Debug
            { Omf::RecordType::Coment,   Omf::RecordType::Coment,   false, RecordCategory::DebugAndComments, QStringLiteral( "COMENT"  ), QStringLiteral( "Comment / Linker Directive / Dependency" ) },
            { Omf::RecordType::Linnum,   Omf::RecordType::Linnum32, true,  RecordCategory::DebugAndComments, QStringLiteral( "LINNUM"  ), QStringLiteral( "Source Line Numbers"                     ) },
            { Omf::RecordType::Linsym,   Omf::RecordType::Linsym32, true,  RecordCategory::DebugAndComments, QStringLiteral( "LINSYM"  ), QStringLiteral( "COMDAT Symbol Line Numbers"              ) },
            { Omf::RecordType::Locsym,   Omf::RecordType::Locsym32, true,  RecordCategory::DebugAndComments, QStringLiteral( "LOCSYM"  ), QStringLiteral( "Local Symbols"                           ) },
            { Omf::RecordType::Typdef,   Omf::RecordType::Typdef,   false, RecordCategory::DebugAndComments, QStringLiteral( "TYPDEF"  ), QStringLiteral( "Type Definitions"                        ) },
            { Omf::RecordType::Blkdef,   Omf::RecordType::Blkdef32, true,  RecordCategory::DebugAndComments, QStringLiteral( "BLKDEF"  ), QStringLiteral( "Legacy Intel Block Definition"           ) },
            { Omf::RecordType::Blkend,   Omf::RecordType::Blkend32, true,  RecordCategory::DebugAndComments, QStringLiteral( "BLKEND"  ), QStringLiteral( "Legacy Intel Block End"                  ) },
            { Omf::RecordType::Debsym,   Omf::RecordType::Debsym,   false, RecordCategory::DebugAndComments, QStringLiteral( "DEBSYM"  ), QStringLiteral( "Legacy Intel Debug Symbols"              ) },
            { Omf::RecordType::Vendext,  Omf::RecordType::Vendext,  false, RecordCategory::DebugAndComments, QStringLiteral( "VENDEXT" ), QStringLiteral( "Vendor-Specific OMF Extension"           ) },
            // Library & Unknown
            { Omf::RecordType::Libhed,   Omf::RecordType::Libhed,   false, RecordCategory::Library, QStringLiteral( "LIBHED" ), QStringLiteral( "Intel OMF Library Header"                    ) },
            { Omf::RecordType::Libnam,   Omf::RecordType::Libnam,   false, RecordCategory::Library, QStringLiteral( "LIBNAM" ), QStringLiteral( "Intel OMF Library Module Names"              ) },
            { Omf::RecordType::Libloc,   Omf::RecordType::Libloc,   false, RecordCategory::Library, QStringLiteral( "LIBLOC" ), QStringLiteral( "Intel OMF Library Module Locations"          ) },
            { Omf::RecordType::Libdic,   Omf::RecordType::Libdic,   false, RecordCategory::Library, QStringLiteral( "LIBDIC" ), QStringLiteral( "Intel OMF Library Dictionary"                ) },
            { static_cast<Omf::RecordType>( 0xFEu ), static_cast<Omf::RecordType>( 0xFEu ), false, RecordCategory::Other, QStringLiteral( "UNKNOWN" ), QStringLiteral( "Custom / Raw Opcode Record" ) }
        };
        return kTemplates;
    }

    std::unique_ptr<Omf::OmfRecord> RecordFactory::CreateDefaultRecord( Omf::RecordType const type ) {
        switch ( type ) {
            case Omf::RecordType::Theadr:      return std::make_unique<Omf::OmfHeaderRecord>( "NEWMOD", false );
            case Omf::RecordType::Lheadr:      return std::make_unique<Omf::OmfHeaderRecord>( "NEWMOD", true  );
            case Omf::RecordType::Coment:      return std::make_unique<Omf::OmfComentRecord>( false, false, std::uint8_t { 0x00u }, std::vector<std::byte> { } );
            case Omf::RecordType::Modend:      return std::make_unique<Omf::OmfModendRecord>( false, false );
            case Omf::RecordType::Modend32:    return std::make_unique<Omf::OmfModendRecord>( false, true  );
            case Omf::RecordType::Extdef:      return std::make_unique<Omf::OmfExtdefRecord>( Omf::RecordType::Extdef );
            case Omf::RecordType::Lextdef:     return std::make_unique<Omf::OmfExtdefRecord>( Omf::RecordType::Lextdef );
            case Omf::RecordType::Lextdef32:   return std::make_unique<Omf::OmfExtdefRecord>( Omf::RecordType::Lextdef32 );
            case Omf::RecordType::Cextdef:     return std::make_unique<Omf::OmfCextdefRecord>( );
            case Omf::RecordType::Typdef:      return std::make_unique<Omf::OmfTypdefRecord>( );
            case Omf::RecordType::Pubdef:      return std::make_unique<Omf::OmfPubdefRecord>( Omf::RecordType::Pubdef );
            case Omf::RecordType::Pubdef32:    return std::make_unique<Omf::OmfPubdefRecord>( Omf::RecordType::Pubdef32 );
            case Omf::RecordType::Lpubdef:     return std::make_unique<Omf::OmfPubdefRecord>( Omf::RecordType::Lpubdef );
            case Omf::RecordType::Lpubdef32:   return std::make_unique<Omf::OmfPubdefRecord>( Omf::RecordType::Lpubdef32 );
            case Omf::RecordType::Locsym:      return std::make_unique<Omf::OmfLocsymRecord>( false );
            case Omf::RecordType::Locsym32:    return std::make_unique<Omf::OmfLocsymRecord>( true  );
            case Omf::RecordType::Linnum:      return std::make_unique<Omf::OmfLinnumRecord>( false );
            case Omf::RecordType::Linnum32:    return std::make_unique<Omf::OmfLinnumRecord>( true  );
            case Omf::RecordType::Linsym:      return std::make_unique<Omf::OmfLinsymRecord>( false );
            case Omf::RecordType::Linsym32:    return std::make_unique<Omf::OmfLinsymRecord>( true  );
            case Omf::RecordType::Lnames:      return std::make_unique<Omf::OmfLnamesRecord>( false );
            case Omf::RecordType::Llnames:     return std::make_unique<Omf::OmfLnamesRecord>( true  );
            case Omf::RecordType::Segdef:      return std::make_unique<Omf::OmfSegdefRecord>( false );
            case Omf::RecordType::Segdef32:    return std::make_unique<Omf::OmfSegdefRecord>( true  );
            case Omf::RecordType::Grpdef:      return std::make_unique<Omf::OmfGrpdefRecord>( );
            case Omf::RecordType::Fixupp:      return std::make_unique<Omf::OmfFixuppRecord>( false );
            case Omf::RecordType::Fixupp32:    return std::make_unique<Omf::OmfFixuppRecord>( true  );
            case Omf::RecordType::Ledata:      return std::make_unique<Omf::OmfLedataRecord>( Omf::SegmentIndex { 1u }, 0u, std::vector<std::byte> { }, false );
            case Omf::RecordType::Ledata32:    return std::make_unique<Omf::OmfLedataRecord>( Omf::SegmentIndex { 1u }, 0u, std::vector<std::byte> { }, true  );
            case Omf::RecordType::Lidata:      return std::make_unique<Omf::OmfLidataRecord>( false );
            case Omf::RecordType::Lidata32:    return std::make_unique<Omf::OmfLidataRecord>( true  );
            case Omf::RecordType::Comdef:      return std::make_unique<Omf::OmfComdefRecord>( false );
            case Omf::RecordType::Lcomdef:     return std::make_unique<Omf::OmfComdefRecord>( true  );
            case Omf::RecordType::Bakpat:      return std::make_unique<Omf::OmfBakpatRecord>( false );
            case Omf::RecordType::Bakpat32:    return std::make_unique<Omf::OmfBakpatRecord>( true  );
            case Omf::RecordType::Nbkpat:      return std::make_unique<Omf::OmfNbkpatRecord>( false );
            case Omf::RecordType::Nbkpat32:    return std::make_unique<Omf::OmfNbkpatRecord>( true  );
            case Omf::RecordType::Comdat:      return std::make_unique<Omf::OmfComdatRecord>( false );
            case Omf::RecordType::Comdat32:    return std::make_unique<Omf::OmfComdatRecord>( true  );
            case Omf::RecordType::Alias:       return std::make_unique<Omf::OmfAliasRecord>( );
            case Omf::RecordType::Vernum:      return std::make_unique<Omf::OmfVernumRecord>( std::string { "1.1" } );
            case Omf::RecordType::Vendext:     return std::make_unique<Omf::OmfVendextRecord>( std::uint16_t { 0u }, std::vector<std::byte> { } );
            case Omf::RecordType::Rheadr:      return std::make_unique<Omf::OmfRheadrRecord>( );
            case Omf::RecordType::Regint:      return std::make_unique<Omf::OmfRegintRecord>( );
            case Omf::RecordType::Redata:      return std::make_unique<Omf::OmfRedataRecord>( );
            case Omf::RecordType::Ridata:      return std::make_unique<Omf::OmfRidataRecord>( );
            case Omf::RecordType::Ovldef:      return std::make_unique<Omf::OmfOvldefRecord>( );
            case Omf::RecordType::Endrec:      return std::make_unique<Omf::OmfEndrecRecord>( );
            case Omf::RecordType::Blkdef:      return std::make_unique<Omf::OmfBlkdefRecord>( false );
            case Omf::RecordType::Blkdef32:    return std::make_unique<Omf::OmfBlkdefRecord>( true  );
            case Omf::RecordType::Blkend:      return std::make_unique<Omf::OmfBlkendRecord>( false );
            case Omf::RecordType::Blkend32:    return std::make_unique<Omf::OmfBlkendRecord>( true  );
            case Omf::RecordType::Debsym:      return std::make_unique<Omf::OmfDebsymRecord>( );
            case Omf::RecordType::Pedata:      return std::make_unique<Omf::OmfPedataRecord>( 0u, std::uint8_t { 0u }, std::vector<std::byte> { } );
            case Omf::RecordType::Pidata:      return std::make_unique<Omf::OmfPidataRecord>( );
            case Omf::RecordType::Libhed:      return std::make_unique<Omf::OmfLibhedRecord>( );
            case Omf::RecordType::Libnam:      return std::make_unique<Omf::OmfLibnamRecord>( );
            case Omf::RecordType::Libloc:      return std::make_unique<Omf::OmfLiblocRecord>( );
            case Omf::RecordType::Libdic:      return std::make_unique<Omf::OmfLibdicRecord>( );
            case Omf::RecordType::MsLibHeader: return std::make_unique<Omf::OmfMsLibHeaderRecord>( );
            case Omf::RecordType::MsLibEnd:    return std::make_unique<Omf::OmfMsLibEndRecord>( );
            default:                           return std::make_unique<Omf::OmfUnknownRecord>( type, std::vector<std::byte> { } );
        }
    }

} // namespace OmfExplorer
