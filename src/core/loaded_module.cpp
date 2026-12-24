#include "core/loaded_module.h"

#include <tlhelp32.h>
#include <winrt/base.h>

#include <cstring>
#include <span>

namespace {

constexpr size_t kHeaderBytes = 4096;

std::optional<ModuleStamp> stampFrom(std::span<const BYTE> headers) {
    IMAGE_DOS_HEADER dos;
    IMAGE_NT_HEADERS nt;
    if (headers.size() < sizeof(nt)) return std::nullopt;
    std::memcpy(&dos, headers.data(), sizeof(dos));
    if (dos.e_magic != IMAGE_DOS_SIGNATURE || dos.e_lfanew < 0 ||
        static_cast<size_t>(dos.e_lfanew) > headers.size() - sizeof(nt)) {
        return std::nullopt;
    }
    std::memcpy(&nt, headers.data() + dos.e_lfanew, sizeof(nt));
    if (nt.Signature != IMAGE_NT_SIGNATURE) return std::nullopt;
    return ModuleStamp{nt.FileHeader.TimeDateStamp, nt.OptionalHeader.SizeOfImage};
}

winrt::file_handle moduleSnapshot(DWORD processId) {
    for (int attempt = 0; attempt < 10; ++attempt) {
        const HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, processId);
        if (snapshot != INVALID_HANDLE_VALUE) return winrt::file_handle{snapshot};
        if (GetLastError() != ERROR_BAD_LENGTH) break;
    }
    return {};
}

}

std::optional<ModuleStamp> fileStamp(const std::filesystem::path& file) {
    const HMODULE module = LoadLibraryExW(file.c_str(), nullptr, LOAD_LIBRARY_AS_IMAGE_RESOURCE);
    if (!module) return std::nullopt;
    const auto* base = reinterpret_cast<const BYTE*>(reinterpret_cast<ULONG_PTR>(module) & ~ULONG_PTR{0xFFFF});
    const auto stamp = stampFrom({base, kHeaderBytes});
    FreeLibrary(module);
    return stamp;
}

bool hasOtherCopy(DWORD processId, const std::filesystem::path& myFile, ModuleStamp mine) {
    const std::wstring moduleName = myFile.filename().wstring();
    const auto snapshot = moduleSnapshot(processId);
    if (!snapshot) return false;
    MODULEENTRY32W entry{sizeof(entry)};
    for (BOOL found = Module32FirstW(snapshot.get(), &entry); found; found = Module32NextW(snapshot.get(), &entry)) {
        if (_wcsicmp(entry.szModule, moduleName.c_str()) != 0) continue;
        std::error_code error;
        const bool wholePath = wcslen(entry.szExePath) < MAX_PATH - 1;
        if (wholePath && !std::filesystem::equivalent(entry.szExePath, myFile, error)) return true;
        BYTE headers[kHeaderBytes];
        SIZE_T read = 0;
        if (!Toolhelp32ReadProcessMemory(processId, entry.modBaseAddr, headers, sizeof(headers), &read)) continue;
        const auto theirs = stampFrom({headers, read});
        if (theirs && *theirs != mine) return true;
    }
    return false;
}
