#include "core/disk_scanner.h"

#include <wx/log.h>

#include <stdexcept>

#include "core/path_utils.h"

#ifdef __WXMSW__
#include <windows.h>
#else
#include <sys/stat.h>
#endif

namespace fs = std::filesystem;

namespace {

double SecondsSince(std::chrono::steady_clock::time_point from) {
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - from)
        .count();
}

}

DiskScanner::DiskScanner() = default;

DiskScanner::~DiskScanner() {
    Cancel();
    if (m_thread.joinable()) m_thread.join();
}

void DiskScanner::Start(const wxString& rootPath, const wxString& databasePath) {
    if (m_running) return;
    if (m_thread.joinable()) m_thread.join();
    m_cancelled = false;
    m_running = true;
    m_progress = {};
    m_pendingInserts = 0;
    m_hardlinks.clear();
#ifdef __WXMSW__
    m_clusterSizes.clear();
#endif
    m_lastReport = std::chrono::steady_clock::now();
    m_thread = std::thread(&DiskScanner::ScanThread, this,
                           pathutil::ToFsPath(rootPath),
                           std::string(databasePath.ToUTF8()));
}

void DiskScanner::Cancel() { m_cancelled = true; }

bool DiskScanner::IsRunning() const { return m_running; }

void DiskScanner::ScanThread(fs::path rootPath, std::string databasePath) {
    ScanResult result;
    const auto startedAt = std::chrono::steady_clock::now();
    try {
        m_mountPolicy = CreateMountPolicy(rootPath);
        m_db = std::make_unique<ScanDatabase>();
        if (!m_db->Open(wxString::FromUTF8(databasePath)))
            throw std::runtime_error("Failed to open the scan database.");
        if (!m_db->CreateSchema())
            throw std::runtime_error("Failed to create the scan database schema.");
        if (!m_db->BeginTransaction())
            throw std::runtime_error("Failed to start a database transaction.");
        ScanNode rootNode = CreateNode(rootPath, 0);
        rootNode.type = NodeType::Directory;
        if (!m_db->InsertNode(rootNode))
            throw std::runtime_error("Failed to write to the scan database.");
        const int64_t rootId = m_db->GetLastInsertId();
        m_pendingInserts = 1;
        ScanDirectory(rootPath, rootId, true);
        wxLogVerbose("Traversal finished in %.1f s: %lld files, %lld bytes on disk.",
                     SecondsSince(startedAt),
                     static_cast<long long>(m_progress.totals.files),
                     static_cast<long long>(m_progress.totals.disk_bytes));
        if (m_cancelled) {
            result.cancelled = true;
        } else {
            m_progress.phase = ScanPhase::Saving;
            ReportProgress(std::string(), true);
            if (!m_db->CommitTransaction())
                throw std::runtime_error("Failed to commit the scan database.");
            m_progress.phase = ScanPhase::Indexing;
            ReportProgress(std::string(), true);
            const auto indexStartedAt = std::chrono::steady_clock::now();
            m_db->SetProgressHook([this]() {
                ReportProgress(std::string());
                return !m_cancelled;
            });
            const bool indexed = m_db->CreateIndexes();
            m_db->SetProgressHook(nullptr);
            wxLogVerbose("Index built in %.1f s.", SecondsSince(indexStartedAt));
            if (indexed) {
                result.success = true;
            } else if (m_cancelled) {
                result.cancelled = true;
            } else {
                throw std::runtime_error("Failed to index the scan database.");
            }
        }
    } catch (const std::exception& e) {
        result.success = false;
        result.cancelled = m_cancelled;
        result.error_message = e.what();
        wxLogError("Scan failed: %s", e.what());
    }
    m_db.reset();
    m_mountPolicy.reset();
    result.totals = m_progress.totals;
    ReportProgress(std::string(), true);
    m_running = false;
    if (m_finishedCallback) m_finishedCallback(result);
}

DiskScanner::SubtreeSize DiskScanner::ScanDirectory(const fs::path& path,
                                                    int64_t nodeId, bool isRoot) {
    SubtreeSize total;
    if (m_cancelled) return total;
    std::error_code ec;
    const auto options = isRoot ? fs::directory_options::none
                                : fs::directory_options::skip_permission_denied;
    fs::directory_iterator it(path, options, ec);
    if (ec) {
        if (isRoot)
            throw std::runtime_error(
                "Cannot open '" + pathutil::ToUtf8(path) + "': " + ec.message());
        wxLogWarning("Cannot open '%s': %s", pathutil::ToUtf8(path), ec.message());
        return total;
    }
    int64_t subdirCount = 0;
    for (; it != fs::directory_iterator(); it.increment(ec)) {
        if (m_cancelled) return total;
        if (ec) {
            wxLogWarning("Cannot read '%s': %s", pathutil::ToUtf8(path), ec.message());
            break;
        }
        const fs::path entryPath = it->path();
        ScanNode node = CreateNode(entryPath, nodeId);
        if (!m_db->InsertNode(node))
            throw std::runtime_error("Failed to write to the scan database.");
        const int64_t childId = m_db->GetLastInsertId();
        ++m_pendingInserts;
        RecordEntry(node, subdirCount, total);
        CommitBatchIfNeeded();
        if (node.type == NodeType::Directory &&
            m_mountPolicy->ShouldDescend(node.path)) {
            const SubtreeSize child = ScanDirectory(entryPath, childId);
            total.size += child.size;
            total.disk_size += child.disk_size;
            if (m_cancelled) return total;
        }
        ReportProgress(node.path);
    }
    if (!m_cancelled && !m_db->UpdateNodeStats(nodeId, total.size,
                                               total.disk_size, subdirCount))
        throw std::runtime_error("Failed to write to the scan database.");
    return total;
}

