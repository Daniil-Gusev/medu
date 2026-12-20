#include "ui/scanframe.h"

#include <wx/app.h>
#include <wx/filename.h>
#include <wx/log.h>
#include <wx/menu.h>
#include <wx/msgdlg.h>
#include <wx/sizer.h>
#include <wx/stdpaths.h>
#include <wx/translation.h>

#include "core/disk_scanner.h"
#include "core/elevated_scanner.h"
#include "ui/format.h"
#include "ui/scanpanel.h"

wxDEFINE_EVENT(EVT_SCAN_PROGRESS, wxThreadEvent);
wxDEFINE_EVENT(EVT_SCAN_FINISHED, wxThreadEvent);

ScanFrame::ScanFrame(wxWindow* parent, const wxString& rootPath, bool elevated)
    : AppFrame(parent, wxID_ANY, wxString::Format(_("Scanning %s"), rootPath),
               wxDefaultPosition, wxSize(620, 240)),
      m_rootPath(rootPath), m_elevated(elevated) {
    SetMinSize(wxSize(480, 200));
    CreateMenu();
    CreateProgressView();
    Bind(wxEVT_CLOSE_WINDOW, &ScanFrame::OnCloseWindow, this);
    Bind(EVT_SCAN_PROGRESS, &ScanFrame::OnScanProgress, this);
    Bind(EVT_SCAN_FINISHED, &ScanFrame::OnScanFinished, this);
}

ScanFrame::~ScanFrame() {
    m_scanner.reset();
    DestroyChildren();
    if (!m_dbPath.IsEmpty()) wxRemoveFile(m_dbPath);
    if (!m_fallbackDbPath.IsEmpty()) wxRemoveFile(m_fallbackDbPath);
}

void ScanFrame::CreateMenu() {
    auto* menuBar = new wxMenuBar();
    auto* fileMenu = new wxMenu();
    SetupStandardClose(fileMenu);
    fileMenu->AppendSeparator();
    fileMenu->Append(wxID_EXIT, "");
    menuBar->Append(fileMenu, _("&File"));
    AppendMacWindowMenu(menuBar);
    SetMenuBar(menuBar);
    Bind(wxEVT_MENU, &ScanFrame::OnExitMenu, this, wxID_EXIT);
}

void ScanFrame::CreateProgressView() {
    m_progressView = new wxPanel(this, wxID_ANY);
    auto* sizer = new wxBoxSizer(wxVERTICAL);
    sizer->AddStretchSpacer();
    wxString initialStatus = _("Preparing to scan...");
    if (m_elevated) initialStatus = GetAuthorizationPrompt();
    m_statusText = new wxStaticText(m_progressView, wxID_ANY, initialStatus,
                                    wxDefaultPosition, wxDefaultSize,
                                    wxST_NO_AUTORESIZE | wxST_ELLIPSIZE_END);
    sizer->Add(m_statusText, 0, wxEXPAND | wxLEFT | wxRIGHT, 24);
    m_gauge = new wxGauge(m_progressView, wxID_ANY, 100);
    m_gauge->SetName(_("Scan progress"));
    m_gauge->SetToolTip(_("Scan progress"));
    sizer->Add(m_gauge, 0, wxEXPAND | wxALL, 24);
    m_pathText = new wxStaticText(m_progressView, wxID_ANY, " ", wxDefaultPosition,
                                  wxDefaultSize,
                                  wxST_NO_AUTORESIZE | wxST_ELLIPSIZE_MIDDLE);
    sizer->Add(m_pathText, 0, wxEXPAND | wxLEFT | wxRIGHT, 24);
    sizer->AddStretchSpacer();
    auto* buttons = new wxBoxSizer(wxHORIZONTAL);
    buttons->AddStretchSpacer();
    m_cancelButton = new wxButton(m_progressView, ID_CANCEL, _("Cancel"));
    m_cancelButton->SetToolTip(_("Cancel the current scan"));
    buttons->Add(m_cancelButton, 0, wxALL, 12);
    sizer->Add(buttons, 0, wxEXPAND);
    m_progressView->SetSizer(sizer);

    auto* frameSizer = new wxBoxSizer(wxVERTICAL);
    frameSizer->Add(m_progressView, 1, wxEXPAND);
    SetSizer(frameSizer);

    m_cancelButton->Bind(wxEVT_BUTTON, &ScanFrame::OnCancel, this);
}

