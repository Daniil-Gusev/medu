#include "ui/scanpanel.h"

#include <wx/filename.h>
#include <wx/log.h>
#include <wx/msgdlg.h>
#include <wx/process.h>
#include <wx/sizer.h>
#include <wx/splitter.h>
#include <wx/stattext.h>
#include <wx/stdpaths.h>
#include <wx/translation.h>
#include <wx/utils.h>

#include <chrono>
#include <exception>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "core/elevated_helper.h"
#include "core/path_utils.h"
#include "core/protected_paths.h"
#include "core/trash.h"
#include "ui/format.h"

namespace {

wxString GetRevealButtonLabel() {
#ifdef __WXMSW__
    return _("Show in Explorer");
#elif defined(__WXMAC__)
    return _("Show in Finder");
#else
    return _("Show in File Manager");
#endif
}

#ifndef __WXMSW__

long RunCommand(const std::vector<wxString>& args, int flags) {
    std::vector<const wxChar*> argv;
    argv.reserve(args.size() + 1);
    for (const wxString& arg : args) argv.push_back(arg.c_str());
    argv.push_back(nullptr);
    return wxExecute(argv.data(), flags);
}

#endif

#if !defined(__WXMSW__) && !defined(__WXMAC__)

wxString BuildFileUri(const wxString& path) {
    const wxScopedCharBuffer utf8 = path.ToUTF8();
    wxString uri = "file://";
    for (const char* p = utf8.data(); *p; ++p) {
        const unsigned char c = static_cast<unsigned char>(*p);
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') || c == '/' || c == '-' || c == '_' ||
            c == '.' || c == '~')
            uri += static_cast<wxChar>(c);
        else
            uri += wxString::Format("%%%02X", c);
    }
    return uri;
}

bool ShowItemsViaFileManager(const wxString& path) {
    wxLogNull silence;
    const long status = RunCommand(
        {"gdbus", "call", "--session",
         "--dest", "org.freedesktop.FileManager1",
         "--object-path", "/org/freedesktop/FileManager1",
         "--method", "org.freedesktop.FileManager1.ShowItems",
         wxString::Format("['%s']", BuildFileUri(path)), wxString()},
        wxEXEC_SYNC | wxEXEC_NODISABLE);
    return status == 0;
}

#endif

void RevealInFileManager(const wxString& path) {
#ifdef __WXMSW__
    wxExecute(wxString::Format("explorer /select,\"%s\"", path));
#elif defined(__WXMAC__)
    RunCommand({"/usr/bin/open", "-R", path}, wxEXEC_ASYNC);
#else
    if (ShowItemsViaFileManager(path)) return;
    RunCommand({"xdg-open", wxFileName(path).GetPath()}, wxEXEC_ASYNC);
#endif
}

}

ScanPanel::ScanPanel(wxWindow* parent, const wxString& dbPath,
                     const ScanTotals& totals)
    : wxPanel(parent, wxID_ANY), m_dbPath(dbPath) {
    m_db = std::make_unique<ScanDatabase>();
    if (!m_db->Open(dbPath)) {
        wxLogError("Failed to open the scan database.");
        m_db.reset();
        return;
    }
    m_loadTimer.SetOwner(this);
    SetupUI(totals);
    BindEvents();
    BuildTree();
}

ScanPanel::~ScanPanel() {
    m_loadTimer.Stop();
    m_cancelAllLoads->store(true);
    m_pendingLoads.clear();
    if (m_deleteProcess) {
        m_deleteProcess->Detach();
        m_deleteProcess = nullptr;
    }
}

void ScanPanel::FocusResults() {
    if (m_tree) m_tree->GetWindow()->SetFocus();
}

