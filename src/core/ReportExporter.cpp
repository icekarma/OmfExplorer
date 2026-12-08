#include "core/ReportExporter.h"

#include "core/RecordSchema.h"

#include <cstddef>
#include <cstdint>

#include <algorithm>
#include <span>
#include <vector>

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QStringList>

namespace OmfExplorer {

    namespace {

        QString FormatHexDump(
            std::span<std::byte const> const bytes,
            Omf::CodePage const              codePage,
            QString const&                   indent
        ) {
            QString out;
            constexpr std::size_t kCols { 16u };
            for ( std::size_t off { }, limit { bytes.size( ) }; off < limit; off += kCols ) {
                out.append( indent );
                out.append( QStringLiteral( "%1: " ).arg( off, 4, 16, QLatin1Char( '0' ) ).toUpper( ) );

                QString ascii;
                for ( std::size_t c { }; c < kCols; ++c ) {
                    if ( ( off + c ) < limit ) {
                        auto const v { static_cast<std::uint8_t>( bytes[off + c] ) };
                        out.append( QStringLiteral( "%1 " ).arg( v, 2, 16, QLatin1Char( '0' ) ).toUpper( ) );
                        if ( ( v >= 0x20u ) && ( v <= 0x7Eu ) ) {
                            ascii.append( QLatin1Char( static_cast<char>( v ) ) );
                        } else if ( v >= 0x80u ) {
                            char const    rawChar { static_cast<char>( v ) };
                            QString const dec     { DecodeToQString( std::string_view { &rawChar, 1u }, codePage ) };
                            ascii.append( ( dec.size( ) == 1 ) && dec[0].isPrint( ) ? dec[0] : QLatin1Char( '.' ) );
                        } else {
                            ascii.append( QLatin1Char( '.' ) );
                        }
                    } else {
                        out.append( QStringLiteral( "   " ) );
                    }
                    if ( c == 7u ) {
                        out.append( QLatin1Char( ' ' ) );
                    }
                }
                out.append( QStringLiteral( " |" ) );
                out.append( ascii );
                out.append( QStringLiteral( "|\n" ) );
            }
            return out;
        }

        void AppendDecodedFields(
            QString&                        out,
            std::vector<DecodedField> const& fields,
            int const                       depth
        ) {
            QString const indent( depth * 2, QLatin1Char( ' ' ) );
            for ( DecodedField const& f : fields ) {
                out.append( indent );
                out.append( f.name );
                if ( !f.value.isEmpty( ) ) {
                    out.append( QStringLiteral( ": " ) );
                    out.append( f.value );
                }
                if ( !f.detail.isEmpty( ) ) {
                    out.append( QStringLiteral( "  (" ) );
                    out.append( f.detail );
                    out.append( QLatin1Char( ')' ) );
                }
                out.append( QLatin1Char( '\n' ) );
                if ( !f.children.empty( ) ) {
                    AppendDecodedFields( out, f.children, depth + 1 );
                }
            }
        }

