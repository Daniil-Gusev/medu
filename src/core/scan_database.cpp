#include "core/scan_database.h"

#include <sqlite3.h>
#include <wx/log.h>

#include <utility>

ScanDatabase::ScanDatabase() = default;

ScanDatabase::~ScanDatabase() { Close(); }

bool ScanDatabase::Open(const wxString& dbPath, bool readOnly) {
    const int flags =
        readOnly ? SQLITE_OPEN_READONLY
                 : SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE;
    if (sqlite3_open_v2(dbPath.utf8_str(), &m_db, flags, nullptr) != SQLITE_OK) {
        wxLogError("Cannot open database: %s", sqlite3_errmsg(m_db));
        sqlite3_close(m_db);
        m_db = nullptr;
        return false;
    }
    if (readOnly) return true;
    Execute("PRAGMA synchronous = OFF");
    Execute("PRAGMA journal_mode = OFF");
    Execute("PRAGMA temp_store = MEMORY");
    Execute("PRAGMA cache_size = -20000");
    return true;
}

void ScanDatabase::Close() {
    if (!m_db) return;
    SetProgressHook(nullptr);
    FinalizeStatements();
    if (sqlite3_close(m_db) != SQLITE_OK)
        wxLogError("Cannot close database: %s", sqlite3_errmsg(m_db));
    m_db = nullptr;
    m_inTransaction = false;
}

void ScanDatabase::SetProgressHook(std::function<bool()> hook) {
    m_progressHook = std::move(hook);
    if (m_progressHook)
        sqlite3_progress_handler(m_db, 10000, &ScanDatabase::OnProgress, this);
    else
        sqlite3_progress_handler(m_db, 0, nullptr, nullptr);
}

int ScanDatabase::OnProgress(void* context) {
    auto* self = static_cast<ScanDatabase*>(context);
    return self->m_progressHook && !self->m_progressHook() ? 1 : 0;
}

void ScanDatabase::FinalizeStatements() {
    sqlite3_finalize(m_insertNode);
    sqlite3_finalize(m_updateStats);
    m_insertNode = nullptr;
    m_updateStats = nullptr;
}

bool ScanDatabase::CreateSchema() {
    return Execute(R"(
CREATE TABLE IF NOT EXISTS nodes (
id INTEGER PRIMARY KEY,
parent_id INTEGER NOT NULL,
name TEXT NOT NULL,
path TEXT NOT NULL,
size INTEGER NOT NULL DEFAULT 0,
disk_size INTEGER NOT NULL DEFAULT 0,
subdir_count INTEGER NOT NULL DEFAULT 0,
type INTEGER NOT NULL DEFAULT 0
))");
}

bool ScanDatabase::CreateIndexes() {
    return Execute(
        "CREATE INDEX IF NOT EXISTS idx_parent_size "
        "ON nodes(parent_id, disk_size DESC, name COLLATE NOCASE)");
}

bool ScanDatabase::BeginTransaction() {
    if (m_inTransaction) return true;
    if (!Execute("BEGIN TRANSACTION")) return false;
    m_inTransaction = true;
    return true;
}

bool ScanDatabase::CommitTransaction() {
    if (!m_inTransaction) return true;
    if (!Execute("COMMIT")) return false;
    m_inTransaction = false;
    return true;
}

bool ScanDatabase::InsertNode(const ScanNode& node) {
    if (!m_insertNode) {
        const char* sql =
            "INSERT INTO nodes (parent_id, name, path, size, disk_size, "
            "subdir_count, type) VALUES (?, ?, ?, ?, ?, ?, ?)";
        if (sqlite3_prepare_v2(m_db, sql, -1, &m_insertNode, nullptr) != SQLITE_OK) {
            wxLogError("Failed to prepare insert: %s", sqlite3_errmsg(m_db));
            return false;
        }
    }
    sqlite3_reset(m_insertNode);
    sqlite3_bind_int64(m_insertNode, 1, node.parent_id);
    sqlite3_bind_text(m_insertNode, 2, node.name.c_str(), -1, SQLITE_STATIC);
    sqlite3_bind_text(m_insertNode, 3, node.path.c_str(), -1, SQLITE_STATIC);
    sqlite3_bind_int64(m_insertNode, 4, node.size);
    sqlite3_bind_int64(m_insertNode, 5, node.disk_size);
    sqlite3_bind_int64(m_insertNode, 6, node.subdir_count);
    sqlite3_bind_int(m_insertNode, 7, static_cast<int>(node.type));
    if (sqlite3_step(m_insertNode) != SQLITE_DONE) {
        wxLogError("Failed to insert node: %s", sqlite3_errmsg(m_db));
        return false;
    }
    return true;
}

