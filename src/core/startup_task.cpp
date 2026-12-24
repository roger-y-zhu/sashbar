#include "core/startup_task.h"

namespace {

std::wstring xmlText(std::wstring_view text) {
    std::wstring result;
    for (const wchar_t c : text) {
        if (c == L'&') result += L"&amp;";
        else if (c == L'<') result += L"&lt;";
        else if (c == L'>') result += L"&gt;";
        else result += c;
    }
    return result;
}

}

std::wstring startupTaskXml(std::wstring_view user, std::wstring_view executable, std::wstring_view configFile) {
    return LR"(<Task version="1.2" xmlns="http://schemas.microsoft.com/windows/2004/02/mit/task"><Triggers><LogonTrigger><UserId>)" +
        xmlText(user) + LR"(</UserId></LogonTrigger></Triggers><Principals><Principal id="user"><UserId>)" + xmlText(user) +
        LR"(</UserId><LogonType>InteractiveToken</LogonType><RunLevel>LeastPrivilege</RunLevel></Principal></Principals>)"
        LR"(<Settings><DisallowStartIfOnBatteries>false</DisallowStartIfOnBatteries><StopIfGoingOnBatteries>false</StopIfGoingOnBatteries>)"
        LR"(<ExecutionTimeLimit>PT0S</ExecutionTimeLimit><Priority>5</Priority></Settings>)"
        LR"(<Actions Context="user"><Exec><Command>)" + xmlText(executable) +
        LR"(</Command><Arguments>attach ")" + xmlText(configFile) +
        LR"("</Arguments></Exec></Actions></Task>)";
}
