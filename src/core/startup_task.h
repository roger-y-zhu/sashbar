#pragma once
#include <string>
#include <string_view>

std::wstring startupTaskXml(std::wstring_view user, std::wstring_view executable, std::wstring_view configFile);
