#include "ui/mainframe.h"

#include <wx/aboutdlg.h>
#include <wx/app.h>
#include <wx/event.h>
#include <wx/sizer.h>
#include <wx/translation.h>

#include "ui/mainpanel.h"
#include "ui/scanframe.h"
#include "version.h"

MainFrame::MainFrame(const wxString& title) : AppFrame(nullptr, wxID_ANY, title) {
    CreateMenu();
    CreateMainPanel();
    EnablePersistence();
}

void MainFrame::CreateMenu() {
    auto* menuBar = new wxMenuBar();
    menuBar->Append(CreateFileMenu(), _("&File"));
    menuBar->Append(CreateViewMenu(), _("&View"));
    AppendMacWindowMenu(menuBar);
    menuBar->Append(CreateHelpMenu(), _("&Help"));
    SetMenuBar(menuBar);
}

wxMenu* MainFrame::CreateFileMenu() {
    auto* fileMenu = new wxMenu();
#ifdef __WXMAC__
    SetupStandardClose(fileMenu);
#endif
    fileMenu->Append(wxID_EXIT, "");
    Bind(wxEVT_MENU, &MainFrame::OnExit, this, wxID_EXIT);
    return fileMenu;
}

wxMenu* MainFrame::CreateViewMenu() {
    auto* viewMenu = new wxMenu();
#ifndef __WXMAC__
    viewMenu->AppendCheckItem(ID_TOGGLE_FULLSCREEN, _("Full Screen\tF11"));
    Bind(wxEVT_MENU, &MainFrame::OnToggleFullScreen, this, ID_TOGGLE_FULLSCREEN);
    Bind(wxEVT_FULLSCREEN, &MainFrame::OnFullScreenChanged, this);
#endif
    return viewMenu;
}

wxMenu* MainFrame::CreateHelpMenu() {
    auto* helpMenu = new wxMenu();
    helpMenu->Append(wxID_ABOUT, "");
    Bind(wxEVT_MENU, &MainFrame::OnAbout, this, wxID_ABOUT);
    return helpMenu;
}

void MainFrame::CreateMainPanel() {
    auto* frameSizer = new wxBoxSizer(wxVERTICAL);
    auto* mainContent = new MainPanel(this);
    mainContent->SetScanRequestedCallback([this](const wxString& path, bool elevated) {
        auto* frame = new ScanFrame(this, path, elevated);
        frame->Show();
        frame->Raise();
        frame->StartScan();
    });
    frameSizer->Add(mainContent, 1, wxEXPAND);
    SetSizer(frameSizer);
    frameSizer->SetSizeHints(this);
}

void MainFrame::OnExit(wxCommandEvent&) {
    if (Close(false)) wxExit();
}

void MainFrame::OnAbout(wxCommandEvent&) {
    wxAboutDialogInfo info;
    info.SetName(wxGetTranslation(APP_NAME));
    info.SetVersion(APP_VERSION, APP_REVISION);
    info.SetDescription(wxGetTranslation(APP_DESCRIPTION));
    info.SetCopyright(wxGetTranslation(APP_COPYRIGHT));
    wxAboutBox(info, this);
}

#ifndef __WXMAC__
void MainFrame::OnToggleFullScreen(wxCommandEvent&) {
    ShowFullScreen(!IsFullScreen());
}

void MainFrame::OnFullScreenChanged(wxFullScreenEvent& event) {
    if (auto* menuBar = GetMenuBar())
        menuBar->Check(ID_TOGGLE_FULLSCREEN, event.IsFullScreen());
    event.Skip();
}
#endif
