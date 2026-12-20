#include <wx/listctrl.h>

#include <utility>

#include "ui/list_view.h"

namespace {

class ListCtrlView : public IListView {
public:
    explicit ListCtrlView(wxWindow* parent) {
        m_list = new wxListCtrl(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                                wxLC_REPORT | wxLC_SINGLE_SEL);
        m_list->Bind(wxEVT_LIST_ITEM_SELECTED, &ListCtrlView::OnSelectionChanged, this);
        m_list->Bind(wxEVT_LIST_ITEM_DESELECTED, &ListCtrlView::OnSelectionChanged, this);
        m_list->Bind(wxEVT_LIST_ITEM_FOCUSED, &ListCtrlView::OnSelectionChanged, this);
    }

    ~ListCtrlView() override {
        m_list->Unbind(wxEVT_LIST_ITEM_SELECTED, &ListCtrlView::OnSelectionChanged, this);
        m_list->Unbind(wxEVT_LIST_ITEM_DESELECTED, &ListCtrlView::OnSelectionChanged, this);
        m_list->Unbind(wxEVT_LIST_ITEM_FOCUSED, &ListCtrlView::OnSelectionChanged, this);
    }

    wxWindow* GetWindow() override { return m_list; }

    void AddColumn(const wxString& title, wxAlignment align, int width) override {
        m_list->AppendColumn(title,
                             align == wxALIGN_RIGHT ? wxLIST_FORMAT_RIGHT
                                                    : wxLIST_FORMAT_LEFT,
                             width);
    }

    void Clear() override { m_list->DeleteAllItems(); }

    void AppendRow(const std::vector<wxString>& cells) override {
        if (cells.empty()) return;
        const long row = m_list->InsertItem(m_list->GetItemCount(), cells.front());
        for (size_t i = 1; i < cells.size(); ++i)
            m_list->SetItem(row, static_cast<int>(i), cells[i]);
    }

    int GetSelectedRow() const override {
        return static_cast<int>(
            m_list->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED));
    }

    void SetSelectionChangedCallback(Callback callback) override {
        m_onSelectionChanged = std::move(callback);
    }

private:
    void OnSelectionChanged(wxListEvent&) {
        if (m_onSelectionChanged) m_onSelectionChanged();
    }

    wxListCtrl* m_list = nullptr;
    Callback m_onSelectionChanged;
};

}

std::unique_ptr<IListView> CreateListView(wxWindow* parent) {
    return std::make_unique<ListCtrlView>(parent);
}
