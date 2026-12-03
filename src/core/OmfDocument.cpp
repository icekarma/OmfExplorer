#include "core/OmfDocument.h"

#include <cstddef>
#include <cstdint>

#include <fstream>
#include <limits>
#include <utility>

#include <QFileInfo>

namespace OmfExplorer {

    namespace {

        std::filesystem::path QStringToFsPath( QString const& path ) {
#if defined _WIN32
            return std::filesystem::path { path.toStdWString( ) };
#else
            QByteArray const utf8 { path.toUtf8( ) };
            return std::filesystem::path { std::string( utf8.constData( ), static_cast<std::size_t>( utf8.size( ) ) ) };
#endif
        }

        std::size_t RecordFramedSize( Omf::OmfRecord const& rec ) {
            return 4u + rec.GetRawPayload( ).size( );
        }

    } // anonymous namespace

    OmfDocument::OmfDocument(
        QString                              filePath,
        QString                              displayName,
        Omf::OmfFile                         omfFile,
        std::vector<std::byte>               originalBytes,
        std::vector<Omf::OmfChecksumWarning> warnings
    ):
        _filePath             { std::move( filePath      ) },
        _displayName          { std::move( displayName   ) },
        _file                 { std::move( omfFile       ) },
        _originalBytes        { std::move( originalBytes ) },
        _loadChecksumWarnings { std::move( warnings      ) }
    {
        /*empty*/
    }

    std::unique_ptr<OmfDocument> OmfDocument::LoadFromFile(
        QString const&                filePath,
        Omf::ChecksumValidation const checksumValidation
    ) {
        std::filesystem::path const fsPath { QStringToFsPath( filePath ) };
        std::ifstream               stream( fsPath, std::ios::binary | std::ios::ate );
        if ( !stream ) {
            throw Omf::OmfException( "Failed to open file: " + filePath.toStdString( ) );
        }

        std::streampos const endPos { stream.tellg( ) };
        if ( endPos < std::streampos { 0 } ) {
            throw Omf::OmfException( "Failed to determine file size: " + filePath.toStdString( ) );
        }

        auto const fileSize64 { static_cast<std::uint64_t>( endPos ) };
        if ( fileSize64 > static_cast<std::uint64_t>( std::numeric_limits<std::size_t>::max( ) ) ) {
            throw Omf::OmfException( "File is too large to load into memory: " + filePath.toStdString( ) );
        }

        std::size_t const      fileSize { static_cast<std::size_t>( fileSize64 ) };
        std::vector<std::byte> rawBytes( fileSize );
        stream.seekg( 0, std::ios::beg );
        if ( ( fileSize > 0u ) && !stream.read( reinterpret_cast<char*>( rawBytes.data( ) ), static_cast<std::streamsize>( fileSize ) ) ) {
            throw Omf::OmfException( "Failed to read file: " + filePath.toStdString( ) );
        }

        std::vector<Omf::OmfChecksumWarning> warnings;
        Omf::OmfLoadOptions                  opts;
        opts.checksumValidation = checksumValidation;
        if ( checksumValidation == Omf::ChecksumValidation::WarnCallback ) {
            opts.onChecksumWarning = [&warnings]( Omf::OmfChecksumWarning const& w ) {
                warnings.push_back( w );
            };
        }

        Omf::OmfFile parsed { Omf::OmfFile::LoadFromMemory( rawBytes, opts ) };
        QFileInfo const fi( filePath );
        return std::unique_ptr<OmfDocument>(
            new OmfDocument(
                fi.absoluteFilePath( ),
                fi.fileName( ),
                std::move( parsed ),
                std::move( rawBytes ),
                std::move( warnings )
            )
        );
    }

    std::unique_ptr<OmfDocument> OmfDocument::FromOmfFile(
        QString const&         displayName,
        Omf::OmfFile           omfFile,
        std::vector<std::byte> originalBytes
    ) {
        return std::unique_ptr<OmfDocument>(
            new OmfDocument(
                QString { },
                displayName,
                std::move( omfFile ),
                std::move( originalBytes ),
                { }
            )
        );
    }

