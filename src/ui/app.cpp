#include "ui/app.h"

#include <wx/filename.h>
#include <wx/image.h>
#include <wx/log.h>
#include <wx/msgdlg.h>
#include <wx/stdpaths.h>
#include <wx/translation.h>
#include <wx/uilocale.h>
#include <wx/utils.h>
#include <wx/icon.h>

#include <exception>
#include <memory>

#include "ui/mainframe.h"
#include "version.h"

wxIMPLEMENT_APP(App);

bool App::OnInit() {
    if (!wxApp::OnInit()) return false;
    SetAppName(APP_NAME);
    SetVendorName(APP_VENDOR);
    SetupLocalization();
    m_instanceChecker = std::make_unique<wxSingleInstanceChecker>();
    const wxString lockName =
        wxString::Format("%s-%s", GetAppName(), wxGetUserId());
    if (m_instanceChecker->Create(lockName) &&
        m_instanceChecker->IsAnotherRunning()) {
        wxMessageBox(
            wxString::Format(_("Application '%s' is already running."), GetAppName()),
            _("Error"), wxOK | wxICON_INFORMATION);
        return false;
    }
    if (!SetupLogging()) return false;
#ifdef __WXMAC__
    SetExitOnFrameDelete(false);
    Bind(wxEVT_ACTIVATE_APP, &App::OnActivate, this);
#endif
    wxInitAllImageHandlers();
    wxLogVerbose("%s %s (%s) started.", APP_NAME, APP_VERSION, APP_REVISION);
    CreateMainWindow();
    return true;
}

void App::SetupLocalization() {
    wxUILocale::UseDefault();
    auto* tr = new wxTranslations();
    wxTranslations::Set(tr);
    wxFileName exePath(wxStandardPaths::Get().GetExecutablePath());
    const wxString baseDir = exePath.GetPath();
#ifdef __WXMSW__
    const wxString localeDir = baseDir + wxFILE_SEP_PATH + "locale";
#else
    const wxString localeDir = baseDir + wxFILE_SEP_PATH + ".." + wxFILE_SEP_PATH +
                               "share" + wxFILE_SEP_PATH + "locale";
#endif
    wxFileTranslationsLoader::AddCatalogLookupPathPrefix(localeDir);
    tr->AddCatalog(APP_NAME);
    tr->AddCatalog("wxstd");
}

bool App::SetupLogging() {
    delete wxLog::SetActiveTarget(new wxLogStderr());
    wxLog::SetVerbose(true);
    const wxString dataDir = wxStandardPaths::Get().GetUserDataDir();
    if (!wxFileName::Mkdir(dataDir, wxS_DIR_DEFAULT, wxPATH_MKDIR_FULL)) {
        wxLogError("Directory '%s' couldn't be created", dataDir);
        wxMessageBox(wxString::Format(_("Directory '%s' couldn't be created"), dataDir),
                     _("Error"), wxICON_ERROR);
        return false;
    }
    const wxString logPath = dataDir + wxFILE_SEP_PATH + GetAppName() + ".log";
    if (!m_logFile.Open(logPath, "a")) {
        wxLogError("Failed to open '%s' for writing", logPath);
        wxMessageBox(wxString::Format(_("Failed to open '%s' for writing"), logPath),
                     _("Warning"), wxICON_WARNING);
        return true;
    }
    delete wxLog::SetActiveTarget(new wxLogStderr(m_logFile.fp()));
    return true;
}

void App::CreateMainWindow() {
    MainFrame* frame = new MainFrame(GetAppName());
    SetTopWindow(frame);
    frame->Show(true);
    frame->Raise();
    frame->SetFocus();
}

wxIcon App::GetAppIcon() {
    wxIcon icon;
#ifdef __WXMSW__
    icon = wxICON(MAINICON);
#else
#ifdef __WXMAC__
    const wxString iconDir = wxStandardPaths::Get().GetResourcesDir();
#else
    const wxFileName exePath(wxStandardPaths::Get().GetExecutablePath());
    const wxString iconDir = exePath.GetPath() + wxFILE_SEP_PATH + ".." +
                             wxFILE_SEP_PATH + "share" + wxFILE_SEP_PATH +
                             "icons" + wxFILE_SEP_PATH + "hicolor" +
                             wxFILE_SEP_PATH + "32x32" + wxFILE_SEP_PATH + "apps";
#endif
    const wxFileName iconPath(iconDir, wxString::FromUTF8(APP_NAME) + ".png");
    if (iconPath.FileExists())
        icon.LoadFile(iconPath.GetFullPath(), wxBITMAP_TYPE_PNG);
#endif
    return icon;
}

bool App::OnExceptionInMainLoop() {
    try {
        throw;
    } catch (const std::exception& e) {
        const wxString msg = e.what();
        wxLogError("Unhandled exception: %s", msg);
        wxMessageBox(wxString::Format(_("Unhandled exception: %s"), msg), _("Error"),
                     wxICON_ERROR);
    } catch (...) {
        wxLogError("Unknown unhandled exception");
        wxMessageBox(_("Unknown exception"), _("Error"), wxICON_ERROR);
    }
    return false;
}

void App::OnUnhandledException() { OnExceptionInMainLoop(); }

#ifdef __WXMAC__
void App::OnActivate(wxActivateEvent& event) {
    if (event.GetActive() && !GetTopWindow()) CreateMainWindow();
    event.Skip();
}
#endif
