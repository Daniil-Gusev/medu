#include "core/elevated_scanner.h"

#include <wx/filename.h>
#include <wx/log.h>
#include <wx/translation.h>

#include <fstream>
#include <sstream>
#include <string>

#include "core/elevated_helper.h"

namespace {

std::string ToUtf8(const wxString& text) {
    return std::string(text.ToUTF8());
}

}

ElevatedScanner::ElevatedScanner() {
    m_timer.SetOwner(this);
    Bind(wxEVT_TIMER, &ElevatedScanner::OnTimer, this, m_timer.GetId());
    Bind(wxEVT_END_PROCESS, &ElevatedScanner::OnProcessEnded, this);
}

ElevatedScanner::~ElevatedScanner() {
    m_timer.Stop();
    if (m_running) CreateCancelMarker();
    if (m_process) {
        m_process->Detach();
        m_process = nullptr;
    }
    if (!m_running) CleanupFiles();
}

void ElevatedScanner::Start(const wxString& rootPath,
                            const wxString& databasePath) {
    if (m_running) return;
    if (m_process) {
        m_process->Detach();
        m_process = nullptr;
    }
    m_rootPath = rootPath;
    m_databasePath = databasePath;
    m_progressPath = databasePath + ".progress";
    m_cancelPath = databasePath + ".cancel";
    m_cancelled = false;
    m_hasProgress = false;
    {
        wxLogNull silence;
        wxRemoveFile(m_progressPath);
        wxRemoveFile(m_cancelPath);
    }
    {
        std::ofstream output(ToUtf8(m_progressPath), std::ios::binary);
        if (!output) {
            ScanResult result;
            result.error_message = ToUtf8(_("Failed to create the scan progress file."));
            if (m_finishedCallback) m_finishedCallback(result);
            return;
        }
    }
    wxString error;
    if (!LaunchHelper(&error)) {
        CleanupFiles();
        ScanResult result;
        result.error_message = ToUtf8(error);
        if (m_finishedCallback) m_finishedCallback(result);
        return;
    }
    m_running = true;
    m_timer.Start(200);
}

void ElevatedScanner::Cancel() {
    if (!m_running) return;
    m_cancelled = true;
    CreateCancelMarker();
}

bool ElevatedScanner::IsRunning() const { return m_running; }

void ElevatedScanner::CreateCancelMarker() {
    if (m_cancelPath.IsEmpty()) return;
    std::ofstream output(ToUtf8(m_cancelPath), std::ios::binary);
}

bool ElevatedScanner::LaunchHelper(wxString* error) {
    const wxString helper = elevated_helper::ExecutablePath();
    if (!wxFileName::FileExists(helper)) {
        *error = wxString::Format(_("The administrator helper was not found: %s"),
                                  helper);
        return false;
    }

    m_process = new wxProcess(this);
    const long pid = elevated_helper::Run(
        {"scan", m_rootPath, m_databasePath, m_progressPath, m_cancelPath},
        m_process, m_authorizationPrompt);
    if (pid == 0) {
        delete m_process;
        m_process = nullptr;
        *error = _("Failed to start the administrator scan helper.");
        return false;
    }
    m_pid = pid;
    return true;
}

ElevatedScanner::HelperState ElevatedScanner::ReadState() const {
    HelperState state;
    std::ifstream input(ToUtf8(m_progressPath), std::ios::binary);
    std::string line;
    while (std::getline(input, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.size() < 2) continue;
        if (line[0] == 'P') {
            std::istringstream stream(line.substr(2));
            int phase = 0;
            int64_t files = 0;
            int64_t directories = 0;
            int64_t bytes = 0;
            if (stream >> phase >> files >> directories >> bytes) {
                std::string currentPath;
                std::getline(stream, currentPath);
                if (!currentPath.empty() && currentPath.front() == ' ')
                    currentPath.erase(0, 1);
                state.hasProgress = true;
                state.progress.phase = static_cast<ScanPhase>(phase);
                state.progress.totals.files = files;
                state.progress.totals.directories = directories;
                state.progress.totals.disk_bytes = bytes;
                state.progress.current_path = currentPath;
            }
        } else if (line[0] == 'R') {
            std::istringstream stream(line.substr(2));
            int success = 0;
            int cancelled = 0;
            int64_t files = 0;
            int64_t directories = 0;
            int64_t bytes = 0;
            if (stream >> success >> cancelled >> files >> directories >> bytes) {
                state.hasResult = true;
                state.result.success = success != 0;
                state.result.cancelled = cancelled != 0;
                state.result.totals.files = files;
                state.result.totals.directories = directories;
                state.result.totals.disk_bytes = bytes;
            }
        } else if (line[0] == 'E' && line.size() > 2) {
            state.error = line.substr(2);
        }
    }
    if (state.hasResult)
        state.result.error_message = state.error;
    return state;
}

void ElevatedScanner::CleanupFiles() {
    wxLogNull silence;
    if (!m_progressPath.IsEmpty()) wxRemoveFile(m_progressPath);
    if (!m_cancelPath.IsEmpty()) wxRemoveFile(m_cancelPath);
    m_progressPath.Clear();
    m_cancelPath.Clear();
}

void ElevatedScanner::OnTimer(wxTimerEvent&) {
    if (!m_running) {
        m_timer.Stop();
        return;
    }
    const HelperState state = ReadState();
    if (state.hasProgress) m_hasProgress = true;
    if (state.hasProgress && m_progressCallback)
        m_progressCallback(state.progress);
}

void ElevatedScanner::OnProcessEnded(wxProcessEvent& event) {
    if (event.GetPid() != static_cast<int>(m_pid)) return;
    m_timer.Stop();
    const HelperState state = ReadState();
    ScanResult result;
    if (state.hasResult) {
        result = state.result;
    } else if (m_cancelled ||
               event.GetExitCode() == elevated_helper::AuthorizationCancelledExitCode) {
        result.cancelled = true;
    } else {
        result.error_message = ToUtf8(wxString::Format(
            _("The administrator scan helper ended unexpectedly (exit code %d)."),
            event.GetExitCode()));
    }
    if (m_cancelled && !result.success) result.cancelled = true;
    m_running = false;
    m_pid = 0;
    if (m_process) {
        m_process->Detach();
        delete m_process;
        m_process = nullptr;
    }
    CleanupFiles();
    if (m_finishedCallback) m_finishedCallback(result);
}
