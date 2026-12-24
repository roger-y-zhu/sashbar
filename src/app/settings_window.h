#pragma once
#include <windows.h>

#include <filesystem>
#include <functional>

#include "core/config.h"

inline constexpr wchar_t kAppClass[] = L"Sashbar.App";

void showSettings(const Config& config, const std::filesystem::path& configFile, const wchar_t* status,
                  std::function<void(const Config&)> saved);
void showStatus(const wchar_t* status);
void offerExplorerRestart(bool offer);
void refreshSettings();
void discardSettings();
bool settingsOpen();
bool isSettingsMessage(MSG& message);