bool ScanDatabase::UpdateNodeStats(int64_t id, int64_t size, int64_t diskSize,
                                   int64_t subdirCount) {
    if (!m_updateStats) {
        const char* sql =
            "UPDATE nodes SET size = ?, disk_size = ?, subdir_count = ? "
            "WHERE id = ?";
        if (sqlite3_prepare_v2(m_db, sql, -1, &m_updateStats, nullptr) != SQLITE_OK) {
            wxLogError("Failed to prepare update: %s", sqlite3_errmsg(m_db));
            return false;
        }
    }
    sqlite3_reset(m_updateStats);
    sqlite3_bind_int64(m_updateStats, 1, size);
    sqlite3_bind_int64(m_updateStats, 2, diskSize);
    sqlite3_bind_int64(m_updateStats, 3, subdirCount);
    sqlite3_bind_int64(m_updateStats, 4, id);
    if (sqlite3_step(m_updateStats) != SQLITE_DONE) {
        wxLogError("Failed to update node: %s", sqlite3_errmsg(m_db));
        return false;
    }
    return true;
}

int64_t ScanDatabase::GetLastInsertId() const {
    return sqlite3_last_insert_rowid(m_db);
}

std::vector<ScanNode> ScanDatabase::GetChildren(int64_t parentId) {
    return QueryNodes(parentId, NodeQuery::All);
}

std::vector<ScanNode> ScanDatabase::GetFilesAndLinks(int64_t parentId) {
    return QueryNodes(parentId, NodeQuery::FilesAndLinks);
}

std::vector<ScanNode> ScanDatabase::GetSubdirectories(int64_t parentId) {
    return QueryNodes(parentId, NodeQuery::Directories);
}

std::vector<ScanNode> ScanDatabase::QueryNodes(int64_t parentId,
                                               NodeQuery query) {
    std::vector<ScanNode> result;
    std::string sql =
        "SELECT id, parent_id, name, path, size, disk_size, subdir_count, type "
        "FROM nodes WHERE parent_id = ?";
    if (query == NodeQuery::FilesAndLinks) sql += " AND type != ?";
    if (query == NodeQuery::Directories) sql += " AND type = ?";
    sql += " ORDER BY disk_size DESC, name COLLATE NOCASE";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(m_db, sql.c_str(), -1, &stmt, nullptr) != SQLITE_OK) {
        wxLogError("Failed to prepare query: %s", sqlite3_errmsg(m_db));
        return result;
    }
    sqlite3_bind_int64(stmt, 1, parentId);
    if (query != NodeQuery::All)
        sqlite3_bind_int(stmt, 2, static_cast<int>(NodeType::Directory));
    while (sqlite3_step(stmt) == SQLITE_ROW) {
        ScanNode node;
        node.id = sqlite3_column_int64(stmt, 0);
        node.parent_id = sqlite3_column_int64(stmt, 1);
        node.name = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 2));
        node.path = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 3));
        node.size = sqlite3_column_int64(stmt, 4);
        node.disk_size = sqlite3_column_int64(stmt, 5);
        node.subdir_count = sqlite3_column_int64(stmt, 6);
        node.type = static_cast<NodeType>(sqlite3_column_int(stmt, 7));
        result.push_back(std::move(node));
    }
    sqlite3_finalize(stmt);
    return result;
}

bool ScanDatabase::Execute(const char* sql) {
    char* errMsg = nullptr;
    if (sqlite3_exec(m_db, sql, nullptr, nullptr, &errMsg) != SQLITE_OK) {
        wxLogError("SQL error: %s", errMsg ? errMsg : "unknown");
        sqlite3_free(errMsg);
        return false;
    }
    return true;
}
