#pragma once

#include <wx/app.h>
#include <wx/ffile.h>
#include <wx/snglinst.h>

#include <memory>

class App : public wxApp {
public:
    bool OnInit();
    void SetupLocalization();
    bool SetupLogging();
    void CreateMainWindow();
    bool OnExceptionInMainLoop();
    void OnUnhandledException();
    static wxIcon GetAppIcon();

private:
    std::unique_ptr<wxSingleInstanceChecker> m_instanceChecker;
    wxFFile m_logFile;
#ifdef __WXMAC__
    void OnActivate(wxActivateEvent& event);
#endif
};

wxDECLARE_APP(App);
