#include "core/OmfTypes.h"

#include <cstddef>
#include <cstdint>

#include <algorithm>
#include <limits>
#include <string>
#include <variant>

#include <QCoreApplication>
#include <QPointer>
#include <QTranslator>

namespace OmfExplorer {

    namespace {

        class EnglishPluralTranslator final:
            public QTranslator
        {

        public:

            explicit EnglishPluralTranslator( QObject* const parent = nullptr ):
                QTranslator { parent }
            {
                /*empty*/
            }

            bool isEmpty( ) const override {
                return false;
            }

            QString translate(
                char const* const /*context*/,
                char const* const sourceText,
                char const* const /*disambiguation*/ = nullptr,
                int const         n                  = -1
            ) const override {
                if ( ( n < 0 ) || ( sourceText == nullptr ) ) {
                    return { };
                }
                QString text { QString::fromUtf8( sourceText ) };
                if ( !text.contains( QStringLiteral( "(s)" ) ) ) {
                    return { };
                }
                text.replace( QStringLiteral( "(s)" ), ( n == 1 ) ? QString { } : QStringLiteral( "s" ) );
                return text;
            }

        };

        void InstallEnglishPluralFallbackImpl( ) {
            static QPointer<EnglishPluralTranslator> sTranslator;
            QCoreApplication* const app { QCoreApplication::instance( ) };
            if ( ( app != nullptr ) && sTranslator.isNull( ) ) {
                sTranslator = new EnglishPluralTranslator( app );
                app->installTranslator( sTranslator );
            }
        }

        Q_COREAPP_STARTUP_FUNCTION( InstallEnglishPluralFallbackImpl )

        void ExpandBlockRecursive(
            Omf::OmfLidataRecord::IteratedDataBlock const& block,
            std::size_t const                              maxBytes,
            int const                                      depth,
            ExpandedIteratedData&                          out
        ) {
            constexpr int kMaxDepth { 64 };
            if ( out.truncated || ( depth > kMaxDepth ) ) {
                out.truncated = true;
                return;
            }

            for ( std::uint32_t r { }; r < block.repeatCount; ++r ) {
                if ( std::holds_alternative<std::vector<std::byte>>( block.content ) ) {
                    auto const& raw { std::get<std::vector<std::byte>>( block.content ) };
                    if ( ( out.bytes.size( ) + raw.size( ) ) > maxBytes ) {
                        std::size_t const remain { maxBytes - out.bytes.size( ) };
                        out.bytes.insert( out.bytes.end( ), raw.begin( ), raw.begin( ) + static_cast<std::ptrdiff_t>( remain ) );
                        out.truncated = true;
                        return;
                    }
                    out.bytes.insert( out.bytes.end( ), raw.begin( ), raw.end( ) );
                } else {
                    auto const& nested { std::get<std::vector<Omf::OmfLidataRecord::IteratedDataBlock>>( block.content ) };
                    for ( auto const& child : nested ) {
                        ExpandBlockRecursive( child, maxBytes, depth + 1, out );
                        if ( out.truncated ) {
                            return;
                        }
                    }
                }
            }
        }

    } // anonymous namespace

