#include "core/drive_info.h"

#include <wx/filename.h>
#include <wx/translation.h>

#include <algorithm>
#include <filesystem>
#include <map>
#include <string>
#include <unordered_set>

#include "core/path_utils.h"

#ifdef __WXMSW__
#include <windows.h>
#elif defined(__WXMAC__)
#include <sys/mount.h>

#include <CoreFoundation/CoreFoundation.h>

#include <cstring>
#else
#include <mntent.h>
#endif

namespace fs = std::filesystem;

#ifdef __WXMSW__

std::vector<DriveInfo> DriveEnumerator::GetAvailableDrives() {
    std::vector<DriveInfo> drives;
    DWORD driveMask = GetLogicalDrives();
    for (int i = 0; i < 26; ++i) {
        if (driveMask & (1 << i)) {
            wxString drivePath = wxString::Format("%c:\\", 'A' + i);
            DriveInfo info;
            info.path = drivePath;
            info.name = drivePath;
            wchar_t volumeName[MAX_PATH];
            if (GetVolumeInformationW(drivePath.wc_str(), volumeName, MAX_PATH,
                                      nullptr, nullptr, nullptr, nullptr, 0)) {
                if (volumeName[0] != L'\0') {
                    info.name = wxString::Format("%s (%s)", drivePath, wxString(volumeName));
                }
            }
            drives.push_back(info);
        }
    }
    return drives;
}

wxString DriveEnumerator::GetDefaultBrowsePath() {
    return wxFileName::GetHomeDir();
}

#elif defined(__WXMAC__)

namespace {

wxString CFStringToWxString(CFStringRef cfString) {
    if (!cfString) return wxString();
    const CFIndex length = CFStringGetLength(cfString);
    const CFIndex maxSize =
        CFStringGetMaximumSizeForEncoding(length, kCFStringEncodingUTF8) + 1;
    std::string buffer(static_cast<size_t>(maxSize), '\0');
    if (!CFStringGetCString(cfString, buffer.data(), maxSize, kCFStringEncodingUTF8))
        return wxString();
    buffer.resize(std::strlen(buffer.data()));
    return wxString::FromUTF8(buffer);
}

wxString VolumeDisplayName(const fs::path& mountPoint) {
    const std::string utf8 = pathutil::ToUtf8(mountPoint);
    CFURLRef url = CFURLCreateFromFileSystemRepresentation(
        kCFAllocatorDefault, reinterpret_cast<const UInt8*>(utf8.data()),
        utf8.size(), true);
    if (!url) return wxString();
    CFStringRef volumeName = nullptr;
    wxString result;
    if (CFURLCopyResourcePropertyForKey(url, kCFURLVolumeNameKey, &volumeName,
                                        nullptr) &&
        volumeName) {
        result = CFStringToWxString(volumeName);
        CFRelease(volumeName);
    }
    CFRelease(url);
    return result;
}

bool IsSystemPlumbingMount(const struct statfs& mount) {
    const std::string fsType = mount.f_fstypename;
    if (fsType == "devfs" || fsType == "autofs" || fsType == "fdesc") return true;
    if (!(mount.f_flags & MNT_LOCAL)) return true;
    const std::string mountPoint = mount.f_mntonname;
    if (pathutil::IsPathInside(mountPoint, "/System/Volumes")) return true;
    if ((mount.f_flags & MNT_DONTBROWSE) &&
        pathutil::IsPathInside(mountPoint, "/Volumes"))
        return true;
    return false;
}

}

std::vector<DriveInfo> DriveEnumerator::GetAvailableDrives() {
    std::vector<DriveInfo> drives;
    struct statfs* mounts = nullptr;
    const int count = getmntinfo(&mounts, MNT_NOWAIT);
    if (count <= 0 || !mounts) {
        drives.push_back({"/", "/"});
        return drives;
    }
    std::map<std::string, std::string> diskToPath;
    for (int i = 0; i < count; ++i) {
        const struct statfs& mount = mounts[i];
        if (IsSystemPlumbingMount(mount)) continue;
        const std::string mountPoint = mount.f_mntonname;
        const std::string baseDisk = pathutil::BaseDiskName(mount.f_mntfromname);
        auto it = diskToPath.find(baseDisk);
        if (it == diskToPath.end())
            diskToPath[baseDisk] = mountPoint;
        else if (mountPoint == "/")
            it->second = mountPoint;
    }
    std::vector<DriveInfo> bootDrives;
    std::vector<DriveInfo> otherDrives;
    for (const auto& [baseDisk, mountPoint] : diskToPath) {
        DriveInfo info;
        info.path = mountPoint;
        info.name = VolumeDisplayName(fs::path(mountPoint));
        if (info.name.IsEmpty()) {
            info.name = mountPoint == "/"
                            ? wxString("/")
                            : pathutil::ToWxString(fs::path(mountPoint).filename());
        }
        if (mountPoint == "/")
            bootDrives.push_back(info);
        else
            otherDrives.push_back(info);
    }
    std::sort(otherDrives.begin(), otherDrives.end(),
              [](const DriveInfo& a, const DriveInfo& b) {
                  return a.name.CmpNoCase(b.name) < 0;
              });
    drives.insert(drives.end(), bootDrives.begin(), bootDrives.end());
    drives.insert(drives.end(), otherDrives.begin(), otherDrives.end());
    return drives;
}

wxString DriveEnumerator::GetDefaultBrowsePath() {
    return wxFileName::DirExists("/Volumes") ? "/Volumes" : wxFileName::GetHomeDir();
}

#else

namespace {

bool IsDriveMountLocation(const std::string& mountPoint) {
    return pathutil::IsPathInside(mountPoint, "/media") ||
           pathutil::IsPathInside(mountPoint, "/run/media") ||
           pathutil::IsPathInside(mountPoint, "/mnt");
}

}

std::vector<DriveInfo> DriveEnumerator::GetAvailableDrives() {
    std::vector<DriveInfo> drives;
    drives.push_back({"/", "/"});
    wxString homeDir = wxFileName::GetHomeDir();
    if (!homeDir.IsEmpty()) {
        drives.push_back({homeDir, _("Home")});
    }
    std::unordered_set<std::string> seen;
    FILE* mounts = setmntent("/proc/mounts", "r");
    if (mounts) {
        struct mntent* entry = nullptr;
        while ((entry = getmntent(mounts)) != nullptr) {
            const std::string mountPoint = pathutil::UnescapeMountPath(entry->mnt_dir);
            if (!IsDriveMountLocation(mountPoint)) continue;
            if (!seen.insert(mountPoint).second) continue;
            DriveInfo info;
            info.path = wxString::FromUTF8(mountPoint);
            info.name =
                pathutil::ToWxString(fs::path(mountPoint).filename());
            drives.push_back(info);
        }
        endmntent(mounts);
    }
    return drives;
}

wxString DriveEnumerator::GetDefaultBrowsePath() {
    return wxFileName::GetHomeDir();
}

#endif
