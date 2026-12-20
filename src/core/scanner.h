#pragma once

#include <wx/string.h>

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <utility>

enum class ScanPhase { Scanning, Saving, Indexing };

struct ScanTotals {
    int64_t files = 0;
    int64_t directories = 0;
    int64_t disk_bytes = 0;
};

struct ScanProgress {
    ScanPhase phase = ScanPhase::Scanning;
    ScanTotals totals;
    std::string current_path;
};

struct ScanResult {
    bool success = false;
    bool cancelled = false;
    std::string error_message;
    ScanTotals totals;
};

using ProgressCallback = std::function<void(const ScanProgress&)>;
using FinishedCallback = std::function<void(const ScanResult&)>;

class IScanner {
public:
    virtual ~IScanner() = default;
    virtual void Start(const wxString& rootPath, const wxString& databasePath) = 0;
    virtual void Cancel() = 0;
    virtual bool IsRunning() const = 0;

    void SetProgressCallback(ProgressCallback callback) {
        m_progressCallback = std::move(callback);
    }
    void SetFinishedCallback(FinishedCallback callback) {
        m_finishedCallback = std::move(callback);
    }

protected:
    ProgressCallback m_progressCallback;
    FinishedCallback m_finishedCallback;
};

