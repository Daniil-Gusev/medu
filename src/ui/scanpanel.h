#pragma once

#include <wx/button.h>
#include <wx/panel.h>
#include <wx/stattext.h>
#include <wx/timer.h>
#include <wx/windowid.h>

#include <atomic>
#include <cstdint>
#include <functional>
#include <future>
#include <memory>
#include <utility>
#include <vector>

#include "core/scan_database.h"
#include "core/scanner.h"
#include "ui/list_view.h"
#include "ui/tree_view.h"

class wxProcess;
class wxProcessEvent;

class ScanPanel : public wxPanel {
public:
    ScanPanel(wxWindow* parent, const wxString& dbPath, const ScanTotals& totals);
    ~ScanPanel() override;

    bool IsOk() const { return m_db != nullptr; }
    void FocusResults();
    void SetRefreshCallback(std::function<void()> callback) {
        m_refreshCallback = std::move(callback);
    }
    using RemovedCallback = std::function<void(const wxString& path, bool toTrash)>;
    void SetRemovedCallback(RemovedCallback callback) {
        m_removedCallback = std::move(callback);
    }
    void SetStaleItem(const wxString& path, bool toTrash) {
        m_stalePath = path;
        m_staleToTrash = toTrash;
    }

private:
    enum class LoadKind { Children, Files };

    struct PendingLoad {
        LoadKind kind = LoadKind::Children;
        TreeItem parent;
        uint64_t requestId = 0;
        wxString label;
        std::shared_ptr<std::atomic<bool>> cancel;
        std::future<std::vector<ScanNode>> future;
    };

    void SetupUI(const ScanTotals& totals);
    void BindEvents();
    void BuildTree();
    void RequestChildren(TreeItem item);
    bool HasPendingChildrenLoad(int64_t id) const;
    bool QueueLoad(LoadKind kind, TreeItem parent, uint64_t requestId,
                   const wxString& label,
                   const std::shared_ptr<std::atomic<bool>>& cancel);
    void CancelFilesLoad();
    void ApplyLoadedChildren(TreeItem parent,
                             const std::vector<ScanNode>& children);
    void ApplyLoadedFiles(uint64_t requestId, std::vector<ScanNode> files);
    void UpdateList(TreeItem treeItem);
    void UpdateControls();
    void UpdateLoadingStatus();
    wxString GetTargetPath() const;
    void OnTreeExpanding(TreeItem item);
    void OnTreeSelectionChanged(TreeItem item);
    void OnListSelectionChanged();
    void OnReveal(wxCommandEvent& event);
    void OnTrash(wxCommandEvent& event);
    void OnDelete(wxCommandEvent& event);
    bool ReportIfMissing(const wxString& path);
    void OnRefresh(wxCommandEvent& event);
    void OnLoadTimer(wxTimerEvent& event);
    void OnDeleteProcessEnded(wxProcessEvent& event);
    void RefreshResults();
    void DeletePermanently(const wxString& path);
    void ShowDeleteError(const wxString& path, const wxString& detail);
    void StartElevatedRemoval(const wxString& path);

    std::unique_ptr<ITreeView> m_tree;
    std::unique_ptr<IListView> m_list;
    wxStaticText* m_loadStatus = nullptr;
    wxButton* m_revealButton = nullptr;
    wxButton* m_trashButton = nullptr;
    wxButton* m_deleteButton = nullptr;
    wxButton* m_refreshButton = nullptr;
    std::unique_ptr<ScanDatabase> m_db;
    wxString m_dbPath;
    TreeItem m_currentTreeItem;
    std::vector<ScanNode> m_listNodes;
    bool m_listHasTarget = false;
    wxTimer m_loadTimer;
    std::vector<PendingLoad> m_pendingLoads;
    bool m_initialRootPending = true;
    uint64_t m_listRequestId = 0;
    std::shared_ptr<std::atomic<bool>> m_listCancel;
    std::shared_ptr<std::atomic<bool>> m_cancelAllLoads =
        std::make_shared<std::atomic<bool>>(false);
    std::function<void()> m_refreshCallback;
    RemovedCallback m_removedCallback;
    wxString m_stalePath;
    bool m_staleToTrash = false;
    wxProcess* m_deleteProcess = nullptr;
    long m_deletePid = 0;
    wxString m_deletePath;
    wxString m_deleteStatusPath;

    inline static wxWindowID ID_REVEAL = wxNewId();
    inline static wxWindowID ID_TRASH = wxNewId();
    inline static wxWindowID ID_DELETE = wxNewId();
    inline static wxWindowID ID_REFRESH = wxNewId();
};
