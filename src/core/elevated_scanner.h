#pragma once

#include <wx/event.h>
#include <wx/process.h>
#include <wx/timer.h>

#include <string>

#include "core/scanner.h"

class ElevatedScanner : public wxEvtHandler, public IScanner {
public:
    ElevatedScanner();
    ~ElevatedScanner() override;

    void SetAuthorizationPrompt(const wxString& prompt) {
        m_authorizationPrompt = prompt;
    }

    void Start(const wxString& rootPath, const wxString& databasePath) override;
    void Cancel() override;
    bool IsRunning() const override;
    bool HasReportedProgress() const { return m_hasProgress; }

private:
    struct HelperState {
        bool hasProgress = false;
        ScanProgress progress;
        bool hasResult = false;
        ScanResult result;
        std::string error;
    };

    bool LaunchHelper(wxString* error);
    void CreateCancelMarker();
    HelperState ReadState() const;
    void CleanupFiles();
    void OnTimer(wxTimerEvent& event);
    void OnProcessEnded(wxProcessEvent& event);

    wxTimer m_timer;
    wxProcess* m_process = nullptr;
    long m_pid = 0;
    bool m_running = false;
    bool m_cancelled = false;
    bool m_hasProgress = false;
    wxString m_rootPath;
    wxString m_databasePath;
    wxString m_progressPath;
    wxString m_cancelPath;
    wxString m_authorizationPrompt;
};