    Omf::OmfRecord const* OmfDocument::GetRecordAt( RecordLocation const& loc ) const noexcept {
        if ( loc.recordIndex < 0 ) {
            return nullptr;
        }
        auto const rIdx { static_cast<std::size_t>( loc.recordIndex ) };

        if ( loc.isLeading ) {
            auto const leading { _file.GetLeadingRecords( ) };
            return ( rIdx < leading.size( ) ) ? leading[rIdx].get( ) : nullptr;
        }
        if ( loc.isTrailing ) {
            auto const trailing { _file.GetTrailingRecords( ) };
            return ( rIdx < trailing.size( ) ) ? trailing[rIdx].get( ) : nullptr;
        }
        if ( loc.moduleIndex >= 0 ) {
            auto const& modules { _file.GetModules( ) };
            auto const  mIdx    { static_cast<std::size_t>( loc.moduleIndex ) };
            if ( mIdx < modules.size( ) ) {
                auto const recs { modules[mIdx].GetRecords( ) };
                return ( rIdx < recs.size( ) ) ? recs[rIdx].get( ) : nullptr;
            }
        }
        return nullptr;
    }

    Omf::OmfRecord* OmfDocument::GetRecordAt( RecordLocation const& loc ) noexcept {
        return const_cast<Omf::OmfRecord*>( std::as_const( *this ).GetRecordAt( loc ) );
    }

    std::size_t OmfDocument::ComputeRecordOffset( RecordLocation const& loc ) const {
        std::size_t offset { };

        auto const leading { _file.GetLeadingRecords( ) };
        for ( std::size_t i { }, limit { leading.size( ) }; i < limit; ++i ) {
            if ( loc.isLeading && ( static_cast<int>( i ) == loc.recordIndex ) ) {
                return offset;
            }
            offset += RecordFramedSize( *leading[i] );
        }

        auto const& modules { _file.GetModules( ) };
        for ( std::size_t m { }, modLimit { modules.size( ) }; m < modLimit; ++m ) {
            auto const recs { modules[m].GetRecords( ) };
            for ( std::size_t r { }, recLimit { recs.size( ) }; r < recLimit; ++r ) {
                if ( !loc.isLeading && !loc.isTrailing &&
                     ( static_cast<int>( m ) == loc.moduleIndex ) &&
                     ( static_cast<int>( r ) == loc.recordIndex ) )
                {
                    return offset;
                }
                offset += RecordFramedSize( *recs[r] );
            }
            offset += modules[m].GetTrailingLibraryPadding( ).size( );
        }

        auto const trailing { _file.GetTrailingRecords( ) };
        for ( std::size_t i { }, limit { trailing.size( ) }; i < limit; ++i ) {
            if ( loc.isTrailing && ( static_cast<int>( i ) == loc.recordIndex ) ) {
                return offset;
            }
            offset += RecordFramedSize( *trailing[i] );
        }

        return offset;
    }

    std::size_t OmfDocument::ComputeMsLibDictionaryOffset( ) const {
        if ( auto const* hdr { _file.GetMsLibHeader( ) }; ( hdr != nullptr ) && ( hdr->GetDictionaryFileOffset( ) != 0u ) ) {
            return hdr->GetDictionaryFileOffset( );
        }
        std::size_t offset { };
        for ( auto const& rec : _file.GetLeadingRecords( ) ) {
            offset += RecordFramedSize( *rec );
        }
        for ( auto const& mod : _file.GetModules( ) ) {
            for ( auto const& rec : mod.GetRecords( ) ) {
                offset += RecordFramedSize( *rec );
            }
            offset += mod.GetTrailingLibraryPadding( ).size( );
        }
        for ( auto const& rec : _file.GetTrailingRecords( ) ) {
            offset += RecordFramedSize( *rec );
        }
        return offset;
    }