    std::string_view GetRecordTypeName( Omf::RecordType const type ) noexcept {
        switch ( type ) {
            case Omf::RecordType::Rheadr:      return "RHEADR";
            case Omf::RecordType::Regint:      return "REGINT";
            case Omf::RecordType::Redata:      return "REDATA";
            case Omf::RecordType::Ridata:      return "RIDATA";
            case Omf::RecordType::Ovldef:      return "OVLDEF";
            case Omf::RecordType::Endrec:      return "ENDREC";
            case Omf::RecordType::Blkdef:      return "BLKDEF";
            case Omf::RecordType::Blkdef32:    return "BLKDEF32";
            case Omf::RecordType::Blkend:      return "BLKEND";
            case Omf::RecordType::Blkend32:    return "BLKEND32";
            case Omf::RecordType::Debsym:      return "DEBSYM";
            case Omf::RecordType::Theadr:      return "THEADR";
            case Omf::RecordType::Lheadr:      return "LHEADR";
            case Omf::RecordType::Pedata:      return "PEDATA";
            case Omf::RecordType::Pidata:      return "PIDATA";
            case Omf::RecordType::Coment:      return "COMENT";
            case Omf::RecordType::Modend:      return "MODEND";
            case Omf::RecordType::Modend32:    return "MODEND32";
            case Omf::RecordType::Extdef:      return "EXTDEF";
            case Omf::RecordType::Typdef:      return "TYPDEF";
            case Omf::RecordType::Pubdef:      return "PUBDEF";
            case Omf::RecordType::Pubdef32:    return "PUBDEF32";
            case Omf::RecordType::Locsym:      return "LOCSYM";
            case Omf::RecordType::Locsym32:    return "LOCSYM32";
            case Omf::RecordType::Linnum:      return "LINNUM";
            case Omf::RecordType::Linnum32:    return "LINNUM32";
            case Omf::RecordType::Lnames:      return "LNAMES";
            case Omf::RecordType::Segdef:      return "SEGDEF";
            case Omf::RecordType::Segdef32:    return "SEGDEF32";
            case Omf::RecordType::Grpdef:      return "GRPDEF";
            case Omf::RecordType::Fixupp:      return "FIXUPP";
            case Omf::RecordType::Fixupp32:    return "FIXUPP32";
            case Omf::RecordType::Ledata:      return "LEDATA";
            case Omf::RecordType::Ledata32:    return "LEDATA32";
            case Omf::RecordType::Lidata:      return "LIDATA";
            case Omf::RecordType::Lidata32:    return "LIDATA32";
            case Omf::RecordType::Libhed:      return "LIBHED";
            case Omf::RecordType::Libnam:      return "LIBNAM";
            case Omf::RecordType::Libloc:      return "LIBLOC";
            case Omf::RecordType::Libdic:      return "LIBDIC";
            case Omf::RecordType::Comdef:      return "COMDEF";
            case Omf::RecordType::Bakpat:      return "BAKPAT";
            case Omf::RecordType::Bakpat32:    return "BAKPAT32";
            case Omf::RecordType::Lextdef:     return "LEXTDEF";
            case Omf::RecordType::Lextdef32:   return "LEXTDEF32";
            case Omf::RecordType::Lpubdef:     return "LPUBDEF";
            case Omf::RecordType::Lpubdef32:   return "LPUBDEF32";
            case Omf::RecordType::Lcomdef:     return "LCOMDEF";
            case Omf::RecordType::Cextdef:     return "CEXTDEF";
            case Omf::RecordType::Comdat:      return "COMDAT";
            case Omf::RecordType::Comdat32:    return "COMDAT32";
            case Omf::RecordType::Linsym:      return "LINSYM";
            case Omf::RecordType::Linsym32:    return "LINSYM32";
            case Omf::RecordType::Alias:       return "ALIAS";
            case Omf::RecordType::Nbkpat:      return "NBKPAT";
            case Omf::RecordType::Nbkpat32:    return "NBKPAT32";
            case Omf::RecordType::Llnames:     return "LLNAMES";
            case Omf::RecordType::Vernum:      return "VERNUM";
            case Omf::RecordType::Vendext:     return "VENDEXT";
            case Omf::RecordType::MsLibHeader: return "MSLIBHDR";
            case Omf::RecordType::MsLibEnd:    return "MSLIBEND";
        }
        return "UNKNOWN";
    }

