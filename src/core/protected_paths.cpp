#include "core/protected_paths.h"

#include <cctype>
#include <initializer_list>
#include <string>
#include <vector>

#if defined(__WXMSW__)
#include <wx/string.h>
#include <wx/utils.h>
#endif

namespace {

std::string NormalizePath(std::string path) {
#if defined(__WXMSW__)
    std::string result;
    result.reserve(path.size());
    for (char c : path) {
        if (c == '/') c = '\\';
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if (c == '\\' && !result.empty() && result.back() == '\\') continue;
        result += c;
    }
    if (result.size() == 2 && result[1] == ':') result += '\\';
    return result;
#else
#if defined(__WXMAC__)
    for (char& c : path)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
#endif
    std::string result;
    result.reserve(path.size());
    for (char c : path) {
        if (c == '/' && !result.empty() && result.back() == '/') continue;
        result += c;
    }
    while (result.size() > 1 && result.back() == '/') result.pop_back();
    return result;
#endif
}

bool IsSameOrInside(const std::string& path, const std::string& root) {
    if (path == root) return true;
    if (root.empty()) return false;
#if defined(__WXMSW__)
    if (root.back() == '\\')
        return path.size() > root.size() && path.compare(0, root.size(), root) == 0;
    return path.size() > root.size() &&
           path.compare(0, root.size(), root) == 0 &&
           path[root.size()] == '\\';
#else
    if (root == "/") return false;
    return path.size() > root.size() &&
           path.compare(0, root.size(), root) == 0 &&
           path[root.size()] == '/';
#endif
}

const std::vector<std::string>& GetProtectedRoots() {
    static const std::vector<std::string> roots = [] {
        std::vector<std::string> result;
#if defined(__WXMSW__)
        const auto add = [&result](const wxString& path) {
            if (!path.empty())
                result.push_back(NormalizePath(std::string(path.ToUTF8())));
        };
        for (const char* name : {"SystemRoot", "ProgramFiles", "ProgramFiles(x86)",
                                 "ProgramData"}) {
            wxString value;
            if (wxGetEnv(name, &value)) add(value);
        }
        wxString systemDrive;
        if (wxGetEnv("SystemDrive", &systemDrive)) {
            for (const char* subdir : {"\\$Recycle.Bin", "\\System Volume Information",
                                       "\\Recovery", "\\Boot",
                                       "\\Documents and Settings"})
                add(systemDrive + subdir);
        }
        for (const char* path :
             {"C:\\Windows", "C:\\Program Files", "C:\\Program Files (x86)",
              "C:\\ProgramData", "C:\\$Recycle.Bin",
              "C:\\System Volume Information", "C:\\Recovery", "C:\\Boot",
              "C:\\Documents and Settings", "C:\\Config.Msi", "C:\\MSOCache",
              "C:\\PerfLogs"})
            add(path);
#elif defined(__WXMAC__)
        for (const char* path :
             {"/System", "/Library", "/Applications", "/bin", "/sbin", "/usr",
              "/etc", "/var", "/private/etc", "/private/var", "/dev", "/cores"})
            result.push_back(NormalizePath(path));
#else
        for (const char* path :
             {"/bin", "/boot", "/dev", "/etc", "/lib", "/lib32", "/lib64",
              "/libx32", "/proc", "/root", "/run", "/sbin", "/sys", "/usr",
              "/var"})
            result.push_back(NormalizePath(path));
#endif
        return result;
    }();
    return roots;
}

bool IsFileSystemRoot(const std::string& path) {
#if defined(__WXMSW__)
    return path.size() == 3 && std::isalpha(static_cast<unsigned char>(path[0])) &&
           path[1] == ':' && path[2] == '\\';
#else
    return path == "/";
#endif
}

}

bool IsProtectedSystemPath(const std::string& utf8Path) {
    if (utf8Path.empty()) return false;
    const std::string path = NormalizePath(utf8Path);
    if (IsFileSystemRoot(path)) return true;
    for (const std::string& root : GetProtectedRoots()) {
        if (IsSameOrInside(path, root)) return true;
    }
    return false;
}
