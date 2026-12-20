#pragma once

#include <wx/string.h>

#include <cctype>
#include <filesystem>
#include <string>

namespace pathutil {

inline std::string ToUtf8(const std::filesystem::path& path) {
#ifdef __WXMSW__
    const std::u8string text = path.u8string();
    return std::string(reinterpret_cast<const char*>(text.data()), text.size());
#else
    return path.native();
#endif
}

inline std::filesystem::path ToFsPath(const wxString& path) {
#ifdef __WXMSW__
    return std::filesystem::path(path.ToStdWstring());
#else
    return std::filesystem::path(std::string(path.ToUTF8()));
#endif
}

inline wxString ToWxString(const std::filesystem::path& path) {
    return wxString::FromUTF8(ToUtf8(path));
}

inline bool IsPermissionError(const std::error_code& error) {
    return error == std::errc::permission_denied ||
           error == std::errc::operation_not_permitted;
}

inline bool IsPathInside(const std::string& path, const std::string& container) {
    if (path.size() <= container.size()) return false;
    if (path.compare(0, container.size(), container) != 0) return false;
    if (container == "/") return true;
    return path[container.size()] == '/';
}

inline bool IsPathInsideOrEqual(const std::string& path,
                                const std::string& container) {
    return path == container || IsPathInside(path, container);
}

inline std::string BaseDiskName(const std::string& device) {
    std::string name = device;
    const size_t slash = name.rfind('/');
    if (slash != std::string::npos) name = name.substr(slash + 1);
    if (name.compare(0, 4, "disk") == 0) {
        size_t i = 4;
        while (i < name.size() &&
               std::isdigit(static_cast<unsigned char>(name[i])))
            ++i;
        return name.substr(0, i);
    }
    return name;
}

inline std::string UnescapeMountPath(const std::string& text) {
    std::string result;
    result.reserve(text.size());
    for (size_t i = 0; i < text.size(); ++i) {
        if (text[i] == '\\' && i + 3 < text.size() &&
            text[i + 1] >= '0' && text[i + 1] <= '7' &&
            text[i + 2] >= '0' && text[i + 2] <= '7' &&
            text[i + 3] >= '0' && text[i + 3] <= '7') {
            const int value = (text[i + 1] - '0') * 64 +
                              (text[i + 2] - '0') * 8 + (text[i + 3] - '0');
            result += static_cast<char>(value);
            i += 3;
            continue;
        }
        result += text[i];
    }
    return result;
}

}
