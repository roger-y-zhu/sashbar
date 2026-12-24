#pragma once
#include <windows.h>

#include <vector>

struct RegistryOverride {
    ULONG_PTR callersRbx;
    DWORD data;
};

bool overrideRegistryReads(const wchar_t* value, int callerDepth, std::vector<RegistryOverride> overrides);