void ScanFrame::DestroyProgressView() {
    if (!m_progressView) return;
    if (wxSizer* sizer = GetSizer()) sizer->Detach(m_progressView);
    m_progressView->Destroy();
    m_progressView = nullptr;
    m_gauge = nullptr;
    m_statusText = nullptr;
    m_pathText = nullptr;
    m_cancelButton = nullptr;
}

void ScanFrame::DestroyResultsPanel() {
    if (!m_panel) return;
    if (wxSizer* sizer = GetSizer()) sizer->Detach(m_panel);
    m_panel->Destroy();
    m_panel = nullptr;
}

void ScanFrame::StartScan() {
    if (m_scanner && m_scanner->IsRunning()) return;
    m_cancelling = false;
    m_dbPath = wxFileName::CreateTempFileName(
        wxStandardPaths::Get().GetTempDir() + wxFileName::GetPathSeparator() +
        "medu-scan-");
    if (m_dbPath.IsEmpty()) {
        wxLogError("Failed to create a temporary database file.");
        ShowScanFailure(_("Failed to create a temporary database file."));
        return;
    }
    if (!m_scanner) {
        if (m_elevated)
            m_scanner = std::make_unique<ElevatedScanner>();
        else
            m_scanner = std::make_unique<DiskScanner>();
    }
    if (m_elevated) {
        static_cast<ElevatedScanner*>(m_scanner.get())->SetAuthorizationPrompt(
            GetAuthorizationPrompt());
    }
    m_scanner->SetProgressCallback([this](const ScanProgress& progress) {
        auto* event = new wxThreadEvent(EVT_SCAN_PROGRESS);
        event->SetPayload(progress);
        wxQueueEvent(this, event);
    });
    m_scanner->SetFinishedCallback([this](const ScanResult& result) {
        auto* event = new wxThreadEvent(EVT_SCAN_FINISHED);
        event->SetPayload(result);
        wxQueueEvent(this, event);
    });
    m_scanner->Start(m_rootPath, m_dbPath);
    m_cancelButton->SetFocus();
}

void ScanFrame::OnScanProgress(wxThreadEvent& event) {
    if (!m_progressView || m_cancelling) return;
    const ScanProgress progress = event.GetPayload<ScanProgress>();
    switch (progress.phase) {
        case ScanPhase::Saving:
            m_statusText->SetLabel(_("Saving results..."));
            m_pathText->SetLabel(" ");
            break;
        case ScanPhase::Indexing:
            m_statusText->SetLabel(_("Building index..."));
            m_pathText->SetLabel(" ");
            break;
        case ScanPhase::Scanning:
            m_statusText->SetLabel(wxString::Format(
                _("Scanned: %s, %s files"), FormatSize(progress.totals.disk_bytes),
                FormatCount(progress.totals.files)));
            m_pathText->SetLabel(progress.current_path.empty()
                                     ? wxString(" ")
                                     : wxString::FromUTF8(progress.current_path));
            break;
    }
    m_gauge->Pulse();
}

void ScanFrame::CancelScan() {
    if (m_cancelling) return;
    m_cancelling = true;
    if (m_scanner) m_scanner->Cancel();
    if (m_cancelButton) m_cancelButton->Disable();
    if (m_statusText) {
        const bool waitingForAuthorization =
            m_elevated && m_scanner && m_scanner->IsRunning() &&
            !static_cast<ElevatedScanner*>(m_scanner.get())->HasReportedProgress();
        m_statusText->SetLabel(
            waitingForAuthorization
                ? _("Close the administrator permission dialog to cancel the scan.")
                : _("Cancelling..."));
    }
    if (m_pathText) m_pathText->SetLabel(" ");
}

