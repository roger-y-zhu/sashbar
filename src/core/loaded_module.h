#pragma once
#include <windows.h>

#include <filesystem>
#include <optional>

struct ModuleStamp {
    DWORD time = 0;
    DWORD size = 0;
    bool operator==(const ModuleStamp&) const = default;
};

std::optional<ModuleStamp> fileStamp(const std::filesystem::path& file);
bool hasOtherCopy(DWORD processId, const std::filesystem::path& myFile, ModuleStamp mine);
