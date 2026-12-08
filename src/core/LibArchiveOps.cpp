#include "core/LibArchiveOps.h"

#include <cstddef>

#include <exception>
#include <filesystem>
#include <format>
#include <string>

#include <QDir>

namespace OmfExplorer {

    namespace {

        constexpr bool IsAsciiAlnum( char const ch ) noexcept {
            return ( ( ch >= '0' ) && ( ch <= '9' ) )
                || ( ( ch >= 'A' ) && ( ch <= 'Z' ) )
                || ( ( ch >= 'a' ) && ( ch <= 'z' ) );
        }

        constexpr char ToLowerAscii( char const ch ) noexcept {
            return ( ( ch >= 'A' ) && ( ch <= 'Z' ) )
                ? static_cast<char>( ch + ( 'a' - 'A' ) )
                : ch;
        }

        constexpr bool IsWindowsReservedDeviceName( std::string_view const name ) noexcept {
            if ( ( name.size( ) != 3u ) && ( name.size( ) != 4u ) ) {
                return false;
            }
            char lower[4] { };
            for ( std::size_t i { }; i < name.size( ); ++i ) {
                lower[i] = ToLowerAscii( name[i] );
            }
            std::string_view const stem { lower, name.size( ) };
            if ( stem.size( ) == 3u ) {
                return ( stem == "con" )
                    || ( stem == "prn" )
                    || ( stem == "aux" )
                    || ( stem == "nul" );
            }
            bool const isPortPrefix { stem.starts_with( "com" ) || stem.starts_with( "lpt" ) };
            bool const isPortDigit  { ( stem[3] >= '1' ) && ( stem[3] <= '9' ) };
            return isPortPrefix && isPortDigit;
        }

        std::filesystem::path QStringToFsPath( QString const& path ) {
#if defined _WIN32
            return std::filesystem::path { path.toStdWString( ) };
#else
            return std::filesystem::path { path.toStdString( ) };
#endif
        }

    } // anonymous namespace

    QString LibArchiveOps::SanitizeModuleStem(
        std::string_view const rawModuleName,
        std::size_t const      fallbackIndex,
        bool const             preserveCase
    ) {
        // 1. Strip drive prefix (e.g., "C:") and directory separators ('\' or '/')
        std::size_t const lastSlash { rawModuleName.find_last_of( "\\/:" ) };
        std::string_view  baseName  {
            ( lastSlash == std::string_view::npos ) ? rawModuleName : rawModuleName.substr( lastSlash + 1u )
        };

        // 2. Strip trailing extension (e.g., ".c", ".cpp", ".asm", ".obj")
        std::size_t const lastDot { baseName.find_last_of( '.' ) };
        if ( ( lastDot != std::string_view::npos ) && ( lastDot > 0u ) ) {
            baseName = baseName.substr( 0u, lastDot );
        }

        // 3. Keep portable ASCII filename characters
        std::string cleanStem;
        cleanStem.reserve( baseName.size( ) );
        for ( char const ch : baseName ) {
            if ( IsAsciiAlnum( ch ) || ( ch == '_' ) || ( ch == '-' ) ) {
                cleanStem.push_back( preserveCase ? ch : ToLowerAscii( ch ) );
            } else if ( ( ch == ' ' ) || ( ch == '.' ) ) {
                cleanStem.push_back( '_' );
            }
        }

        if ( cleanStem.empty( ) ) {
            cleanStem = std::format( "module_{:03}", fallbackIndex );
        } else if ( IsWindowsReservedDeviceName( cleanStem ) ) {
            cleanStem.push_back( '_' );
        }

        return QString::fromLatin1( cleanStem.data( ), static_cast<qsizetype>( cleanStem.size( ) ) );
    }

