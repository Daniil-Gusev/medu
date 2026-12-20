#include <wx/dataview.h>
#include <wx/translation.h>

#include <unordered_map>
#include <utility>
#include <vector>

#include "ui/format.h"
#include "ui/tree_view.h"

namespace {

struct ItemData {
    wxDataViewItem item;
    ScanNode node;
    std::vector<int64_t> children;
    bool loaded = false;
};

class DataViewTreeView : public ITreeView {
public:
    explicit DataViewTreeView(wxWindow* parent) {
        m_tree = new wxDataViewTreeCtrl(parent, wxID_ANY, wxDefaultPosition,
                                        wxDefaultSize, wxDV_NO_HEADER);
        m_tree->Bind(wxEVT_DATAVIEW_ITEM_EXPANDING,
                     &DataViewTreeView::OnExpanding, this);
        m_tree->Bind(wxEVT_DATAVIEW_SELECTION_CHANGED,
                     &DataViewTreeView::OnSelectionChanged, this);
        m_tree->Bind(wxEVT_DATAVIEW_ITEM_START_EDITING,
                     &DataViewTreeView::OnStartEditing, this);
    }

    ~DataViewTreeView() override {
        m_tree->Unbind(wxEVT_DATAVIEW_ITEM_EXPANDING,
                       &DataViewTreeView::OnExpanding, this);
        m_tree->Unbind(wxEVT_DATAVIEW_SELECTION_CHANGED,
                       &DataViewTreeView::OnSelectionChanged, this);
        m_tree->Unbind(wxEVT_DATAVIEW_ITEM_START_EDITING,
                       &DataViewTreeView::OnStartEditing, this);
    }

    wxWindow* GetWindow() override { return m_tree; }

    void Clear() override {
        m_tree->DeleteAllItems();
        m_items.clear();
        m_reverseMap.clear();
    }

    TreeItem AddRoot(const ScanNode& node) override {
        const wxDataViewItem item =
            m_tree->AppendContainer(wxDataViewItem(nullptr), FormatTreeLabel(node));
        AddItem(node.id, item, node);
        AddPlaceholder(item, node);
        return TreeItem{node.id};
    }

    void SetChildren(TreeItem parent,
                     const std::vector<ScanNode>& children) override {
        const auto it = m_items.find(parent.id);
        if (it == m_items.end()) return;
        const wxDataViewItem parentId = it->second.item;
        ForgetChildren(parent.id);
        m_tree->DeleteChildren(parentId);
        std::vector<int64_t> childIds;
        childIds.reserve(children.size());
        for (const ScanNode& child : children) {
            wxDataViewItem item;
            if (child.type == NodeType::Directory)
                item = m_tree->AppendContainer(parentId, FormatTreeLabel(child));
            else
                item = m_tree->AppendItem(parentId, FormatTreeLabel(child));
            AddItem(child.id, item, child);
            AddPlaceholder(item, child);
            childIds.push_back(child.id);
        }
        ItemData& parentData = m_items.at(parent.id);
        parentData.children = std::move(childIds);
        parentData.loaded = true;
    }

    bool IsLoaded(TreeItem item) const override {
        const auto it = m_items.find(item.id);
        return it != m_items.end() && it->second.loaded;
    }

    void Expand(TreeItem item) override {
        const auto it = m_items.find(item.id);
        if (it != m_items.end()) m_tree->Expand(it->second.item);
    }

    void Select(TreeItem item) override {
        const auto it = m_items.find(item.id);
        if (it != m_items.end()) m_tree->Select(it->second.item);
    }

    const ScanNode* GetNode(TreeItem item) const override {
        const auto it = m_items.find(item.id);
        return it != m_items.end() ? &it->second.node : nullptr;
    }

    void SetExpandingCallback(Callback callback) override {
        m_onExpanding = std::move(callback);
    }

    void SetSelectionChangedCallback(Callback callback) override {
        m_onSelectionChanged = std::move(callback);
    }

private:
    void AddItem(int64_t id, const wxDataViewItem& item, const ScanNode& node) {
        m_items[id] = ItemData{item, node, {}, false};
        m_reverseMap[reinterpret_cast<uintptr_t>(item.GetID())] = id;
    }

    int64_t GetIdFromItem(const wxDataViewItem& item) const {
        if (!item.IsOk()) return 0;
        const auto it =
            m_reverseMap.find(reinterpret_cast<uintptr_t>(item.GetID()));
        return it != m_reverseMap.end() ? it->second : 0;
    }

    void AddPlaceholder(const wxDataViewItem& parent, const ScanNode& node) {
        if (node.type == NodeType::Directory && node.subdir_count > 0)
            m_tree->AppendItem(parent, _("Loading..."));
    }

    void ForgetChildren(int64_t parentId) {
        const auto it = m_items.find(parentId);
        if (it == m_items.end()) return;
        for (int64_t childId : it->second.children) {
            ForgetChildren(childId);
            const auto childIt = m_items.find(childId);
            if (childIt == m_items.end()) continue;
            m_reverseMap.erase(
                reinterpret_cast<uintptr_t>(childIt->second.item.GetID()));
            m_items.erase(childIt);
        }
        it->second.children.clear();
    }

    void OnExpanding(wxDataViewEvent& event) {
        if (!m_onExpanding) return;
        const int64_t id = GetIdFromItem(event.GetItem());
        if (id != 0) m_onExpanding(TreeItem{id});
    }

    void OnSelectionChanged(wxDataViewEvent& event) {
        if (!m_onSelectionChanged) return;
        const int64_t id = GetIdFromItem(event.GetItem());
        if (id != 0) m_onSelectionChanged(TreeItem{id});
    }

    void OnStartEditing(wxDataViewEvent& event) { event.Veto(); }

    wxDataViewTreeCtrl* m_tree = nullptr;
    std::unordered_map<int64_t, ItemData> m_items;
    std::unordered_map<uintptr_t, int64_t> m_reverseMap;
    Callback m_onExpanding;
    Callback m_onSelectionChanged;
};

}

std::unique_ptr<ITreeView> CreateTreeView(wxWindow* parent) {
    return std::make_unique<DataViewTreeView>(parent);
}
