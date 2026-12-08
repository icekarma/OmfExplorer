#pragma once

#include "core/OmfDocument.h"
#include "core/OmfTypes.h"
#include "core/RecordSchema.h"

#include <cstddef>
#include <cstdint>

#include <vector>

#include <QString>
#include <QStringList>

namespace OmfExplorer {

    //=========================================================================
    // X86Disassembler - Zydis 16/32-bit x86 disassembler with OMF annotations
    //=========================================================================

    enum class DisasmBitMode:
        std::uint8_t
    {
        Auto,
        Mode16,
        Mode32
    };

    enum class DisasmSyntax:
        std::uint8_t
    {
        Intel,
        Masm
    };

    struct DisasmOptions {
        DisasmBitMode   bitMode         { DisasmBitMode::Auto };
        DisasmSyntax    syntax          { DisasmSyntax::Intel };
        bool            wholeSegment    { false               };
        DisplaySettings displaySettings {                     };
    };

    struct DisasmInstruction {
        std::uint32_t                  segmentOffset      {       };
        std::size_t                    recordByteOffset   {       };
        std::uint8_t                   length             {       };
        bool                           isValidInstruction { true  };
        std::vector<std::byte>         bytes;
        QString                        text;
        QStringList                    labels;
        std::vector<std::uint16_t>     lineNumbers;
        std::vector<AttachedFixupSpan> fixups;
        RecordLocation                 sourceDataLocation {       };
    };

    struct DisasmResult {
        bool                           resolved32Bit { false };
        QString                        headerSummary;
        std::uint32_t                  baseOffset    {       };
        std::size_t                    totalBytes    {       };
        std::vector<DisasmInstruction> instructions;
    };

    class X86Disassembler final {

    public:

        static bool CanDisassembleRecord( Omf::OmfRecord const* const record ) noexcept;

        static DisasmResult Disassemble(
            OmfDocument const&    document,
            RecordLocation const& location,
            DisasmOptions const&  options
        );

        static QString FormatAsText(
            DisasmResult const& result,
            bool const          showLabels = true,
            bool const          showLines  = true
        );

    };

} // namespace OmfExplorer