    std::optional<RecordLocation> OmfDocument::FindLnamesRecordForIndex(
        int const            docIndex,
        int const            moduleIndex,
        Omf::NameIndex const nameIdx
    ) const noexcept {
        if ( !nameIdx.IsValid( ) || ( moduleIndex < 0 ) ) {
            return std::nullopt;
        }
        auto const& modules { _file.GetModules( ) };
        auto const  mIdx    { static_cast<std::size_t>( moduleIndex ) };
        if ( mIdx >= modules.size( ) ) {
            return std::nullopt;
        }

        std::size_t current { 1u };
        auto const  recs    { modules[mIdx].GetRecords( ) };
        for ( std::size_t r { }, recLimit { recs.size( ) }; r < recLimit; ++r ) {
            if ( auto const* lnames { recs[r]->As<Omf::OmfLnamesRecord>( ) }; lnames ) {
                std::size_t const count { lnames->GetNames( ).size( ) };
                if ( ( nameIdx.value >= current ) && ( nameIdx.value < ( current + count ) ) ) {
                    return RecordLocation { docIndex, moduleIndex, static_cast<int>( r ), false, false };
                }
                current += count;
            }
        }
        return std::nullopt;
    }

    std::optional<RecordLocation> OmfDocument::FindSegdefRecordForIndex(
        int const               docIndex,
        int const               moduleIndex,
        Omf::SegmentIndex const segIdx
    ) const noexcept {
        if ( !segIdx.IsValid( ) || ( moduleIndex < 0 ) ) {
            return std::nullopt;
        }
        auto const& modules { _file.GetModules( ) };
        auto const  mIdx    { static_cast<std::size_t>( moduleIndex ) };
        if ( mIdx >= modules.size( ) ) {
            return std::nullopt;
        }

        std::size_t current { 1u };
        auto const  recs    { modules[mIdx].GetRecords( ) };
        for ( std::size_t r { }, recLimit { recs.size( ) }; r < recLimit; ++r ) {
            if ( recs[r]->As<Omf::OmfSegdefRecord>( ) != nullptr ) {
                if ( current == segIdx.value ) {
                    return RecordLocation { docIndex, moduleIndex, static_cast<int>( r ), false, false };
                }
                ++current;
            }
        }
        return std::nullopt;
    }

    std::optional<RecordLocation> OmfDocument::FindGrpdefRecordForIndex(
        int const             docIndex,
        int const             moduleIndex,
        Omf::GroupIndex const grpIdx
    ) const noexcept {
        if ( !grpIdx.IsValid( ) || ( moduleIndex < 0 ) ) {
            return std::nullopt;
        }
        auto const& modules { _file.GetModules( ) };
        auto const  mIdx    { static_cast<std::size_t>( moduleIndex ) };
        if ( mIdx >= modules.size( ) ) {
            return std::nullopt;
        }

        std::size_t current { 1u };
        auto const  recs    { modules[mIdx].GetRecords( ) };
        for ( std::size_t r { }, recLimit { recs.size( ) }; r < recLimit; ++r ) {
            if ( recs[r]->As<Omf::OmfGrpdefRecord>( ) != nullptr ) {
                if ( current == grpIdx.value ) {
                    return RecordLocation { docIndex, moduleIndex, static_cast<int>( r ), false, false };
                }
                ++current;
            }
        }
        return std::nullopt;
    }

    std::optional<RecordLocation> OmfDocument::FindExtdefRecordForIndex(
        int const                docIndex,
        int const                moduleIndex,
        Omf::ExternalIndex const extIdx
    ) const noexcept {
        if ( !extIdx.IsValid( ) || ( moduleIndex < 0 ) ) {
            return std::nullopt;
        }
        auto const& modules { _file.GetModules( ) };
        auto const  mIdx    { static_cast<std::size_t>( moduleIndex ) };
        if ( mIdx >= modules.size( ) ) {
            return std::nullopt;
        }

        std::size_t current { 1u };
        auto const  recs    { modules[mIdx].GetRecords( ) };
        for ( std::size_t r { }, recLimit { recs.size( ) }; r < recLimit; ++r ) {
            std::size_t count { };
            if ( auto const* ext { recs[r]->As<Omf::OmfExtdefRecord>( ) }; ext ) {
                count = ext->GetSymbols( ).size( );
            } else if ( auto const* comdef { recs[r]->As<Omf::OmfComdefRecord>( ) }; comdef ) {
                count = comdef->GetSymbols( ).size( );
            } else if ( auto const* cext { recs[r]->As<Omf::OmfCextdefRecord>( ) }; cext ) {
                count = cext->GetExternals( ).size( );
            }
            if ( count > 0u ) {
                if ( ( extIdx.value >= current ) && ( extIdx.value < ( current + count ) ) ) {
                    return RecordLocation { docIndex, moduleIndex, static_cast<int>( r ), false, false };
                }
                current += count;
            }
        }
        return std::nullopt;
    }

