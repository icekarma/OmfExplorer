#pragma once

#include "core/OmfDocument.h"
#include "core/OmfTypes.h"

#include <omf/Omf.h>

#include <cstddef>

#include <string_view>
#include <vector>

#include <QSet>
#include <QString>

namespace OmfExplorer {

    //=========================================================================
    // LibArchiveOps - .LIB module import, extraction & explosion utilities
    //=========================================================================

    class LibArchiveOps final {

    public:

        // Extracts a clean, portable filename stem from a DOS/Windows/Unix THEADR module name
        // (matching omfexplode: strips path/drive/ext, guards Windows reserved device names).
        static QString SanitizeModuleStem(
            std::string_view const rawModuleName,
            std::size_t const      fallbackIndex,
            bool const             preserveCase = false
        );

        // Returns a unique "<stem>.obj" (or "<stem>_2.obj", ...) filename, updating usedLowerNames.
        static QString DisambiguateObjFileName(
            QString const& stem,
            QSet<QString>& usedLowerNames
        );

        // Loads all OmfModule instances from an .obj or .lib file on disk for importing/replacing.
        static std::vector<Omf::OmfModule> LoadModulesFromFile(
            QString const&               filePath,
            Omf::ChecksumValidation const validation = Omf::ChecksumValidation::WarnCallback,
            QString* const               outError    = nullptr
        );

        // Writes a single OmfModule as a standalone .obj file.
        static bool ExtractModuleToFile(
            Omf::OmfModule const&     module,
            QString const&            destPath,
            Omf::ChecksumPolicy const checksumPolicy = Omf::ChecksumPolicy::PreserveOriginal,
            QString* const            outError       = nullptr
        );

        // Explodes all modules in document into outputDir using sanitized, collision-free .obj names.
        static bool ExplodeArchiveToDirectory(
            OmfDocument const&          document,
            QString const&              outputDir,
            bool const                  preserveCase    = false,
            std::vector<QString>* const outWrittenPaths = nullptr,
            QString* const              outError        = nullptr
        );

    };

} // namespace OmfExplorer