void ScanFrame::OnCancel(wxCommandEvent&) { CancelScan(); }

void ScanFrame::OnScanFinished(wxThreadEvent& event) {
    if (IsBeingDeleted()) return;
    const ScanResult result = event.GetPayload<ScanResult>();
    m_cancelling = false;
    if (result.cancelled) {
        if (RestorePreviousResults()) return;
        Close();
        return;
    }
    if (!result.success) {
        if (RestorePreviousResults()) return;
        ShowScanFailure(wxString::FromUTF8(result.error_message));
        return;
    }
    m_lastRemovedPath.Clear();
    ShowResults(result.totals);
}

wxString ScanFrame::GetAuthorizationPrompt() const {
    return m_fallbackDbPath.IsEmpty()
        ? _("Administrator privileges are required to scan the selected disk.")
        : _("Administrator privileges are required to update the scan results.");
}

void ScanFrame::ShowScanFailure(const wxString& message) {
    wxMessageBox(message, _("Scan failed"), wxOK | wxICON_ERROR, this);
    Close();
}

bool ScanFrame::RestorePreviousResults() {
    if (m_fallbackDbPath.IsEmpty()) return false;
    const wxString failedDbPath = m_dbPath;
    m_dbPath = m_fallbackDbPath;
    m_fallbackDbPath.Clear();
    if (!failedDbPath.IsEmpty()) wxRemoveFile(failedDbPath);
    ShowResults(m_fallbackTotals);
    return true;
}

void ScanFrame::ShowResults(const ScanTotals& totals) {
    m_lastTotals = totals;
    if (m_statusText) {
        m_statusText->SetLabel(_("Preparing results..."));
        m_statusText->Update();
    }
    if (m_pathText) {
        m_pathText->SetLabel(" ");
        m_pathText->Update();
    }
    m_panel = new ScanPanel(this, m_dbPath, totals);
    if (!m_panel->IsOk()) {
        ShowScanFailure(_("Failed to open the scan database."));
        return;
    }
    m_panel->SetRefreshCallback([this] { CallAfter(&ScanFrame::RestartScan); });
    m_panel->SetRemovedCallback([this](const wxString& path, bool toTrash) {
        m_lastRemovedPath = path;
        m_lastRemovedWasTrash = toTrash;
    });
    m_panel->SetStaleItem(m_lastRemovedPath, m_lastRemovedWasTrash);
    DestroyProgressView();
    auto* sizer = new wxBoxSizer(wxVERTICAL);
    sizer->Add(m_panel, 1, wxEXPAND);
    SetSizer(sizer);
    SetTitle(wxString::Format(_("Scan results - %s"), m_rootPath));
    SetMinSize(wxSize(800, 600));
    SetSize(wxSize(1000, 700));
    Centre(wxBOTH);
    Layout();
    m_panel->FocusResults();
    if (!m_fallbackDbPath.IsEmpty()) {
        wxRemoveFile(m_fallbackDbPath);
        m_fallbackDbPath.Clear();
        m_fallbackTotals = {};
    }
}

void ScanFrame::RestartScan() {
    if (m_scanner && m_scanner->IsRunning()) return;
    m_fallbackDbPath = m_dbPath;
    m_fallbackTotals = m_lastTotals;
    m_dbPath.Clear();
    DestroyResultsPanel();
    CreateProgressView();
    SetTitle(wxString::Format(_("Scanning %s"), m_rootPath));
    StartScan();
}

void ScanFrame::OnExitMenu(wxCommandEvent&) {
    if (Close(false)) wxExit();
}

void ScanFrame::OnCloseWindow(wxCloseEvent& event) {
    if (m_elevated && m_scanner && m_scanner->IsRunning() &&
        static_cast<ElevatedScanner*>(m_scanner.get())->HasReportedProgress()) {
        CancelScan();
        event.Veto();
        return;
    }
    if (m_scanner) m_scanner->Cancel();
    if (wxWindow* parent = GetParent()) parent->Raise();
    event.Skip();
}
