#include "ui/appframe.h"

#include <wx/persist.h>
#include <wx/persist/toplevel.h>
#include <wx/translation.h>

#include "app.h"

AppFrame::AppFrame(wxWindow* parent, wxWindowID id, const wxString& title,
                   const wxPoint& pos, const wxSize& size)
    : wxFrame(parent, id, title, pos, size) {
    const wxIcon icon = App::GetAppIcon();
    if (icon.IsOk()) SetIcon(icon);
    Bind(wxEVT_CLOSE_WINDOW, &AppFrame::OnCloseWindow, this);
}

void AppFrame::SetupStandardClose(wxMenu* fileMenu) {
    fileMenu->Append(wxID_CLOSE, "");
    Bind(wxEVT_MENU, &AppFrame::OnCloseMenu, this, wxID_CLOSE);
}

void AppFrame::AppendMacWindowMenu(wxMenuBar* menuBar) {
#ifdef __WXMAC__
    menuBar->Append(new wxMenu(), _("&Window"));
#else
    wxUnusedVar(menuBar);
#endif
}

void AppFrame::EnablePersistence() {
    m_persistenceEnabled = true;
    if (!wxPersistenceManager::Get().RegisterAndRestore(this)) Fit();
}

void AppFrame::OnCloseMenu(wxCommandEvent&) { Close(false); }

void AppFrame::OnCloseWindow(wxCloseEvent& event) {
    if (m_persistenceEnabled) wxPersistenceManager::Get().SaveAndUnregister(this);
    event.Skip();
}