    std::string_view GetRecordTypeExpandedName( Omf::RecordType const type ) noexcept {
        switch ( type ) {
            case Omf::RecordType::Rheadr:      return "Relocatable Module Header Record";
            case Omf::RecordType::Regint:      return "Register Initialization Record";
            case Omf::RecordType::Redata:      return "Relocatable Enumerated Data Record";
            case Omf::RecordType::Ridata:      return "Relocatable Iterated Data Record";
            case Omf::RecordType::Ovldef:      return "Overlay Definition Record";
            case Omf::RecordType::Endrec:      return "End Record";
            case Omf::RecordType::Blkdef:
            case Omf::RecordType::Blkdef32:    return "Block Definition Record";
            case Omf::RecordType::Blkend:
            case Omf::RecordType::Blkend32:    return "Block End Record";
            case Omf::RecordType::Debsym:      return "Debug Symbols Record";
            case Omf::RecordType::Theadr:      return "Translator Header Record";
            case Omf::RecordType::Lheadr:      return "Library Module Header Record";
            case Omf::RecordType::Pedata:      return "Physical Enumerated Data Record";
            case Omf::RecordType::Pidata:      return "Physical Iterated Data Record";
            case Omf::RecordType::Coment:      return "Comment Record";
            case Omf::RecordType::Modend:
            case Omf::RecordType::Modend32:    return "Module End Record";
            case Omf::RecordType::Extdef:      return "External Names Definition Record";
            case Omf::RecordType::Typdef:      return "Type Definition Record";
            case Omf::RecordType::Pubdef:
            case Omf::RecordType::Pubdef32:    return "Public Names Definition Record";
            case Omf::RecordType::Locsym:
            case Omf::RecordType::Locsym32:    return "Local Symbols Record";
            case Omf::RecordType::Linnum:
            case Omf::RecordType::Linnum32:    return "Line Numbers Record";
            case Omf::RecordType::Lnames:      return "List of Names Record";
            case Omf::RecordType::Segdef:
            case Omf::RecordType::Segdef32:    return "Segment Definition Record";
            case Omf::RecordType::Grpdef:      return "Group Definition Record";
            case Omf::RecordType::Fixupp:
            case Omf::RecordType::Fixupp32:    return "Fixup Record";
            case Omf::RecordType::Ledata:
            case Omf::RecordType::Ledata32:    return "Logical Enumerated Data Record";
            case Omf::RecordType::Lidata:
            case Omf::RecordType::Lidata32:    return "Logical Iterated Data Record";
            case Omf::RecordType::Libhed:      return "Library Header Record";
            case Omf::RecordType::Libnam:      return "Library Module Names Record";
            case Omf::RecordType::Libloc:      return "Library Module Locations Record";
            case Omf::RecordType::Libdic:      return "Library Dictionary Record";
            case Omf::RecordType::Comdef:      return "Communal Names Definition Record";
            case Omf::RecordType::Bakpat:
            case Omf::RecordType::Bakpat32:    return "Backpatch Record";
            case Omf::RecordType::Lextdef:
            case Omf::RecordType::Lextdef32:   return "Local External Names Definition Record";
            case Omf::RecordType::Lpubdef:
            case Omf::RecordType::Lpubdef32:   return "Local Public Names Definition Record";
            case Omf::RecordType::Lcomdef:     return "Local Communal Names Definition Record";
            case Omf::RecordType::Cextdef:     return "COMDAT External Names Definition Record";
            case Omf::RecordType::Comdat:
            case Omf::RecordType::Comdat32:    return "Initialized Communal Data Record";
            case Omf::RecordType::Linsym:
            case Omf::RecordType::Linsym32:    return "Symbol Line Numbers Record";
            case Omf::RecordType::Alias:       return "Alias Definition Record";
            case Omf::RecordType::Nbkpat:
            case Omf::RecordType::Nbkpat32:    return "Named Backpatch Record";
            case Omf::RecordType::Llnames:     return "Local Logical Names Translation Record";
            case Omf::RecordType::Vernum:      return "OMF Version Number Record";
            case Omf::RecordType::Vendext:     return "Vendor-Specific OMF Extension Record";
            case Omf::RecordType::MsLibHeader: return "Microsoft Library Header Record";
            case Omf::RecordType::MsLibEnd:    return "Microsoft Library End Record";
        }
        return "Unknown Record";
    }

    RecordCategory GetRecordCategory( Omf::RecordType const type ) noexcept {
        switch ( type ) {
            case Omf::RecordType::Theadr:
            case Omf::RecordType::Lheadr:
            case Omf::RecordType::Rheadr:
            case Omf::RecordType::Modend:
            case Omf::RecordType::Modend32:
            case Omf::RecordType::Vernum:
                return RecordCategory::Header;

            case Omf::RecordType::Lnames:
            case Omf::RecordType::Llnames:
                return RecordCategory::Names;

            case Omf::RecordType::Segdef:
            case Omf::RecordType::Segdef32:
            case Omf::RecordType::Ovldef:
            case Omf::RecordType::Endrec:
                return RecordCategory::Segments;

            case Omf::RecordType::Grpdef:
                return RecordCategory::Groups;

            case Omf::RecordType::Pubdef:
            case Omf::RecordType::Pubdef32:
            case Omf::RecordType::Lpubdef:
            case Omf::RecordType::Lpubdef32:
            case Omf::RecordType::Comdef:
            case Omf::RecordType::Lcomdef:
            case Omf::RecordType::Alias:
                return RecordCategory::Publics;

            case Omf::RecordType::Extdef:
            case Omf::RecordType::Lextdef:
            case Omf::RecordType::Lextdef32:
            case Omf::RecordType::Cextdef:
                return RecordCategory::Externals;

            case Omf::RecordType::Ledata:
            case Omf::RecordType::Ledata32:
            case Omf::RecordType::Lidata:
            case Omf::RecordType::Lidata32:
            case Omf::RecordType::Comdat:
            case Omf::RecordType::Comdat32:
            case Omf::RecordType::Redata:
            case Omf::RecordType::Ridata:
            case Omf::RecordType::Pedata:
            case Omf::RecordType::Pidata:
                return RecordCategory::Data;

            case Omf::RecordType::Fixupp:
            case Omf::RecordType::Fixupp32:
            case Omf::RecordType::Bakpat:
            case Omf::RecordType::Bakpat32:
            case Omf::RecordType::Nbkpat:
            case Omf::RecordType::Nbkpat32:
            case Omf::RecordType::Regint:
                return RecordCategory::Fixups;

            case Omf::RecordType::Coment:
            case Omf::RecordType::Typdef:
            case Omf::RecordType::Locsym:
            case Omf::RecordType::Locsym32:
            case Omf::RecordType::Linnum:
            case Omf::RecordType::Linnum32:
            case Omf::RecordType::Linsym:
            case Omf::RecordType::Linsym32:
            case Omf::RecordType::Blkdef:
            case Omf::RecordType::Blkdef32:
            case Omf::RecordType::Blkend:
            case Omf::RecordType::Blkend32:
            case Omf::RecordType::Debsym:
            case Omf::RecordType::Vendext:
                return RecordCategory::DebugAndComments;

            case Omf::RecordType::Libhed:
            case Omf::RecordType::Libnam:
            case Omf::RecordType::Libloc:
            case Omf::RecordType::Libdic:
            case Omf::RecordType::MsLibHeader:
            case Omf::RecordType::MsLibEnd:
                return RecordCategory::Library;
        }
        return RecordCategory::Other;
    }