        void AppendRecordDump(
            QString&                 out,
            OmfDocument const&       document,
            RecordLocation const&    loc,
            DumpExportOptions const& options
        ) {
            Omf::OmfRecord const* const rec { document.GetRecordAt( loc ) };
            if ( rec == nullptr ) {
                return;
            }
            DecodedRecord const decoded { RecordSchema::DecodeRecord( document, loc, options.displaySettings ) };

            QString line { QStringLiteral( "  [%1] " ).arg( loc.recordIndex, 4 ) };
            if ( options.includeFileOffsets ) {
                line.append( FormatHex( decoded.fileOffset, 6 ) );
                line.append( QStringLiteral( "  " ) );
            }
            line.append( decoded.title );
            line.append( QStringLiteral( "  | Payload %1 | Total %2 | Checksum %3" )
                .arg( FormatByteCount( decoded.payloadSize ), FormatByteCount( decoded.totalSize ), FormatHex8( decoded.originalChecksum ) ) );
            if ( !decoded.isMsLibRecord && !decoded.checksumValid ) {
                line.append( QStringLiteral( " (BAD, expected %1)" ).arg( FormatHex8( decoded.computedChecksum ) ) );
            }
            line.append( QLatin1Char( '\n' ) );
            out.append( line );

            if ( options.verbose && !decoded.fields.empty( ) ) {
                AppendDecodedFields( out, decoded.fields, 3 );
            }

            if ( options.includeRawHex && !rec->GetRawPayload( ).empty( ) ) {
                out.append( QStringLiteral( "      Raw Payload (%1):\n" ).arg( FormatByteCount( rec->GetRawPayload( ).size( ) ) ) );
                out.append( FormatHexDump( rec->GetRawPayload( ), options.displaySettings.codePage, QStringLiteral( "        " ) ) );
            }

            if ( options.expandIterated ) {
                if ( auto const* lid { rec->As<Omf::OmfLidataRecord>( ) }; lid ) {
                    auto const exp { ExpandIteratedBlocks( lid->GetBlocks( ) ) };
                    out.append( QStringLiteral( "      Expanded LIDATA (%1%2):\n" )
                        .arg( FormatByteCount( exp.bytes.size( ) ), exp.truncated ? QStringLiteral( ", truncated" ) : QString { } ) );
                    out.append( FormatHexDump( exp.bytes, options.displaySettings.codePage, QStringLiteral( "        " ) ) );
                } else if ( auto const* pid { rec->As<Omf::OmfPidataRecord>( ) }; pid ) {
                    auto const exp { ExpandIteratedBlocks( pid->GetBlocks( ) ) };
                    out.append( QStringLiteral( "      Expanded PIDATA (%1%2):\n" )
                        .arg( FormatByteCount( exp.bytes.size( ) ), exp.truncated ? QStringLiteral( ", truncated" ) : QString { } ) );
                    out.append( FormatHexDump( exp.bytes, options.displaySettings.codePage, QStringLiteral( "        " ) ) );
                }
            }
        }

        QString JoinOccurrences( std::vector<SymbolOccurrence> const& list, bool const includeKind ) {
            QStringList parts;
            parts.reserve( static_cast<qsizetype>( list.size( ) ) );
            for ( SymbolOccurrence const& occ : list ) {
                QString item { includeKind ? QStringLiteral( "%1 (%2)" ).arg( occ.moduleDisplayName, occ.kindLabel ) : occ.moduleDisplayName };
                if ( !parts.contains( item ) ) {
                    parts.append( item );
                }
            }
            return parts.join( QStringLiteral( "; " ) );
        }

        QString PrimaryKind( SymbolCatalogEntry const& entry ) {
            if ( !entry.definitions.empty( ) ) {
                return entry.definitions.front( ).kindLabel;
            }
            if ( !entry.references.empty( ) ) {
                return entry.references.front( ).kindLabel;
            }
            return QStringLiteral( "EXTDEF" );
        }

        QString CsvEscape( QString const& s ) {
            bool const needsQuote {
                s.contains( QLatin1Char( ','  ) ) ||
                s.contains( QLatin1Char( '"'  ) ) ||
                s.contains( QLatin1Char( '\n' ) ) ||
                s.contains( QLatin1Char( '\r' ) )
            };
            if ( !needsQuote ) {
                return s;
            }
            QString escaped { s };
            escaped.replace( QLatin1Char( '"' ), QStringLiteral( "\"\"" ) );
            return QLatin1Char( '"' ) + escaped + QLatin1Char( '"' );
        }

        QString MarkdownEscape( QString const& s ) {
            QString escaped { s };
            escaped.replace( QLatin1Char( '|'  ), QStringLiteral( "\\|" ) );
            escaped.replace( QLatin1Char( '\n' ), QLatin1Char( ' ' ) );
            escaped.replace( QLatin1Char( '\r' ), QLatin1Char( ' ' ) );
            return escaped;
        }

    } // anonymous namespace