void ScanPanel::SetupUI(const ScanTotals& totals) {
    auto* sizer = new wxBoxSizer(wxVERTICAL);
    sizer->Add(new wxStaticText(this, wxID_ANY,
                                wxString::Format(_("%s on disk, %s files, %s folders"),
                                                 FormatSize(totals.disk_bytes),
                                                 FormatCount(totals.files),
                                                 FormatCount(totals.directories))),
               0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, 8);
    m_loadStatus = new wxStaticText(this, wxID_ANY, wxEmptyString, wxDefaultPosition,
                                    wxDefaultSize,
                                    wxST_NO_AUTORESIZE | wxST_ELLIPSIZE_END);
    m_loadStatus->Hide();
    sizer->Add(m_loadStatus, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, 8);
    auto* splitter = new wxSplitterWindow(this, wxID_ANY, wxDefaultPosition,
                                          wxDefaultSize,
                                          wxSP_3D | wxSP_LIVE_UPDATE);
    auto* treePanel = new wxPanel(splitter, wxID_ANY);
    auto* treeSizer = new wxBoxSizer(wxVERTICAL);
    treeSizer->Add(new wxStaticText(treePanel, wxID_ANY, _("Folders")), 0, wxALL, 8);
    m_tree = CreateTreeView(treePanel);
    m_tree->GetWindow()->SetName(_("Folders"));
    m_tree->GetWindow()->SetToolTip(
        _("Folders in the scan results. Expand a folder to load its subfolders."));
    treeSizer->Add(m_tree->GetWindow(), 1, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 8);
    treePanel->SetSizer(treeSizer);
    auto* listPanel = new wxPanel(splitter, wxID_ANY);
    auto* listSizer = new wxBoxSizer(wxVERTICAL);
    listSizer->Add(new wxStaticText(listPanel, wxID_ANY, _("Files")), 0, wxALL, 8);
    m_list = CreateListView(listPanel);
    m_list->GetWindow()->SetName(_("Files"));
    m_list->GetWindow()->SetToolTip(_("Files and symbolic links in the selected folder."));
    m_list->AddColumn(_("Name"), wxALIGN_LEFT, 300);
    m_list->AddColumn(_("Size on disk"), wxALIGN_RIGHT, 120);
    m_list->AddColumn(_("Size"), wxALIGN_RIGHT, 120);
    m_list->AddColumn(_("Type"), wxALIGN_LEFT, 150);
    listSizer->Add(m_list->GetWindow(), 1, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 8);
    listPanel->SetSizer(listSizer);
    splitter->SplitVertically(treePanel, listPanel, 300);
    splitter->SetMinimumPaneSize(200);
    sizer->Add(splitter, 1, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 8);
    auto* buttons = new wxBoxSizer(wxHORIZONTAL);
    m_refreshButton = new wxButton(this, ID_REFRESH, _("Refresh"));
    m_refreshButton->SetToolTip(_(
        "Re-scan and update the results. If the scan was elevated, administrator privileges will be requested again."));
    buttons->Add(m_refreshButton, 0, wxALL, 8);
    buttons->AddStretchSpacer();
    m_revealButton = new wxButton(this, ID_REVEAL, GetRevealButtonLabel());
    m_revealButton->SetToolTip(_("Show the selected item in the file manager."));
    if (HasTrashSupport()) {
        m_trashButton = new wxButton(this, ID_TRASH, _("Move to Trash"));
        m_trashButton->SetToolTip(_(
            "Move the selected item to the Trash. This requires refreshing the scan; for an elevated scan, administrator privileges will be requested again."));
    }
    m_deleteButton = new wxButton(this, ID_DELETE, _("Delete"));
    m_deleteButton->SetToolTip(_(
        "Permanently delete the selected item. Requires confirmation and refreshing the scan; for an elevated scan, administrator privileges will be requested again."));
    buttons->Add(m_revealButton, 0, wxALL, 8);
    if (m_trashButton) buttons->Add(m_trashButton, 0, wxALL, 8);
    buttons->Add(m_deleteButton, 0, wxALL, 8);
    sizer->Add(buttons, 0, wxEXPAND);
    SetSizer(sizer);
}

void ScanPanel::BindEvents() {
    m_tree->SetExpandingCallback([this](TreeItem item) { OnTreeExpanding(item); });
    m_tree->SetSelectionChangedCallback(
        [this](TreeItem item) { OnTreeSelectionChanged(item); });
    m_list->SetSelectionChangedCallback([this]() { OnListSelectionChanged(); });
    Bind(wxEVT_BUTTON, &ScanPanel::OnReveal, this, ID_REVEAL);
    Bind(wxEVT_BUTTON, &ScanPanel::OnTrash, this, ID_TRASH);
    Bind(wxEVT_BUTTON, &ScanPanel::OnDelete, this, ID_DELETE);
    Bind(wxEVT_BUTTON, &ScanPanel::OnRefresh, this, ID_REFRESH);
    Bind(wxEVT_TIMER, &ScanPanel::OnLoadTimer, this, m_loadTimer.GetId());
    Bind(wxEVT_END_PROCESS, &ScanPanel::OnDeleteProcessEnded, this);
}

