#pragma once

#include <wx/event.h>
#include <wx/windowid.h>

#include "ui/appframe.h"

class MainFrame : public AppFrame {
public:
    MainFrame(const wxString& title);

private:
    void CreateMenu();
    wxMenu* CreateFileMenu();
    wxMenu* CreateViewMenu();
    wxMenu* CreateHelpMenu();
    void CreateMainPanel();
    void OnAbout(wxCommandEvent& event);
    void OnExit(wxCommandEvent& event);
#ifndef __WXMAC__
    void OnToggleFullScreen(wxCommandEvent& event);
    void OnFullScreenChanged(wxFullScreenEvent& event);
    inline static wxWindowID ID_TOGGLE_FULLSCREEN = wxNewId();
#endif
};
