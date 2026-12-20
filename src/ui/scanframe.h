#pragma once

#include <wx/button.h>
#include <wx/event.h>
#include <wx/frame.h>
#include <wx/gauge.h>
#include <wx/panel.h>
#include <wx/stattext.h>
#include <wx/string.h>
#include <wx/windowid.h>

#include <memory>

#include "core/scanner.h"
#include "ui/appframe.h"

class ScanPanel;

class ScanFrame : public AppFrame {
public:
    ScanFrame(wxWindow* parent, const wxString& rootPath, bool elevated = false);
    ~ScanFrame() override;

    void StartScan();

private:
    void CreateMenu();
    void CreateProgressView();
    void DestroyProgressView();
    void DestroyResultsPanel();
    void ShowResults(const ScanTotals& totals);
    void ShowScanFailure(const wxString& message);
    wxString GetAuthorizationPrompt() const;
    bool RestorePreviousResults();
    void RestartScan();
    void CancelScan();
    void OnScanProgress(wxThreadEvent& event);
    void OnScanFinished(wxThreadEvent& event);
    void OnCancel(wxCommandEvent& event);
    void OnExitMenu(wxCommandEvent& event);
    void OnCloseWindow(wxCloseEvent& event);

    wxString m_rootPath;
    wxString m_dbPath;
    wxString m_fallbackDbPath;
    ScanTotals m_lastTotals;
    ScanTotals m_fallbackTotals;
    wxString m_lastRemovedPath;
    bool m_lastRemovedWasTrash = false;
    std::unique_ptr<IScanner> m_scanner;
    ScanPanel* m_panel = nullptr;
    wxPanel* m_progressView = nullptr;
    wxGauge* m_gauge = nullptr;
    wxStaticText* m_statusText = nullptr;
    wxStaticText* m_pathText = nullptr;
    wxButton* m_cancelButton = nullptr;
    bool m_cancelling = false;
    bool m_elevated = false;

    inline static wxWindowID ID_CANCEL = wxNewId();
};
