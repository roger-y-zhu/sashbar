#include "core/module_identity.h"

#include <array>
#include <cstring>
#include <format>

namespace {

constexpr ULONG_PTR kResourceHandleBits = 0xFFFF;
constexpr DWORD kRsdsSignature = 0x53445352;

constexpr std::array<std::string_view, 1> kTestedTaskbars{"786A3A161D8FA48D74B7D7EE48508A9D1"};
}

std::string moduleIdentity(HMODULE module) {
    const auto* base = reinterpret_cast<const BYTE*>(reinterpret_cast<ULONG_PTR>(module) & ~kResourceHandleBits);
    if (!base) return {};
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return {};
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE || nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR_MAGIC) return {};

    const auto& directory = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_DEBUG];
    const auto* entries = reinterpret_cast<const IMAGE_DEBUG_DIRECTORY*>(base + directory.VirtualAddress);
    for (DWORD i = 0; i < directory.Size / sizeof(IMAGE_DEBUG_DIRECTORY); ++i) {
        struct CodeView {
            DWORD signature;
            GUID guid;
            DWORD age;
        } codeView;
        if (entries[i].Type != IMAGE_DEBUG_TYPE_CODEVIEW || entries[i].AddressOfRawData == 0 ||
            entries[i].SizeOfData < sizeof(codeView)) {
            continue;
        }
        std::memcpy(&codeView, base + entries[i].AddressOfRawData, sizeof(codeView));
        if (codeView.signature != kRsdsSignature) continue;
        const GUID& g = codeView.guid;
        std::string identity = std::format("{:08X}{:04X}{:04X}", g.Data1, g.Data2, g.Data3);
        for (const unsigned char byte : g.Data4) identity += std::format("{:02X}", byte);
        return identity + std::format("{:X}", codeView.age);
    }
    return {};
}

bool isSupportedTaskbar(std::string_view identity) {
    if (identity.empty()) return false;
    for (const auto supported : kTestedTaskbars) {
        if (identity == supported) return true;
    }
    return false;
}
