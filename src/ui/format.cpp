#include "ui/format.h"

#include <wx/filename.h>
#include <wx/intl.h>
#include <wx/translation.h>

#include <string>

#ifdef __WXMAC__
namespace {

bool IsAppleMetadataName(const std::string& name) {
    return name == ".DS_Store" || name.starts_with("._");
}

}
#endif

wxString FormatSize(int64_t bytes) {
    return wxFileName::GetHumanReadableSize(wxULongLong(bytes), "0 B", 2,
                                            wxSIZE_CONV_TRADITIONAL);
}

wxString FormatCount(int64_t value) {
    const wxString digits = wxString::Format("%lld", static_cast<long long>(value));
    const char* separator = wxLocale::GetInfo(wxLOCALE_THOUSANDS_SEP);
    if (!separator || !*separator) return digits;
    const wxString group = wxString::FromUTF8(separator);
    wxString result;
    const int length = static_cast<int>(digits.length());
    for (int i = 0; i < length; ++i) {
        if (i > 0 && (length - i) % 3 == 0) result += group;
        result += digits[i];
    }
    return result;
}

wxString FormatTreeLabel(const ScanNode& node) {
    return wxString::Format("%s  -  %s", wxString::FromUTF8(node.name),
                            FormatSize(node.disk_size));
}

wxString NodeTypeLabel(const ScanNode& node) {
#ifdef __WXMAC__
    if (node.type == NodeType::File && IsAppleMetadataName(node.name))
        return _("macOS metadata");
#endif
    switch (node.type) {
        case NodeType::Directory:
            return _("Folder");
        case NodeType::File:
            return _("File");
        case NodeType::Symlink:
            return _("Symbolic link");
        case NodeType::Hardlink:
            return _("Hard link");
    }
    return _("Unknown");
}