void ScanPanel::BuildTree() {
    if (!m_db) return;
    m_tree->Clear();
    m_currentTreeItem = TreeItem{};
    const auto roots = m_db->GetChildren(0);
    if (roots.empty()) {
        wxLogError("The scan produced no results.");
        UpdateControls();
        return;
    }
    m_currentTreeItem = m_tree->AddRoot(roots.front());
    UpdateControls();
    RequestChildren(m_currentTreeItem);
}

void ScanPanel::RequestChildren(TreeItem item) {
    if (!m_db || !item.IsOk() || m_tree->IsLoaded(item)) return;
    if (HasPendingChildrenLoad(item.id)) return;
    const ScanNode* node = m_tree->GetNode(item);
    if (!node || node->type != NodeType::Directory) return;

    if (!QueueLoad(LoadKind::Children, item, 0,
                   wxString::FromUTF8(node->name), m_cancelAllLoads))
        return;
    UpdateLoadingStatus();
}

bool ScanPanel::HasPendingChildrenLoad(int64_t id) const {
    for (const PendingLoad& load : m_pendingLoads) {
        if (load.kind == LoadKind::Children && load.parent.id == id) return true;
    }
    return false;
}

bool ScanPanel::QueueLoad(
    LoadKind kind, TreeItem parent, uint64_t requestId, const wxString& label,
    const std::shared_ptr<std::atomic<bool>>& cancel) {
    const wxString dbPath = m_dbPath;
    const int64_t parentId = parent.id;
    const auto cancelAll = m_cancelAllLoads;
    try {
        m_pendingLoads.push_back(PendingLoad{
            kind, parent, requestId, label, cancel,
            std::async(std::launch::async, [dbPath, parentId, kind, cancel,
                                            cancelAll]() {
                if (cancelAll->load() || cancel->load())
                    return std::vector<ScanNode>{};
                ScanDatabase db;
                if (!db.Open(dbPath, true)) return std::vector<ScanNode>{};
                db.SetProgressHook([cancelAll, cancel]() {
                    return !cancelAll->load() && !cancel->load();
                });
                return kind == LoadKind::Children
                           ? db.GetSubdirectories(parentId)
                           : db.GetFilesAndLinks(parentId);
            })});
    } catch (const std::exception& e) {
        wxLogError("Failed to start loading folder contents: %s", e.what());
        return false;
    }
    if (!m_loadTimer.IsRunning()) m_loadTimer.Start(50);
    return true;
}

void ScanPanel::CancelFilesLoad() {
    if (m_listCancel) m_listCancel->store(true);
    m_listCancel.reset();
}

void ScanPanel::OnLoadTimer(wxTimerEvent&) {
    std::vector<PendingLoad> ready;
    for (auto it = m_pendingLoads.begin(); it != m_pendingLoads.end();) {
        if (it->future.wait_for(std::chrono::seconds(0)) !=
            std::future_status::ready) {
            ++it;
            continue;
        }
        ready.push_back(std::move(*it));
        it = m_pendingLoads.erase(it);
    }
    for (PendingLoad& load : ready) {
        std::vector<ScanNode> nodes;
        try {
            nodes = load.future.get();
        } catch (const std::exception& e) {
            wxLogError("Failed to load folder contents: %s", e.what());
        }
        if (load.kind == LoadKind::Children) {
            ApplyLoadedChildren(load.parent, nodes);
        } else {
            ApplyLoadedFiles(load.requestId, std::move(nodes));
        }
    }
    UpdateLoadingStatus();
    if (m_pendingLoads.empty()) m_loadTimer.Stop();
}

void ScanPanel::ApplyLoadedChildren(TreeItem parent,
                                    const std::vector<ScanNode>& children) {
    m_tree->SetChildren(parent, children);
    if (!m_initialRootPending) return;
    m_initialRootPending = false;
    m_tree->Expand(parent);
    m_tree->Select(parent);
}

void ScanPanel::ApplyLoadedFiles(uint64_t requestId,
                                 std::vector<ScanNode> files) {
    if (requestId != m_listRequestId) return;
    m_listCancel.reset();
    m_listNodes = std::move(files);
    m_listHasTarget = false;
    m_list->Clear();
    for (const ScanNode& file : m_listNodes) {
        m_list->AppendRow({wxString::FromUTF8(file.name),
                           FormatSize(file.disk_size),
                           FormatSize(file.size),
                           NodeTypeLabel(file)});
    }
    UpdateControls();
}

