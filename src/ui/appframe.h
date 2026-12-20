#pragma once

#include <wx/frame.h>
#include <wx/menu.h>

class AppFrame : public wxFrame {
public:
    AppFrame(wxWindow* parent, wxWindowID id, const wxString& title,
             const wxPoint& pos = wxDefaultPosition,
             const wxSize& size = wxDefaultSize);

protected:
    void SetupStandardClose(wxMenu* fileMenu);
    void AppendMacWindowMenu(wxMenuBar* menuBar);
    void EnablePersistence();

private:
    void OnCloseMenu(wxCommandEvent& event);
    void OnCloseWindow(wxCloseEvent& event);

    bool m_persistenceEnabled = false;
};