void DiskScanner::RecordEntry(const ScanNode& node, int64_t& subdirCount,
                              SubtreeSize& total) {
    if (node.type == NodeType::Directory) {
        ++subdirCount;
        ++m_progress.totals.directories;
    } else {
        ++m_progress.totals.files;
    }
    if (node.type == NodeType::File) {
        m_progress.totals.disk_bytes += node.disk_size;
        total.size += node.size;
        total.disk_size += node.disk_size;
    }
}

void DiskScanner::CommitBatchIfNeeded() {
    if (m_pendingInserts < BATCH_SIZE) return;
    if (!m_db->CommitTransaction() || !m_db->BeginTransaction())
        throw std::runtime_error("Failed to commit the scan database.");
    m_pendingInserts = 0;
}

#ifdef __WXMSW__
int64_t DiskScanner::ClusterSize(const fs::path& path, int64_t deviceId) {
    const auto it = m_clusterSizes.find(deviceId);
    if (it != m_clusterSizes.end()) return it->second;
    int64_t size = 4096;
    wchar_t root[MAX_PATH];
    if (GetVolumePathNameW(path.c_str(), root, MAX_PATH)) {
        DWORD sectorsPerCluster = 0;
        DWORD bytesPerSector = 0;
        DWORD freeClusters = 0;
        DWORD totalClusters = 0;
        if (GetDiskFreeSpaceW(root, &sectorsPerCluster, &bytesPerSector,
                              &freeClusters, &totalClusters))
            size = static_cast<int64_t>(sectorsPerCluster) * bytesPerSector;
    }
    m_clusterSizes[deviceId] = size;
    return size;
}
#endif

ScanNode DiskScanner::CreateNode(const fs::path& path, int64_t parentId) {
    ScanNode node;
    node.parent_id = parentId;
    node.path = pathutil::ToUtf8(path);
    node.name = pathutil::ToUtf8(path.filename());
    if (node.name.empty()) node.name = node.path;
#ifdef __WXMSW__
    const std::wstring nativePath = path.wstring();
    HANDLE handle = CreateFileW(
        nativePath.c_str(), FILE_READ_ATTRIBUTES,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
        OPEN_EXISTING,
        FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (handle != INVALID_HANDLE_VALUE) {
        BY_HANDLE_FILE_INFORMATION info{};
        if (GetFileInformationByHandle(handle, &info)) {
            const int64_t inode = (static_cast<int64_t>(info.nFileIndexHigh) << 32) |
                                  info.nFileIndexLow;
            const int64_t deviceId =
                static_cast<int64_t>(info.dwVolumeSerialNumber);
            if (info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) {
                node.type = NodeType::Symlink;
            } else if (info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
                node.type = NodeType::Directory;
            } else {
                node.type = NodeType::File;
                node.size = (static_cast<int64_t>(info.nFileSizeHigh) << 32) |
                            info.nFileSizeLow;
                const int64_t cluster = ClusterSize(path, deviceId);
                node.disk_size =
                    node.size > 0 ? ((node.size + cluster - 1) / cluster) * cluster : 0;
                if (info.dwFileAttributes &
                    (FILE_ATTRIBUTE_SPARSE_FILE | FILE_ATTRIBUTE_COMPRESSED)) {
                    DWORD high = 0;
                    const DWORD low =
                        GetCompressedFileSizeW(nativePath.c_str(), &high);
                    if (low != INVALID_FILE_SIZE || GetLastError() == NO_ERROR)
                        node.disk_size = (static_cast<int64_t>(high) << 32) | low;
                }
                if (info.nNumberOfLinks > 1) {
                    const FileId id{static_cast<uint64_t>(inode),
                                    static_cast<uint64_t>(deviceId)};
                    if (!m_hardlinks.insert(id).second) {
                        node.type = NodeType::Hardlink;
                        node.size = 0;
                        node.disk_size = 0;
                    }
                }
            }
        }
        CloseHandle(handle);
        return node;
    }
    WIN32_FILE_ATTRIBUTE_DATA attrs{};
    if (GetFileAttributesExW(nativePath.c_str(), GetFileExInfoStandard, &attrs)) {
        if (attrs.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)
            node.type = NodeType::Symlink;
        else if (attrs.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
            node.type = NodeType::Directory;
    }
    return node;
#else
    struct stat st{};
    if (lstat(path.c_str(), &st) != 0) return node;
    const int64_t inode = static_cast<int64_t>(st.st_ino);
    const int64_t deviceId = static_cast<int64_t>(st.st_dev);
    if (S_ISLNK(st.st_mode)) {
        node.type = NodeType::Symlink;
    } else if (S_ISDIR(st.st_mode)) {
        node.type = NodeType::Directory;
    } else if (S_ISREG(st.st_mode)) {
        node.type = NodeType::File;
        node.size = static_cast<int64_t>(st.st_size);
        node.disk_size = static_cast<int64_t>(st.st_blocks) * 512;
        if (st.st_nlink > 1) {
            const FileId id{static_cast<uint64_t>(inode),
                            static_cast<uint64_t>(deviceId)};
            if (!m_hardlinks.insert(id).second) {
                node.type = NodeType::Hardlink;
                node.size = 0;
                node.disk_size = 0;
            }
        }
    }
    return node;
#endif
}

void DiskScanner::ReportProgress(const std::string& currentPath, bool force) {
    if (!m_progressCallback) return;
    const auto now = std::chrono::steady_clock::now();
    if (!force && now - m_lastReport < REPORT_INTERVAL) return;
    m_lastReport = now;
    m_progress.current_path = currentPath;
    m_progressCallback(m_progress);
}