void ScanPanel::UpdateLoadingStatus() {
    if (!m_loadStatus) return;
    const PendingLoad* visibleLoad = nullptr;
    for (const PendingLoad& load : m_pendingLoads) {
        if (load.kind == LoadKind::Files && load.requestId != m_listRequestId)
            continue;
        visibleLoad = &load;
        break;
    }
    if (!visibleLoad) {
        if (m_loadStatus->IsShown()) {
            m_loadStatus->Hide();
            Layout();
        }
        return;
    }
    const wxString label =
        wxString::Format(_("Loading folder contents: %s"), visibleLoad->label);
    m_loadStatus->SetLabelText(label);
    if (!m_loadStatus->IsShown()) {
        m_loadStatus->Show();
        Layout();
    }
}

void ScanPanel::UpdateList(TreeItem treeItem) {
    ++m_listRequestId;
    CancelFilesLoad();
    m_listNodes.clear();
    m_listHasTarget = false;
    m_list->Clear();
    if (m_db && treeItem.IsOk()) {
        if (const ScanNode* node = m_tree->GetNode(treeItem)) {
            auto cancel = std::make_shared<std::atomic<bool>>(false);
            if (QueueLoad(LoadKind::Files, treeItem, m_listRequestId,
                          wxString::FromUTF8(node->name), cancel)) {
                m_listCancel = std::move(cancel);
            }
        }
    }
    UpdateLoadingStatus();
}

void ScanPanel::UpdateControls() {
    const wxString targetPath = GetTargetPath();
    const bool hasTarget = !targetPath.IsEmpty();
    m_revealButton->Enable(hasTarget);
    const bool canDelete =
        hasTarget && !m_deleteProcess &&
        !IsProtectedSystemPath(std::string(targetPath.ToUTF8()));
    if (m_trashButton) m_trashButton->Enable(canDelete);
    m_deleteButton->Enable(canDelete);
}

wxString ScanPanel::GetTargetPath() const {
    if (m_listHasTarget) {
        const int row = m_list->GetSelectedRow();
        if (row >= 0 && row < static_cast<int>(m_listNodes.size()))
            return wxString::FromUTF8(m_listNodes[row].path);
    }
    if (m_currentTreeItem.IsOk()) {
        if (const ScanNode* node = m_tree->GetNode(m_currentTreeItem))
            return wxString::FromUTF8(node->path);
    }
    return wxString();
}

void ScanPanel::OnTreeExpanding(TreeItem item) { RequestChildren(item); }

void ScanPanel::OnTreeSelectionChanged(TreeItem item) {
    if (!item.IsOk()) return;
    m_currentTreeItem = item;
    UpdateList(item);
    UpdateControls();
}

void ScanPanel::OnListSelectionChanged() {
    m_listHasTarget = m_list->GetSelectedRow() >= 0;
    UpdateControls();
}

void ScanPanel::OnReveal(wxCommandEvent&) {
    const wxString path = GetTargetPath();
    if (path.IsEmpty()) return;
    wxLogVerbose("Revealing '%s'", path);
    RevealInFileManager(path);
}

void ScanPanel::OnTrash(wxCommandEvent&) {
    if (m_deleteProcess) return;
    const wxString path = GetTargetPath();
    if (path.IsEmpty()) return;
    if (IsProtectedSystemPath(std::string(path.ToUTF8()))) return;
    if (ReportIfMissing(path)) return;
    if (MovePathToTrash(path)) {
        if (m_removedCallback) m_removedCallback(path, true);
        RefreshResults();
        return;
    }
    wxMessageBox(wxString::Format(_("Failed to move '%s' to the Trash."), path),
                 _("Move to Trash failed"), wxOK | wxICON_ERROR, this);
}

bool ScanPanel::ReportIfMissing(const wxString& path) {
    if (!m_stalePath.IsEmpty() && path == m_stalePath) {
        wxMessageBox(m_staleToTrash
                         ? _("This item is already in the Trash.")
                         : _("This item has already been deleted."),
                     _("Item not found"), wxOK | wxICON_INFORMATION, this);
        return true;
    }
    std::error_code error;
    const auto status =
        std::filesystem::symlink_status(pathutil::ToFsPath(path), error);
    if (status.type() == std::filesystem::file_type::not_found ||
        error == std::errc::no_such_file_or_directory) {
        wxMessageBox(_("The selected item no longer exists."), _("Item not found"),
                     wxOK | wxICON_INFORMATION, this);
        return true;
    }
    return false;
}

