#include "ui/mainpanel.h"

#include <wx/dirdlg.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/translation.h>

#include "core/drive_info.h"

MainPanel::MainPanel(wxWindow* parent) : wxPanel(parent, wxID_ANY) {
    SetupUI();
    BindEvents();
    ReloadDrives();
}

void MainPanel::SetupUI() {
    auto* sizer = new wxBoxSizer(wxVERTICAL);
    sizer->Add(new wxStaticText(this, wxID_ANY,
                                _("Select a drive or choose a folder to analyze:")),
               0, wxEXPAND | wxALL, 12);
    m_drives = new wxListBox(this, wxID_ANY, wxDefaultPosition, wxDefaultSize, 0,
                             nullptr, wxLB_SINGLE);
    m_drives->SetToolTip(_("Select a drive or choose a folder to analyze:"));
    sizer->Add(m_drives, 1, wxEXPAND | wxLEFT | wxRIGHT, 12);
    m_elevatedCheckBox = new wxCheckBox(
        this, wxID_ANY, _("Run with administrator privileges"));
    m_elevatedCheckBox->SetToolTip(_(
        "Run the scan with administrator privileges. The system may ask for confirmation again when the scan or its results are refreshed."));
    sizer->Add(m_elevatedCheckBox, 0, wxLEFT | wxRIGHT | wxBOTTOM, 12);
    auto* buttons = new wxBoxSizer(wxHORIZONTAL);
    auto* refreshButton = new wxButton(this, ID_REFRESH, _("Refresh"));
    refreshButton->SetToolTip(_("Refresh the list of available drives and folders"));
    auto* browseButton = new wxButton(this, ID_BROWSE, _("Browse Folder..."));
    browseButton->SetToolTip(_("Choose a folder to analyze"));
    m_analyzeButton = new wxButton(this, ID_ANALYZE, _("Analyze"));
    m_analyzeButton->SetToolTip(_("Scan the selected drive or folder"));
    buttons->Add(refreshButton, 0, wxALL, 12);
    buttons->Add(browseButton, 0, wxALL, 12);
    buttons->AddStretchSpacer();
    buttons->Add(m_analyzeButton, 0, wxALL, 12);
    sizer->Add(buttons, 0, wxEXPAND);
    SetSizer(sizer);
}

void MainPanel::BindEvents() {
    Bind(wxEVT_BUTTON, &MainPanel::OnRefresh, this, ID_REFRESH);
    Bind(wxEVT_BUTTON, &MainPanel::OnBrowse, this, ID_BROWSE);
    Bind(wxEVT_BUTTON, &MainPanel::OnAnalyze, this, ID_ANALYZE);
    m_drives->Bind(wxEVT_LISTBOX, &MainPanel::OnDriveSelected, this);
    m_drives->Bind(wxEVT_LISTBOX_DCLICK, &MainPanel::OnDriveActivated, this);
}

void MainPanel::ReloadDrives() {
    m_drives->Clear();
    for (const DriveInfo& drive : DriveEnumerator::GetAvailableDrives())
        m_drives->Append(drive.name, new wxStringClientData(drive.path));
    if (m_drives->GetCount() > 0) m_drives->SetSelection(0);
    UpdateAnalyzeButton();
}

void MainPanel::UpdateAnalyzeButton() {
    m_analyzeButton->Enable(!GetSelectedPath().IsEmpty());
}

wxString MainPanel::GetSelectedPath() const {
    const int selection = m_drives->GetSelection();
    if (selection == wxNOT_FOUND) return wxEmptyString;
    auto* data = static_cast<wxStringClientData*>(
        m_drives->GetClientObject(static_cast<unsigned int>(selection)));
    return data ? data->GetData() : wxString();
}

void MainPanel::RequestScan(const wxString& path) {
    if (path.IsEmpty() || !m_scanRequested) return;
    m_scanRequested(path, m_elevatedCheckBox && m_elevatedCheckBox->GetValue());
}

void MainPanel::OnRefresh(wxCommandEvent&) { ReloadDrives(); }

void MainPanel::OnBrowse(wxCommandEvent&) {
    wxDirDialog dialog(this, _("Choose a folder to analyze"),
                       DriveEnumerator::GetDefaultBrowsePath(),
                       wxDD_DEFAULT_STYLE | wxDD_DIR_MUST_EXIST);
    if (dialog.ShowModal() == wxID_OK) RequestScan(dialog.GetPath());
}

void MainPanel::OnAnalyze(wxCommandEvent&) { RequestScan(GetSelectedPath()); }

void MainPanel::OnDriveSelected(wxCommandEvent&) { UpdateAnalyzeButton(); }

void MainPanel::OnDriveActivated(wxCommandEvent&) {
    RequestScan(GetSelectedPath());
}
