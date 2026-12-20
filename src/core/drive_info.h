#pragma once

#include <wx/string.h>
#include <vector>

struct DriveInfo {
    wxString path;
    wxString name;
};

class DriveEnumerator {
public:
    static std::vector<DriveInfo> GetAvailableDrives();
    static wxString GetDefaultBrowsePath();
};