void ScanPanel::OnDelete(wxCommandEvent&) {
    if (m_deleteProcess) return;
    const wxString path = GetTargetPath();
    if (path.IsEmpty()) return;
    if (IsProtectedSystemPath(std::string(path.ToUTF8()))) return;
    if (ReportIfMissing(path)) return;
    if (wxMessageBox(
            wxString::Format(
                _("Permanently delete '%s'?\n\nThis cannot be undone."), path),
            _("Delete permanently"),
            wxYES_NO | wxNO_DEFAULT | wxICON_WARNING, this) != wxYES)
        return;
    DeletePermanently(path);
}

void ScanPanel::ShowDeleteError(const wxString& path, const wxString& detail) {
    wxMessageBox(wxString::Format(_("Failed to delete '%s': %s"), path, detail),
                 _("Delete failed"), wxOK | wxICON_ERROR, this);
}

void ScanPanel::DeletePermanently(const wxString& path) {
    std::error_code error;
    std::filesystem::remove_all(pathutil::ToFsPath(path), error);
    if (!error) {
        if (m_removedCallback) m_removedCallback(path, false);
        RefreshResults();
        return;
    }
    if (pathutil::IsPermissionError(error)) {
        StartElevatedRemoval(path);
        return;
    }
    ShowDeleteError(path, wxString::FromUTF8(error.message()));
}

void ScanPanel::OnRefresh(wxCommandEvent&) { RefreshResults(); }

void ScanPanel::RefreshResults() {
    if (!m_refreshCallback) return;
    m_refreshButton->Disable();
    m_refreshCallback();
}

void ScanPanel::StartElevatedRemoval(const wxString& path) {
    const wxString tempDir = wxStandardPaths::Get().GetTempDir();
    const wxString statusPath = wxFileName::CreateTempFileName(
        tempDir + wxFileName::GetPathSeparator() + "medu-delete-");
    if (statusPath.IsEmpty()) {
        wxMessageBox(_("Failed to create a temporary file."), _("Delete failed"),
                     wxOK | wxICON_ERROR, this);
        return;
    }
    m_deletePath = path;
    m_deleteStatusPath = statusPath;
    m_deleteProcess = new wxProcess(this);
    const long pid = elevated_helper::Run(
        {"delete", path, statusPath}, m_deleteProcess,
        _("Administrator privileges are required to permanently delete the selected item."));
    if (pid == 0) {
        delete m_deleteProcess;
        m_deleteProcess = nullptr;
        wxRemoveFile(statusPath);
        m_deletePath.Clear();
        m_deleteStatusPath.Clear();
        wxMessageBox(_("Failed to start the administrator helper."),
                     _("Delete failed"), wxOK | wxICON_ERROR, this);
        return;
    }
    m_deletePid = pid;
    if (m_trashButton) m_trashButton->Disable();
    m_deleteButton->Disable();
    m_revealButton->Disable();
    m_refreshButton->Disable();
}

void ScanPanel::OnDeleteProcessEnded(wxProcessEvent& event) {
    if (!m_deleteProcess || event.GetPid() != static_cast<int>(m_deletePid)) return;
    const wxString path = m_deletePath;
    const wxString statusPath = m_deleteStatusPath;
    m_deleteProcess->Detach();
    delete m_deleteProcess;
    m_deleteProcess = nullptr;
    m_deletePid = 0;
    m_deletePath.Clear();
    m_deleteStatusPath.Clear();

    std::string status;
    {
        std::ifstream input(std::string(statusPath.ToUTF8()), std::ios::binary);
        std::getline(input, status);
        if (!status.empty() && status.back() == '\r') status.pop_back();
    }
    wxRemoveFile(statusPath);

    if (status == "OK") {
        if (m_removedCallback) m_removedCallback(path, false);
        RefreshResults();
        return;
    }
    wxString message = _("Failed to delete the selected item.");
    if (status.size() > 2 && (status[0] == 'E' || status[0] == 'P'))
        message = wxString::FromUTF8(status.substr(2));
    ShowDeleteError(path, message);
    m_refreshButton->Enable();
    UpdateControls();
}
