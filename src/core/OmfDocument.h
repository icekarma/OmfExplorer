#pragma once

#include "core/OmfTypes.h"
#include "core/UndoCommands.h"

#include <omf/Omf.h>

#include <cstddef>
#include <cstdint>

#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include <QString>

namespace OmfExplorer {

    //=========================================================================
    // OmfDocument - Owns a single loaded or newly created .obj / .lib file
    //=========================================================================

    class OmfDocument final {

    public:

        static std::unique_ptr<OmfDocument> LoadFromFile(
            QString const&               filePath,
            Omf::ChecksumValidation const checksumValidation = Omf::ChecksumValidation::WarnCallback
        );

        static std::unique_ptr<OmfDocument> FromOmfFile(
            QString const&         displayName,
            Omf::OmfFile           omfFile,
            std::vector<std::byte> originalBytes = { }
        );

        QString const&                        GetFilePath( ) const noexcept          { return _filePath;             }
        QString const&                        GetDisplayName( ) const noexcept       { return _displayName;          }
        Omf::OmfFile const&                   GetFile( ) const noexcept              { return _file;                 }
        Omf::OmfFile&                         GetFile( ) noexcept                    { return _file;                 }
        std::span<std::byte const>            GetOriginalBytes( ) const noexcept     { return _originalBytes;        }
        std::vector<Omf::OmfChecksumWarning> const& GetLoadChecksumWarnings( ) const noexcept { return _loadChecksumWarnings; }

        Omf::ChecksumPolicy GetSaveChecksumPolicy( ) const noexcept                  { return _saveChecksumPolicy;   }
        void                SetSaveChecksumPolicy( Omf::ChecksumPolicy const policy ) noexcept { _saveChecksumPolicy = policy; }

        UndoStack&       GetUndoStack( ) noexcept       { return _undoStack; }
        UndoStack const& GetUndoStack( ) const noexcept { return _undoStack; }

        bool IsDirty( ) const noexcept { return !_undoStack.IsClean( ) || _file.IsDirty( ); }

        // Saves to targetPath (or existing _filePath if empty). Updates _filePath, _originalBytes,
        // reloads clean round-trip state, and marks UndoStack clean.
        void SaveToFile( QString const& targetPath = { }, std::optional<Omf::ChecksumPolicy> const policyOverride = std::nullopt );

        // Replaces record at loc and returns the previous record (used by ModifyRecordCommand).
        std::unique_ptr<Omf::OmfRecord> ReplaceRecordAt( RecordLocation const& loc, std::unique_ptr<Omf::OmfRecord> replacement );

        // Record lookup & offset computation
        Omf::OmfRecord const* GetRecordAt( RecordLocation const& loc ) const noexcept;
        Omf::OmfRecord*       GetRecordAt( RecordLocation const& loc ) noexcept;
        std::size_t           ComputeRecordOffset( RecordLocation const& loc ) const;
        std::size_t           ComputeMsLibDictionaryOffset( ) const;

        // 1-based OMF index resolution & picker-list helpers within a specific module
        std::optional<RecordLocation> FindLnamesRecordForIndex( int const docIndex, int const moduleIndex, Omf::NameIndex const nameIdx ) const noexcept;
        std::optional<RecordLocation> FindSegdefRecordForIndex( int const docIndex, int const moduleIndex, Omf::SegmentIndex const segIdx ) const noexcept;
        std::optional<RecordLocation> FindGrpdefRecordForIndex( int const docIndex, int const moduleIndex, Omf::GroupIndex const grpIdx ) const noexcept;
        std::optional<RecordLocation> FindExtdefRecordForIndex( int const docIndex, int const moduleIndex, Omf::ExternalIndex const extIdx ) const noexcept;

        std::optional<std::string_view> ResolveSegmentName( int const moduleIndex, Omf::SegmentIndex const segIdx ) const noexcept;
        std::optional<std::string_view> ResolveGroupName( int const moduleIndex, Omf::GroupIndex const grpIdx ) const noexcept;
        std::optional<std::string_view> ResolveExternalName( int const moduleIndex, Omf::ExternalIndex const extIdx ) const noexcept;

        std::vector<std::pair<std::uint16_t, QString>> ListLogicalNames( int const moduleIndex, Omf::CodePage const cp ) const;
        std::vector<std::pair<std::uint16_t, QString>> ListSegments( int const moduleIndex, Omf::CodePage const cp ) const;
        std::vector<std::pair<std::uint16_t, QString>> ListGroups( int const moduleIndex, Omf::CodePage const cp ) const;
        std::vector<std::pair<std::uint16_t, QString>> ListExternals( int const moduleIndex, DisplaySettings const& settings ) const;

    private:

        OmfDocument(
            QString                              filePath,
            QString                              displayName,
            Omf::OmfFile                         omfFile,
            std::vector<std::byte>               originalBytes,
            std::vector<Omf::OmfChecksumWarning> warnings
        );

        QString                              _filePath;
        QString                              _displayName;
        Omf::OmfFile                         _file;
        std::vector<std::byte>               _originalBytes;
        std::vector<Omf::OmfChecksumWarning> _loadChecksumWarnings;
        Omf::ChecksumPolicy                  _saveChecksumPolicy { Omf::ChecksumPolicy::PreserveOriginal };
        UndoStack                            _undoStack;

    };

} // namespace OmfExplorer

