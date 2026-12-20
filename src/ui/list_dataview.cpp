#include <wx/dataview.h>
#include <wx/vector.h>

#include <utility>

#include "ui/list_view.h"

namespace {

class DataViewListView : public IListView {
public:
    explicit DataViewListView(wxWindow* parent) {
        m_list = new wxDataViewListCtrl(parent, wxID_ANY, wxDefaultPosition,
                                        wxDefaultSize, wxDV_ROW_LINES);
        m_list->Bind(wxEVT_DATAVIEW_SELECTION_CHANGED,
                     &DataViewListView::OnSelectionChanged, this);
    }

    ~DataViewListView() override {
        m_list->Unbind(wxEVT_DATAVIEW_SELECTION_CHANGED,
                       &DataViewListView::OnSelectionChanged, this);
    }

    wxWindow* GetWindow() override { return m_list; }

    void AddColumn(const wxString& title, wxAlignment align, int width) override {
        m_list->AppendTextColumn(title, wxDATAVIEW_CELL_INERT, width, align,
                                 wxDATAVIEW_COL_RESIZABLE);
    }

    void Clear() override { m_list->DeleteAllItems(); }

    void AppendRow(const std::vector<wxString>& cells) override {
        wxVector<wxVariant> values;
        for (const wxString& cell : cells) values.push_back(wxVariant(cell));
        m_list->AppendItem(values);
    }

    int GetSelectedRow() const override { return m_list->GetSelectedRow(); }

    void SetSelectionChangedCallback(Callback callback) override {
        m_onSelectionChanged = std::move(callback);
    }

private:
    void OnSelectionChanged(wxDataViewEvent&) {
        if (m_onSelectionChanged) m_onSelectionChanged();
    }

    wxDataViewListCtrl* m_list = nullptr;
    Callback m_onSelectionChanged;
};

}

std::unique_ptr<IListView> CreateListView(wxWindow* parent) {
    return std::make_unique<DataViewListView>(parent);
}
