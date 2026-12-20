#pragma once

#include <wx/string.h>

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>

#include "core/mount_policy.h"
#include "core/scan_database.h"
#include "core/scanner.h"

class DiskScanner : public IScanner {
public:
    DiskScanner();
    ~DiskScanner() override;

    void Start(const wxString& rootPath, const wxString& databasePath) override;
    void Cancel() override;
    bool IsRunning() const override;

private:
    struct FileId {
        uint64_t inode = 0;
        uint64_t device = 0;
        bool operator==(const FileId& other) const {
            return inode == other.inode && device == other.device;
        }
    };

    struct FileIdHash {
        size_t operator()(const FileId& id) const {
            return std::hash<uint64_t>()(id.inode) * 31 +
                   std::hash<uint64_t>()(id.device);
        }
    };

    struct SubtreeSize {
        int64_t size = 0;
        int64_t disk_size = 0;
    };

    void ScanThread(std::filesystem::path rootPath, std::string databasePath);
    SubtreeSize ScanDirectory(const std::filesystem::path& path, int64_t nodeId,
                              bool isRoot = false);
    ScanNode CreateNode(const std::filesystem::path& path, int64_t parentId);
    void RecordEntry(const ScanNode& node, int64_t& subdirCount,
                     SubtreeSize& total);
    void CommitBatchIfNeeded();
    void ReportProgress(const std::string& currentPath, bool force = false);

    std::unique_ptr<ScanDatabase> m_db;
    std::unique_ptr<MountPolicy> m_mountPolicy;
    std::thread m_thread;
    std::atomic<bool> m_running{false};
    std::atomic<bool> m_cancelled{false};
    std::unordered_set<FileId, FileIdHash> m_hardlinks;
    ScanProgress m_progress;
    int m_pendingInserts = 0;
    std::chrono::steady_clock::time_point m_lastReport;

#ifdef __WXMSW__
    int64_t ClusterSize(const std::filesystem::path& path, int64_t deviceId);
    std::unordered_map<int64_t, int64_t> m_clusterSizes;
#endif

    static constexpr int BATCH_SIZE = 1000;
    static constexpr auto REPORT_INTERVAL = std::chrono::milliseconds(200);
};
