#include <wx/init.h>
#include <wx/string.h>
#include <wx/utils.h>

#include <atomic>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>

#include "core/disk_scanner.h"
#include "core/path_utils.h"
#include "core/protected_paths.h"

namespace {

bool FileExists(const std::string& path) {
    std::error_code error;
    return std::filesystem::exists(path, error);
}

std::string SingleLine(std::string text) {
    for (char& c : text) {
        if (c == '\n' || c == '\r') c = ' ';
    }
    return text;
}

void WriteProgress(const std::string& path, const ScanProgress& progress) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) return;
    out << "P " << static_cast<int>(progress.phase) << ' '
        << progress.totals.files << ' ' << progress.totals.directories << ' '
        << progress.totals.disk_bytes << ' ' << SingleLine(progress.current_path)
        << '\n';
}

void WriteResult(const std::string& path, const ScanResult& result) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) return;
    out << "R " << (result.success ? 1 : 0) << ' '
        << (result.cancelled ? 1 : 0) << ' '
        << result.totals.files << ' ' << result.totals.directories << ' '
        << result.totals.disk_bytes << '\n';
    if (!result.error_message.empty())
        out << "E " << SingleLine(result.error_message) << '\n';
}

int RunScan(const wxString& rootPath, const wxString& databasePath,
            const std::string& progressPath, const std::string& cancelPath) {
    if (FileExists(cancelPath)) {
        ScanResult result;
        result.cancelled = true;
        WriteResult(progressPath, result);
        return 0;
    }

    DiskScanner scanner;
    std::atomic<bool> finished{false};
    ScanResult result;
    scanner.SetProgressCallback([&](const ScanProgress& progress) {
        if (FileExists(cancelPath)) scanner.Cancel();
        WriteProgress(progressPath, progress);
    });
    scanner.SetFinishedCallback([&](const ScanResult& value) {
        result = value;
        finished = true;
    });
    scanner.Start(rootPath, databasePath);
    while (!finished) wxMilliSleep(20);
    WriteResult(progressPath, result);
    return result.success ? 0 : 1;
}

int RunDelete(const wxString& path, const std::string& resultPath) {
    std::error_code error;
    if (IsProtectedSystemPath(std::string(path.ToUTF8()))) {
        std::ofstream out(resultPath, std::ios::binary | std::ios::trunc);
        if (out) out << "E Protected system path.\n";
        return 1;
    }
    std::filesystem::remove_all(pathutil::ToFsPath(path), error);
    std::ofstream out(resultPath, std::ios::binary | std::ios::trunc);
    if (error) {
        if (out)
            out << (pathutil::IsPermissionError(error) ? "P " : "E ")
                << SingleLine(error.message()) << '\n';
        return 1;
    }
    if (out) out << "OK\n";
    return 0;
}

}

int main(int argc, char** argv) {
    wxInitializer initializer;
    if (!initializer.IsOk()) return 1;
    if (argc < 2) {
        std::fprintf(stderr,
                     "usage: %s scan <root> <database> <progress> <cancel>\n"
                     "       %s delete <path> <result>\n",
                     argv[0], argv[0]);
        return 1;
    }
    const std::string command = argv[1];
    if (command == "scan") {
        if (argc != 6) return 1;
        return RunScan(wxString::FromUTF8(argv[2]), wxString::FromUTF8(argv[3]),
                       argv[4], argv[5]);
    }
    if (command == "delete") {
        if (argc != 4) return 1;
        return RunDelete(wxString::FromUTF8(argv[2]), argv[3]);
    }
    std::fprintf(stderr, "unknown command: %s\n", command.c_str());
    return 1;
}