    QString LibArchiveOps::DisambiguateObjFileName(
        QString const& stem,
        QSet<QString>& usedLowerNames
    ) {
        QString candidate { stem + QStringLiteral( ".obj" ) };
        if ( !usedLowerNames.contains( candidate.toLower( ) ) ) {
            usedLowerNames.insert( candidate.toLower( ) );
            return candidate;
        }

        for ( int suffix { 2 }; ; ++suffix ) {
            candidate = QStringLiteral( "%1_%2.obj" ).arg( stem ).arg( suffix );
            if ( !usedLowerNames.contains( candidate.toLower( ) ) ) {
                usedLowerNames.insert( candidate.toLower( ) );
                return candidate;
            }
        }
    }

    std::vector<Omf::OmfModule> LibArchiveOps::LoadModulesFromFile(
        QString const&                filePath,
        Omf::ChecksumValidation const validation,
        QString* const                outError
    ) {
        std::vector<Omf::OmfModule> result;
        try {
            Omf::OmfLoadOptions opts;
            opts.checksumValidation = validation;
            Omf::OmfFile loaded { Omf::OmfFile::LoadFromFile( QStringToFsPath( filePath ), opts ) };
            auto const&  mods   { loaded.GetModules( ) };
            result.reserve( mods.size( ) );
            for ( Omf::OmfModule const& m : mods ) {
                Omf::OmfModule cloned { m.Clone( ) };
                cloned.SetTrailingLibraryPadding( { } );
                result.push_back( std::move( cloned ) );
            }
            if ( result.empty( ) && ( outError != nullptr ) ) {
                *outError = QStringLiteral( "File contains no OMF object modules." );
            }
        } catch ( std::exception const& ex ) {
            if ( outError != nullptr ) {
                *outError = QString::fromUtf8( ex.what( ) );
            }
            result.clear( );
        }
        return result;
    }

    bool LibArchiveOps::ExtractModuleToFile(
        Omf::OmfModule const&     module,
        QString const&            destPath,
        Omf::ChecksumPolicy const checksumPolicy,
        QString* const            outError
    ) {
        try {
            Omf::OmfSaveOptions opts;
            opts.checksumPolicy = checksumPolicy;
            module.SaveToFile( QStringToFsPath( destPath ), opts );
            return true;
        } catch ( std::exception const& ex ) {
            if ( outError != nullptr ) {
                *outError = QString::fromUtf8( ex.what( ) );
            }
            return false;
        }
    }

    bool LibArchiveOps::ExplodeArchiveToDirectory(
        OmfDocument const&          document,
        QString const&              outputDir,
        bool const                  preserveCase,
        std::vector<QString>* const outWrittenPaths,
        QString* const              outError
    ) {
        QDir dir( outputDir );
        if ( !dir.exists( ) && !dir.mkpath( QStringLiteral( "." ) ) ) {
            if ( outError != nullptr ) {
                *outError = QStringLiteral( "Could not create output directory: %1" ).arg( QDir::toNativeSeparators( outputDir ) );
            }
            return false;
        }

        auto const& modules { document.GetFile( ).GetModules( ) };
        if ( modules.empty( ) ) {
            if ( outError != nullptr ) {
                *outError = QStringLiteral( "Document contains no modules to explode." );
            }
            return false;
        }

        QSet<QString> usedLowerNames;
        if ( outWrittenPaths != nullptr ) {
            outWrittenPaths->clear( );
            outWrittenPaths->reserve( modules.size( ) );
        }

        for ( std::size_t i { }, limit { modules.size( ) }; i < limit; ++i ) {
            std::string_view const rawName  { modules[i].GetModuleName( ).value_or( "" ) };
            QString const          stem     { SanitizeModuleStem( rawName, i + 1u, preserveCase ) };
            QString const          fileName { DisambiguateObjFileName( stem, usedLowerNames ) };
            QString const          fullPath { dir.filePath( fileName ) };

            if ( !ExtractModuleToFile( modules[i], fullPath, document.GetSaveChecksumPolicy( ), outError ) ) {
                return false;
            }
            if ( outWrittenPaths != nullptr ) {
                outWrittenPaths->push_back( fullPath );
            }
        }

        return true;
    }

} // namespace OmfExplorer

