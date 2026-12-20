#pragma once

#include <wx/string.h>

#include <cstdint>
#include <functional>
#include <vector>

#include "core/scan_node.h"

struct sqlite3;
struct sqlite3_stmt;

class ScanDatabase {
public:
    ScanDatabase();
    ~ScanDatabase();

    bool Open(const wxString& dbPath, bool readOnly = false);
    void Close();

    bool CreateSchema();
    bool CreateIndexes();

    bool BeginTransaction();
    bool CommitTransaction();

    void SetProgressHook(std::function<bool()> hook);

    bool InsertNode(const ScanNode& node);
    bool UpdateNodeStats(int64_t id, int64_t size, int64_t diskSize,
                         int64_t subdirCount);
    int64_t GetLastInsertId() const;

    std::vector<ScanNode> GetChildren(int64_t parentId);
    std::vector<ScanNode> GetFilesAndLinks(int64_t parentId);
    std::vector<ScanNode> GetSubdirectories(int64_t parentId);

private:
    enum class NodeQuery { All, FilesAndLinks, Directories };

    static int OnProgress(void* context);
    std::vector<ScanNode> QueryNodes(int64_t parentId, NodeQuery query);
    bool Execute(const char* sql);
    void FinalizeStatements();

    sqlite3* m_db = nullptr;
    sqlite3_stmt* m_insertNode = nullptr;
    sqlite3_stmt* m_updateStats = nullptr;
    std::function<bool()> m_progressHook;
    bool m_inTransaction = false;
};