    std::optional<std::string_view> OmfDocument::ResolveSegmentName(
        int const               moduleIndex,
        Omf::SegmentIndex const segIdx
    ) const noexcept {
        auto const loc { FindSegdefRecordForIndex( 0, moduleIndex, segIdx ) };
        if ( !loc.has_value( ) ) {
            return std::nullopt;
        }
        auto const* seg { GetRecordAt( *loc )->As<Omf::OmfSegdefRecord>( ) };
        if ( seg == nullptr ) {
            return std::nullopt;
        }
        return _file.GetModules( )[static_cast<std::size_t>( moduleIndex )].ResolveName( seg->GetSegmentNameIndex( ) );
    }

    std::optional<std::string_view> OmfDocument::ResolveGroupName(
        int const             moduleIndex,
        Omf::GroupIndex const grpIdx
    ) const noexcept {
        auto const loc { FindGrpdefRecordForIndex( 0, moduleIndex, grpIdx ) };
        if ( !loc.has_value( ) ) {
            return std::nullopt;
        }
        auto const* grp { GetRecordAt( *loc )->As<Omf::OmfGrpdefRecord>( ) };
        if ( grp == nullptr ) {
            return std::nullopt;
        }
        return _file.GetModules( )[static_cast<std::size_t>( moduleIndex )].ResolveName( grp->GetGroupNameIndex( ) );
    }

    std::optional<std::string_view> OmfDocument::ResolveExternalName(
        int const                moduleIndex,
        Omf::ExternalIndex const extIdx
    ) const noexcept {
        if ( !extIdx.IsValid( ) || ( moduleIndex < 0 ) ) {
            return std::nullopt;
        }
        auto const& modules { _file.GetModules( ) };
        auto const  mIdx    { static_cast<std::size_t>( moduleIndex ) };
        if ( mIdx >= modules.size( ) ) {
            return std::nullopt;
        }

        Omf::OmfModule const& module  { modules[mIdx] };
        std::size_t           current { 1u            };
        for ( auto const& rec : module.GetRecords( ) ) {
            if ( auto const* ext { rec->As<Omf::OmfExtdefRecord>( ) }; ext ) {
                auto const& syms { ext->GetSymbols( ) };
                if ( ( extIdx.value >= current ) && ( extIdx.value < ( current + syms.size( ) ) ) ) {
                    return syms[extIdx.value - current].name;
                }
                current += syms.size( );
            } else if ( auto const* comdef { rec->As<Omf::OmfComdefRecord>( ) }; comdef ) {
                auto const& syms { comdef->GetSymbols( ) };
                if ( ( extIdx.value >= current ) && ( extIdx.value < ( current + syms.size( ) ) ) ) {
                    return syms[extIdx.value - current].name;
                }
                current += syms.size( );
            } else if ( auto const* cext { rec->As<Omf::OmfCextdefRecord>( ) }; cext ) {
                auto const& syms { cext->GetExternals( ) };
                if ( ( extIdx.value >= current ) && ( extIdx.value < ( current + syms.size( ) ) ) ) {
                    return module.ResolveName( syms[extIdx.value - current].logicalNameIndex );
                }
                current += syms.size( );
            }
        }
        return std::nullopt;
    }

} // namespace OmfExplorer
