#include "app/startup.h"

#define SECURITY_WIN32
#include <windows.h>
#include <comdef.h>
#include <security.h>
#include <taskschd.h>
#include <winrt/base.h>

#include <string>

#include "core/config.h"

namespace {

std::wstring currentUser() {
    std::wstring name(512, L'\0');
    ULONG size = static_cast<ULONG>(name.size());
    if (!GetUserNameExW(NameSamCompatible, name.data(), &size)) winrt::throw_last_error();
    name.resize(size);
    return name;
}

_bstr_t startupTaskName(const std::wstring& user) {
    return (L"Sashbar " + user.substr(user.find(L'\\') + 1)).c_str();
}

winrt::com_ptr<ITaskFolder> taskFolder() {
    const auto service = winrt::create_instance<ITaskService>(__uuidof(TaskScheduler));
    winrt::check_hresult(service->Connect(_variant_t(), _variant_t(), _variant_t(), _variant_t()));
    winrt::com_ptr<ITaskFolder> folder;
    winrt::check_hresult(service->GetFolder(_bstr_t(L"\\"), folder.put()));
    return folder;
}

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

std::filesystem::path executablePath() {
    std::wstring path(32768, L'\0');
    path.resize(GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size())));
    return path;
}

void startWithWindows(const std::filesystem::path& configFile) {
    loadConfig(configFile);
    const std::wstring user = currentUser();
    const std::wstring xml =
        LR"(<Task version="1.2" xmlns="http://schemas.microsoft.com/windows/2004/02/mit/task"><Triggers><LogonTrigger><UserId>)" +
        xmlText(user) + LR"(</UserId></LogonTrigger></Triggers><Principals><Principal id="user"><UserId>)" + xmlText(user) +
        LR"(</UserId><LogonType>InteractiveToken</LogonType><RunLevel>LeastPrivilege</RunLevel></Principal></Principals>)"
        LR"(<Settings><DisallowStartIfOnBatteries>false</DisallowStartIfOnBatteries><StopIfGoingOnBatteries>false</StopIfGoingOnBatteries>)"
        LR"(<ExecutionTimeLimit>PT0S</ExecutionTimeLimit><Priority>5</Priority></Settings>)"
        LR"(<Actions Context="user"><Exec><Command>)" + xmlText(executablePath().wstring()) +
        LR"(</Command><Arguments>attach ")" + xmlText(std::filesystem::absolute(configFile).wstring()) +
        LR"("</Arguments></Exec></Actions></Task>)";
    winrt::com_ptr<IRegisteredTask> task;
    winrt::check_hresult(taskFolder()->RegisterTask(startupTaskName(user), _bstr_t(xml.c_str()), TASK_CREATE_OR_UPDATE,
                                                    _variant_t(), _variant_t(), TASK_LOGON_INTERACTIVE_TOKEN,
                                                    _variant_t(), task.put()));
}

void stopStartingWithWindows() {
    const HRESULT result = taskFolder()->DeleteTask(startupTaskName(currentUser()), 0);
    if (result != HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND)) winrt::check_hresult(result);
}

bool startsWithWindows() {
    winrt::com_ptr<IRegisteredTask> task;
    return SUCCEEDED(taskFolder()->GetTask(startupTaskName(currentUser()), task.put()));
}