    QString GetRecordCategoryName( RecordCategory const category ) {
        switch ( category ) {
            case RecordCategory::Header:           return QStringLiteral( "Header & End"     );
            case RecordCategory::Names:            return QStringLiteral( "Logical Names"    );
            case RecordCategory::Segments:         return QStringLiteral( "Segments"         );
            case RecordCategory::Groups:           return QStringLiteral( "Groups"           );
            case RecordCategory::Publics:          return QStringLiteral( "Publics & Alias"  );
            case RecordCategory::Externals:        return QStringLiteral( "Externals"        );
            case RecordCategory::Data:             return QStringLiteral( "Code & Data"      );
            case RecordCategory::Fixups:           return QStringLiteral( "Fixups"           );
            case RecordCategory::DebugAndComments: return QStringLiteral( "Comments & Debug" );
            case RecordCategory::Library:          return QStringLiteral( "Library"          );
            case RecordCategory::Other:            return QStringLiteral( "Other / Unknown"  );
        }
        return QStringLiteral( "Other" );
    }

    QString DecodeToQString( std::string_view const rawBytes, Omf::CodePage const cp ) {
        std::string const utf8 { Omf::DecodeOmfString( rawBytes, cp ) };
        return QString::fromUtf8( utf8.data( ), static_cast<qsizetype>( utf8.size( ) ) );
    }

    QString FormatSymbolForDisplay( std::string_view const rawSymbol, DisplaySettings const& settings ) {
        std::string const demangled { Omf::DemangleSymbol( rawSymbol, settings.demangleOptions ) };
        return DecodeToQString( demangled, settings.codePage );
    }

    QString ResolveModuleDisplayName( Omf::OmfModule const& module, std::size_t const moduleIndex, Omf::CodePage const cp ) {
        if ( auto const rawName { module.GetModuleName( ) }; rawName.has_value( ) && !rawName->empty( ) ) {
            return DecodeToQString( *rawName, cp );
        }
        return QStringLiteral( "<Module #%1>" ).arg( moduleIndex + 1u );
    }

    QString FormatHex( std::uint64_t const value, int const minDigits ) {
        QString const digits {
            ( minDigits > 0 )
                ? QStringLiteral( "%1" ).arg( value, minDigits, 16, QLatin1Char( '0' ) ).toUpper( )
                : QString::number( value, 16 ).toUpper( )
        };
        return QStringLiteral( "0x" ) + digits;
    }

    QString FormatHex8( std::uint8_t const value ) {
        return FormatHex( value, 2 );
    }

    QString FormatHex16( std::uint16_t const value ) {
        return FormatHex( value, 4 );
    }

    QString FormatHex32( std::uint32_t const value ) {
        return FormatHex( value, 8 );
    }

    void InstallEnglishPluralFallback( ) {
        InstallEnglishPluralFallbackImpl( );
    }

    QString FormatByteCount( std::size_t const count ) {
        InstallEnglishPluralFallbackImpl( );
        int const n { static_cast<int>( std::min<std::size_t>( count, static_cast<std::size_t>( std::numeric_limits<int>::max( ) ) ) ) };
        return QCoreApplication::translate( "OmfExplorer", "%n byte(s)", nullptr, n );
    }

    ExpandedIteratedData ExpandIteratedBlocks(
        std::vector<Omf::OmfLidataRecord::IteratedDataBlock> const& blocks,
        std::size_t const                                           maxBytes
    ) {
        ExpandedIteratedData result;
        for ( auto const& block : blocks ) {
            ExpandBlockRecursive( block, maxBytes, 0, result );
            if ( result.truncated ) {
                break;
            }
        }
        return result;
    }

} // namespace OmfExplorer

