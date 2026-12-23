#pragma once
#include <filesystem>

std::filesystem::path executablePath();

void startWithWindows(const std::filesystem::path& configFile);
void stopStartingWithWindows();
bool startsWithWindows();
