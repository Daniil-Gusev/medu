#pragma once

#include <wx/button.h>
#include <wx/checkbox.h>
#include <wx/listbox.h>
#include <wx/panel.h>
#include <wx/windowid.h>

#include <functional>
#include <utility>

class MainPanel : public wxPanel {
public:
    using ScanRequestedCallback = std::function<void(const wxString& path, bool elevated)>;

    MainPanel(wxWindow* parent);

    void SetScanRequestedCallback(ScanRequestedCallback callback) {
        m_scanRequested = std::move(callback);
    }

private:
    void SetupUI();
    void BindEvents();
    void ReloadDrives();
    void UpdateAnalyzeButton();
    void RequestScan(const wxString& path);
    wxString GetSelectedPath() const;
    void OnRefresh(wxCommandEvent& event);
    void OnBrowse(wxCommandEvent& event);
    void OnAnalyze(wxCommandEvent& event);
    void OnDriveSelected(wxCommandEvent& event);
    void OnDriveActivated(wxCommandEvent& event);

    wxListBox* m_drives = nullptr;
    wxButton* m_analyzeButton = nullptr;
    wxCheckBox* m_elevatedCheckBox = nullptr;
    ScanRequestedCallback m_scanRequested;

    inline static wxWindowID ID_REFRESH = wxNewId();
    inline static wxWindowID ID_BROWSE = wxNewId();
    inline static wxWindowID ID_ANALYZE = wxNewId();
};
