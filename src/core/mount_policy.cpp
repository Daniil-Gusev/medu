#include "core/mount_policy.h"

#include <string>
#include <unordered_set>
#include <vector>

#include "core/path_utils.h"

#ifdef __WXMAC__
#include <sys/mount.h>
#elif !defined(__WXMSW__)
#include <fstream>
#include <sstream>
#endif

namespace {

#ifndef __WXMSW__

std::string NormalizeRootPath(const std::filesystem::path& root) {
    std::string text = pathutil::ToUtf8(root);
    while (text.size() > 1 && text.back() == '/') text.pop_back();
    return text;
}

#endif

#ifdef __WXMAC__

class MacOSMountPolicy : public MountPolicy {
public:
    explicit MacOSMountPolicy(const std::filesystem::path& root) {
        const std::string rootPath = NormalizeRootPath(root);
        m_skipSystemVolumes = rootPath != "/System/Volumes" &&
                              !pathutil::IsPathInside(rootPath, "/System/Volumes");
        m_excluded.insert("/dev");
        struct statfs* mounts = nullptr;
        const int count = getmntinfo(&mounts, MNT_NOWAIT);
        const std::string rootBaseDisk = FindRootBaseDisk(rootPath, mounts, count);
        for (int i = 0; i < count; ++i) {
            const std::string mountPoint = mounts[i].f_mntonname;
            if (!pathutil::IsPathInside(mountPoint, rootPath)) continue;
            if (pathutil::BaseDiskName(mounts[i].f_mntfromname) != rootBaseDisk) {
                m_excluded.insert(mountPoint);
                continue;
            }
            const std::string fsType = mounts[i].f_fstypename;
            const unsigned int flags = mounts[i].f_flags;
            if (fsType == "devfs" || fsType == "autofs" || fsType == "fdesc" ||
                !(flags & MNT_LOCAL) ||
                ((flags & MNT_DONTBROWSE) &&
                 pathutil::IsPathInside(mountPoint, "/Volumes")))
                m_excluded.insert(mountPoint);
        }
    }

    bool ShouldDescend(const std::string& utf8Path) const override {
        if (m_skipSystemVolumes &&
            pathutil::IsPathInside(utf8Path, "/System/Volumes"))
            return false;
        return m_excluded.find(utf8Path) == m_excluded.end();
    }

private:
    std::string FindRootBaseDisk(const std::string& rootPath, struct statfs* mounts,
                                 int count) const {
        std::string device;
        size_t bestLength = 0;
        for (int i = 0; i < count; ++i) {
            const std::string mountPoint = mounts[i].f_mntonname;
            if (pathutil::IsPathInsideOrEqual(rootPath, mountPoint) &&
                mountPoint.size() >= bestLength) {
                bestLength = mountPoint.size();
                device = mounts[i].f_mntfromname;
            }
        }
        return pathutil::BaseDiskName(device);
    }

    std::unordered_set<std::string> m_excluded;
    bool m_skipSystemVolumes = true;
};

#elif defined(__WXMSW__)

class WindowsMountPolicy : public MountPolicy {
public:
    explicit WindowsMountPolicy(
        [[maybe_unused]] const std::filesystem::path& root) {}

    bool ShouldDescend(const std::string&) const override { return true; }
};

#else

std::vector<std::string> SplitFields(const std::string& line) {
    std::vector<std::string> fields;
    std::istringstream stream(line);
    std::string field;
    while (stream >> field) fields.push_back(field);
    return fields;
}

bool IsExcludedFsType(const std::string& fsType) {
    static const std::unordered_set<std::string> kExcluded = {
        "proc", "sysfs", "devtmpfs", "devpts", "tmpfs", "ramfs", "hugetlbfs",
        "mqueue", "cgroup", "cgroup2", "autofs", "binfmt_misc", "efivarfs",
        "bpf", "pstore", "configfs", "debugfs", "tracefs", "securityfs",
        "selinuxfs", "smackfs", "fusectl", "nsfs", "rpc_pipefs", "overlay",
        "squashfs", "nfs", "nfs4", "cifs", "smb3", "smbfs", "afs", "ceph",
        "9p", "virtiofs", "davfs", "davfs2", "lxcfs", "fuse.gvfsd-fuse",
        "fuse.portal", "fuse.sshfs", "fuse.s3fs", "fuse.lxcfs", "fuse.rclone"
    };
    return kExcluded.find(fsType) != kExcluded.end();
}

class LinuxMountPolicy : public MountPolicy {
public:
    explicit LinuxMountPolicy(const std::filesystem::path& root) {
        const std::string rootPath = NormalizeRootPath(root);
        std::ifstream mountinfo("/proc/self/mountinfo");
        if (!mountinfo.is_open()) {
            for (const char* path : {"/proc", "/sys", "/dev", "/run"}) {
                if (pathutil::IsPathInside(path, rootPath))
                    m_excluded.insert(path);
            }
            return;
        }
        std::string line;
        while (std::getline(mountinfo, line)) {
            const auto fields = SplitFields(line);
            if (fields.size() < 7) continue;
            size_t separator = 6;
            while (separator < fields.size() && fields[separator] != "-")
                ++separator;
            if (separator + 1 >= fields.size()) continue;
            if (!IsExcludedFsType(fields[separator + 1])) continue;
            const std::string mountPoint = pathutil::UnescapeMountPath(fields[4]);
            if (pathutil::IsPathInside(mountPoint, rootPath))
                m_excluded.insert(mountPoint);
        }
    }

    bool ShouldDescend(const std::string& utf8Path) const override {
        return m_excluded.find(utf8Path) == m_excluded.end();
    }

private:
    std::unordered_set<std::string> m_excluded;
};

#endif

}

std::unique_ptr<MountPolicy> CreateMountPolicy(
    const std::filesystem::path& root) {
#ifdef __WXMAC__
    return std::make_unique<MacOSMountPolicy>(root);
#elif defined(__WXMSW__)
    return std::make_unique<WindowsMountPolicy>(root);
#else
    return std::make_unique<LinuxMountPolicy>(root);
#endif
}