    QString ReportExporter::ExportDocumentDump(
        OmfDocument const&       document,
        int const                docIndex,
        DumpExportOptions const& options
    ) {
        QString out;
        Omf::OmfFile const& file { document.GetFile( ) };

        out.append( QStringLiteral( "===============================================================================\n" ) );
        out.append( QStringLiteral( "OMF Dump: %1\n" ).arg( document.GetDisplayName( ) ) );
        if ( !document.GetFilePath( ).isEmpty( ) ) {
            out.append( QStringLiteral( "Path    : %1\n" ).arg( QDir::toNativeSeparators( document.GetFilePath( ) ) ) );
        }
        out.append( QStringLiteral( "Format  : %1 | Modules: %2 | Records: %3\n" )
            .arg( file.IsMsLibrary( ) ? QStringLiteral( "MS-DOS .LIB" ) : ( file.IsIntelLibrary( ) ? QStringLiteral( "Intel .LIB" ) : QStringLiteral( ".OBJ" ) ) )
            .arg( file.GetModules( ).size( ) )
            .arg( file.GetRecords( ).size( ) ) );
        if ( auto const* hdr { file.GetMsLibHeader( ) }; hdr != nullptr ) {
            out.append( QStringLiteral( "MS .LIB : PageSize %1 | DictOffset %2 | DictBlocks %3 | CaseSensitive %4\n" )
                .arg( FormatByteCount( hdr->GetPageSize( ) ), FormatHex( hdr->GetDictionaryFileOffset( ) ) )
                .arg( hdr->GetDictionaryBlockCount( ) )
                .arg( hdr->IsCaseSensitive( ) ? QStringLiteral( "Yes" ) : QStringLiteral( "No" ) ) );
        }
        out.append( QStringLiteral( "===============================================================================\n\n" ) );

        // Leading records
        auto const leading { file.GetLeadingRecords( ) };
        if ( !leading.empty( ) ) {
            out.append( QStringLiteral( "--- Leading Library Records (%1) ---\n" ).arg( leading.size( ) ) );
            for ( std::size_t i { }, limit { leading.size( ) }; i < limit; ++i ) {
                AppendRecordDump( out, document, RecordLocation { docIndex, -1, static_cast<int>( i ), true, false }, options );
            }
            out.append( QLatin1Char( '\n' ) );
        }

        // Modules
        auto const& modules { file.GetModules( ) };
        for ( std::size_t m { }, modLimit { modules.size( ) }; m < modLimit; ++m ) {
            QString const modName { ResolveModuleDisplayName( modules[m], m, options.displaySettings.codePage ) };
            out.append( QStringLiteral( "=== Module #%1: %2 (%3) ===\n" )
                .arg( m )
                .arg( modName, QCoreApplication::translate( "OmfExplorer", "%n record(s)", nullptr, static_cast<int>( modules[m].GetRecords( ).size( ) ) ) ) );

            auto const recs { modules[m].GetRecords( ) };
            for ( std::size_t r { }, recLimit { recs.size( ) }; r < recLimit; ++r ) {
                AppendRecordDump( out, document, RecordLocation { docIndex, static_cast<int>( m ), static_cast<int>( r ), false, false }, options );
            }
            out.append( QLatin1Char( '\n' ) );
        }

        // Trailing records
        auto const trailing { file.GetTrailingRecords( ) };
        if ( !trailing.empty( ) ) {
            out.append( QStringLiteral( "--- Trailing Library Records (%1) ---\n" ).arg( trailing.size( ) ) );
            for ( std::size_t i { }, limit { trailing.size( ) }; i < limit; ++i ) {
                AppendRecordDump( out, document, RecordLocation { docIndex, -1, static_cast<int>( i ), false, true }, options );
            }
            out.append( QLatin1Char( '\n' ) );
        }

        // MS .LIB hashed dictionary
        if ( !file.GetTrailingLibraryDictionary( ).empty( ) ) {
            DecodedRecord const dictDec { RecordSchema::DecodeMsLibDictionary( document, docIndex, options.displaySettings ) };
            out.append( QStringLiteral( "--- %1 (%2) ---\n" ).arg( dictDec.title, dictDec.subtitle ) );
            if ( options.verbose ) {
                AppendDecodedFields( out, dictDec.fields, 1 );
            }
            if ( options.includeRawHex ) {
                out.append( FormatHexDump( file.GetTrailingLibraryDictionary( ), options.displaySettings.codePage, QStringLiteral( "  " ) ) );
            }
            out.append( QLatin1Char( '\n' ) );
        }

        return out;
    }

