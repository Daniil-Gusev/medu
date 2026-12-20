#include "core/elevated_helper.h"

#include <wx/filename.h>
#include <wx/stdpaths.h>
#include <wx/utils.h>

#include <cstdio>
#include <string>
#include <vector>

#if defined(__WXMSW__) || defined(__WXMAC__)
#include <wx/app.h>
#include <wx/process.h>
#include <thread>
#endif

#if defined(__WXMSW__)
#include <wx/msw/wrapwin.h>
#include <shellapi.h>
#endif

#if defined(__WXMAC__)
#include <Security/Security.h>

#include <atomic>
#endif

namespace elevated_helper {

wxString ExecutablePath() {
    const wxFileName executable(wxStandardPaths::Get().GetExecutablePath());
#ifdef __WXMSW__
    return executable.GetPathWithSep() + "medu-helper.exe";
#else
    return executable.GetPathWithSep() + "medu-helper";
#endif
}

#if defined(__WXMSW__)

namespace {

std::wstring QuoteWindowsArgument(const std::wstring& argument) {
    std::wstring result = L"\"";
    size_t backslashes = 0;
    for (wchar_t c : argument) {
        if (c == L'\\') {
            ++backslashes;
            continue;
        }
        if (c == L'"') {
            result.append(backslashes * 2 + 1, L'\\');
            result += L'"';
            backslashes = 0;
            continue;
        }
        result.append(backslashes, L'\\');
        backslashes = 0;
        result += c;
    }
    result.append(backslashes * 2, L'\\');
    result += L'"';
    return result;
}

std::wstring BuildWindowsArguments(const std::vector<wxString>& arguments) {
    std::wstring result;
    for (const wxString& argument : arguments) {
        if (!result.empty()) result += L' ';
        result += QuoteWindowsArgument(argument.ToStdWstring());
    }
    return result;
}

}

long Run(const std::vector<wxString>& arguments, wxProcess* process,
         const wxString& prompt) {
    (void)prompt;
    const std::wstring helperPath = ExecutablePath().ToStdWstring();
    const std::wstring parameters = BuildWindowsArguments(arguments);
    SHELLEXECUTEINFOW info{};
    info.cbSize = sizeof(info);
    info.fMask = SEE_MASK_NOCLOSEPROCESS;
    info.lpVerb = L"runas";
    info.lpFile = helperPath.c_str();
    info.lpParameters = parameters.c_str();
    info.nShow = SW_HIDE;
    if (!ShellExecuteExW(&info) || !info.hProcess) return 0;
    const DWORD pid = GetProcessId(info.hProcess);
    if (pid == 0) {
        CloseHandle(info.hProcess);
        return 0;
    }
    HANDLE processHandle = info.hProcess;
    std::thread([process, processHandle, pid]() {
        WaitForSingleObject(processHandle, INFINITE);
        DWORD exitCode = 0;
        GetExitCodeProcess(processHandle, &exitCode);
        CloseHandle(processHandle);
        if (!process) return;
        wxTheApp->CallAfter([process, pid, exitCode]() {
            process->OnTerminate(static_cast<int>(pid),
                                 static_cast<int>(exitCode));
        });
    }).detach();
    return static_cast<long>(pid);
}

#elif defined(__WXMAC__)

namespace {

std::atomic<long> nextPid{0x40000000};

struct MacAuthorizationRequest {
    std::vector<std::string> utf8Args;
    std::vector<char*> argv;
    std::string helperPath;
    std::string promptUtf8;
    AuthorizationItem promptItem{};
    AuthorizationEnvironment environment{};
    AuthorizationItem rightItem{};
    AuthorizationRights rights{};
    AuthorizationRef authorization = nullptr;
    wxProcess* process = nullptr;
    long id = 0;
};

void SignalProcessEnded(wxProcess* process, long id, int exitCode) {
    if (!process) return;
    wxTheApp->CallAfter([process, id, exitCode]() {
        process->OnTerminate(static_cast<int>(id), exitCode);
    });
}

}

long Run(const std::vector<wxString>& arguments, wxProcess* process,
         const wxString& prompt) {
    auto* request = new MacAuthorizationRequest;
    request->process = process;
    request->id = nextPid.fetch_add(1);
    request->helperPath = std::string(ExecutablePath().ToUTF8());
    request->promptUtf8 = std::string(prompt.ToUTF8());

    request->utf8Args.reserve(arguments.size());
    for (const wxString& argument : arguments)
        request->utf8Args.emplace_back(std::string(argument.ToUTF8()));
    request->argv.reserve(request->utf8Args.size() + 1);
    for (std::string& argument : request->utf8Args)
        request->argv.push_back(argument.data());
    request->argv.push_back(nullptr);

    if (AuthorizationCreate(nullptr, kAuthorizationEmptyEnvironment,
                            kAuthorizationFlagDefaults,
                            &request->authorization) != errAuthorizationSuccess) {
        delete request;
        return 0;
    }

    if (!request->promptUtf8.empty()) {
        request->promptItem.name = kAuthorizationEnvironmentPrompt;
        request->promptItem.valueLength = request->promptUtf8.size();
        request->promptItem.value = request->promptUtf8.data();
        request->environment.count = 1;
        request->environment.items = &request->promptItem;
    }
    request->rightItem.name = kAuthorizationRightExecute;
    request->rightItem.valueLength = request->helperPath.size();
    request->rightItem.value = request->helperPath.data();
    request->rights.count = 1;
    request->rights.items = &request->rightItem;

    const long id = request->id;
    AuthorizationCopyRightsAsync(
        request->authorization, &request->rights,
        request->environment.count ? &request->environment : nullptr,
        kAuthorizationFlagDefaults | kAuthorizationFlagInteractionAllowed |
            kAuthorizationFlagExtendRights | kAuthorizationFlagPreAuthorize,
        ^(OSStatus status, AuthorizationRights* authorizedRights) {
            if (authorizedRights) AuthorizationFreeItemSet(authorizedRights);
            if (status == errAuthorizationSuccess) {
                FILE* pipe = nullptr;
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
                const OSStatus execStatus = AuthorizationExecuteWithPrivileges(
                    request->authorization, request->helperPath.c_str(),
                    kAuthorizationFlagDefaults, request->argv.data(), &pipe);
#pragma clang diagnostic pop
                if (execStatus == errAuthorizationSuccess && pipe) {
                    AuthorizationFree(request->authorization,
                                      kAuthorizationFlagDestroyRights);
                    request->authorization = nullptr;
                    wxProcess* process = request->process;
                    const long requestId = request->id;
                    std::thread([process, pipe, requestId]() {
                        char buffer[4096];
                        while (fread(buffer, 1, sizeof(buffer), pipe) > 0) {}
                        fclose(pipe);
                        SignalProcessEnded(process, requestId, 1);
                    }).detach();
                    delete request;
                    return;
                }
                if (pipe) fclose(pipe);
            }
            if (request->authorization)
                AuthorizationFree(request->authorization,
                                  kAuthorizationFlagDestroyRights);
            SignalProcessEnded(
                request->process, request->id,
                status == errAuthorizationCanceled
                    ? AuthorizationCancelledExitCode
                    : 1);
            delete request;
        });
    return id;
}

#else

long Run(const std::vector<wxString>& arguments, wxProcess* process,
         const wxString& prompt) {
    (void)prompt;
    std::vector<wxString> args = {"pkexec", ExecutablePath()};
    args.insert(args.end(), arguments.begin(), arguments.end());

    std::vector<std::string> utf8Args;
    utf8Args.reserve(args.size());
    for (const wxString& arg : args)
        utf8Args.emplace_back(std::string(arg.ToUTF8()));
    std::vector<const char*> argv;
    argv.reserve(utf8Args.size() + 1);
    for (const std::string& arg : utf8Args) argv.push_back(arg.c_str());
    argv.push_back(nullptr);
    return wxExecute(argv.data(), wxEXEC_ASYNC, process);
}
#endif

}