    QString ReportExporter::ExportSymbolCatalog(
        OmfWorkspace const&         workspace,
        CatalogExportOptions const& options
    ) {
        WorkspaceSymbolIndex index;
        index.Rebuild( workspace, options.indexOptions );

        auto const& defined    { index.GetDefinedSymbols( )    };
        auto const& unresolved { index.GetUnresolvedExterns( ) };
        auto const  codePage   { workspace.GetDisplaySettings( ).codePage };

        QString out;

        if ( options.format == CatalogExportFormat::Csv ) {
            out.append( QStringLiteral( "Section,Symbol,RawName,Kind,DefinedIn,RefCount,ReferencedBy\n" ) );
            auto emitCsvSection = [&]( QString const& section, std::vector<SymbolCatalogEntry> const& entries ) {
                for ( SymbolCatalogEntry const& e : entries ) {
                    QString const rawQ { DecodeToQString( e.rawName, codePage ) };
                    QStringList const cols {
                        CsvEscape( section ),
                        CsvEscape( e.displayName ),
                        CsvEscape( rawQ ),
                        CsvEscape( PrimaryKind( e ) ),
                        CsvEscape( JoinOccurrences( e.definitions, false ) ),
                        QString::number( e.references.size( ) ),
                        CsvEscape( JoinOccurrences( e.references, false ) )
                    };
                    out.append( cols.join( QLatin1Char( ',' ) ) );
                    out.append( QLatin1Char( '\n' ) );
                }
            };
            if ( options.includeDefined )    { emitCsvSection( QStringLiteral( "Defined" ),    defined    ); }
            if ( options.includeUnresolved ) { emitCsvSection( QStringLiteral( "Unresolved" ), unresolved ); }
            return out;
        }

        if ( options.format == CatalogExportFormat::Markdown ) {
            out.append( QStringLiteral( "# OMF Workspace Symbol Catalog\n\n" ) );
            out.append( QStringLiteral( "- **Open Files:** %1\n- **Defined Symbols:** %2\n- **Unresolved Externals:** %3\n\n" )
                .arg( workspace.GetDocumentCount( ) )
                .arg( defined.size( ) )
                .arg( unresolved.size( ) ) );

            if ( options.includeDefined ) {
                out.append( QStringLiteral( "## Defined Symbols (%1)\n\n" ).arg( defined.size( ) ) );
                out.append( QStringLiteral( "| Symbol | Kind | Defined In | Refs | Referenced By |\n" ) );
                out.append( QStringLiteral( "| :--- | :--- | :--- | ---: | :--- |\n" ) );
                for ( SymbolCatalogEntry const& e : defined ) {
                    out.append( QStringLiteral( "| `%1` | %2 | %3 | %4 | %5 |\n" )
                        .arg( MarkdownEscape( e.displayName ) )
                        .arg( MarkdownEscape( PrimaryKind( e ) ) )
                        .arg( MarkdownEscape( JoinOccurrences( e.definitions, false ) ) )
                        .arg( e.references.size( ) )
                        .arg( MarkdownEscape( JoinOccurrences( e.references, false ) ) ) );
                }
                out.append( QLatin1Char( '\n' ) );
            }

            if ( options.includeUnresolved ) {
                out.append( QStringLiteral( "## Unresolved Externals (%1)\n\n" ).arg( unresolved.size( ) ) );
                out.append( QStringLiteral( "| Symbol | Kind | Refs | Referenced By |\n" ) );
                out.append( QStringLiteral( "| :--- | :--- | ---: | :--- |\n" ) );
                for ( SymbolCatalogEntry const& e : unresolved ) {
                    out.append( QStringLiteral( "| `%1` | %2 | %3 | %4 |\n" )
                        .arg( MarkdownEscape( e.displayName ) )
                        .arg( MarkdownEscape( PrimaryKind( e ) ) )
                        .arg( e.references.size( ) )
                        .arg( MarkdownEscape( JoinOccurrences( e.references, false ) ) ) );
                }
                out.append( QLatin1Char( '\n' ) );
            }
            return out;
        }

        // PlainText aligned table
        out.append( QStringLiteral( "OMF Workspace Symbol Catalog (%1, %2 defined, %3 unresolved)\n" )
            .arg( QCoreApplication::translate( "OmfExplorer", "%n file(s)", nullptr, workspace.GetDocumentCount( ) ) )
            .arg( defined.size( ) )
            .arg( unresolved.size( ) ) );
        out.append( QStringLiteral( "===============================================================================\n\n" ) );

        auto emitTextTable = [&]( QString const& heading, std::vector<SymbolCatalogEntry> const& entries, bool const hasDefCol ) {
            out.append( QStringLiteral( "%1 (%2)\n" ).arg( heading ).arg( entries.size( ) ) );
            out.append( QString( 79, QLatin1Char( '-' ) ) );
            out.append( QLatin1Char( '\n' ) );
            if ( entries.empty( ) ) {
                out.append( QStringLiteral( "  (none)\n\n" ) );
                return;
            }

            qsizetype wSym  { 6 };
            qsizetype wKind { 4 };
            qsizetype wDef  { 10 };
            for ( SymbolCatalogEntry const& e : entries ) {
                wSym  = std::max( wSym,  e.displayName.size( ) );
                wKind = std::max( wKind, PrimaryKind( e ).size( ) );
                if ( hasDefCol ) {
                    wDef = std::max( wDef, JoinOccurrences( e.definitions, false ).size( ) );
                }
            }
            wSym  = std::min<qsizetype>( wSym,  48 );
            wKind = std::min<qsizetype>( wKind, 14 );
            wDef  = std::min<qsizetype>( wDef,  32 );

            if ( hasDefCol ) {
                out.append( QStringLiteral( "%1  %2  %3  %4  %5\n" )
                    .arg( QStringLiteral( "Symbol" ),     -wSym  )
                    .arg( QStringLiteral( "Kind" ),       -wKind )
                    .arg( QStringLiteral( "Defined In" ), -wDef  )
                    .arg( QStringLiteral( "Refs" ),        4     )
                    .arg( QStringLiteral( "Referenced By" )      ) );
            } else {
                out.append( QStringLiteral( "%1  %2  %3  %4\n" )
                    .arg( QStringLiteral( "Symbol" ), -wSym  )
                    .arg( QStringLiteral( "Kind" ),   -wKind )
                    .arg( QStringLiteral( "Refs" ),    4     )
                    .arg( QStringLiteral( "Referenced By" )  ) );
            }

            for ( SymbolCatalogEntry const& e : entries ) {
                QString const refs { JoinOccurrences( e.references, false ) };
                if ( hasDefCol ) {
                    out.append( QStringLiteral( "%1  %2  %3  %4  %5\n" )
                        .arg( e.displayName,                          -wSym  )
                        .arg( PrimaryKind( e ),                       -wKind )
                        .arg( JoinOccurrences( e.definitions, false ), -wDef )
                        .arg( e.references.size( ),                    4     )
                        .arg( refs                                           ) );
                } else {
                    out.append( QStringLiteral( "%1  %2  %3  %4\n" )
                        .arg( e.displayName,        -wSym  )
                        .arg( PrimaryKind( e ),     -wKind )
                        .arg( e.references.size( ),  4     )
                        .arg( refs                         ) );
                }
            }
            out.append( QLatin1Char( '\n' ) );
        };

        if ( options.includeDefined )    { emitTextTable( QStringLiteral( "Defined Symbols" ),      defined,    true  ); }
        if ( options.includeUnresolved ) { emitTextTable( QStringLiteral( "Unresolved Externals" ), unresolved, false ); }
        return out;
    }

    bool ReportExporter::WriteTextToFile(
        QString const& filePath,
        QString const& content,
        QString* const outError
    ) {
        QFile file( filePath );
        if ( !file.open( QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text ) ) {
            if ( outError != nullptr ) {
                *outError = file.errorString( );
            }
            return false;
        }
        QByteArray const utf8 { content.toUtf8( ) };
        if ( file.write( utf8 ) != utf8.size( ) ) {
            if ( outError != nullptr ) {
                *outError = file.errorString( );
            }
            return false;
        }
        return true;
    }

} // namespace OmfExplorer

