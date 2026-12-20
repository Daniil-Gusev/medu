#include <wx/treectrl.h>

#include <unordered_map>
#include <utility>

#include "ui/format.h"
#include "ui/tree_view.h"

namespace {

struct NodeData : public wxTreeItemData {
    explicit NodeData(const ScanNode& value) : node(value) {}
    ScanNode node;
    bool loaded = false;
};

class TreeCtrlView : public ITreeView {
public:
    explicit TreeCtrlView(wxWindow* parent) {
        m_tree = new wxTreeCtrl(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                                wxTR_DEFAULT_STYLE | wxTR_LINES_AT_ROOT);
        m_tree->Bind(wxEVT_TREE_ITEM_EXPANDING, &TreeCtrlView::OnExpanding, this);
        m_tree->Bind(wxEVT_TREE_SEL_CHANGED, &TreeCtrlView::OnSelectionChanged, this);
    }

    ~TreeCtrlView() override {
        m_tree->Unbind(wxEVT_TREE_ITEM_EXPANDING, &TreeCtrlView::OnExpanding, this);
        m_tree->Unbind(wxEVT_TREE_SEL_CHANGED, &TreeCtrlView::OnSelectionChanged, this);
    }

    wxWindow* GetWindow() override { return m_tree; }

    void Clear() override {
        m_tree->DeleteAllItems();
        m_items.clear();
    }

    TreeItem AddRoot(const ScanNode& node) override {
        const wxTreeItemId id =
            m_tree->AddRoot(FormatTreeLabel(node), -1, -1, new NodeData(node));
        m_items[node.id] = id;
        MarkExpandable(id, node);
        return TreeItem{node.id};
    }

    void SetChildren(TreeItem parent,
                     const std::vector<ScanNode>& children) override {
        auto* parentData = GetData(parent);
        if (!parentData) return;
        const wxTreeItemId parentId = m_items.at(parent.id);
        ForgetChildren(parentId);
        m_tree->DeleteChildren(parentId);
        for (const ScanNode& child : children) {
            const wxTreeItemId id = m_tree->AppendItem(parentId, FormatTreeLabel(child),
                                                       -1, -1, new NodeData(child));
            m_items[child.id] = id;
            MarkExpandable(id, child);
        }
        if (children.empty()) m_tree->SetItemHasChildren(parentId, false);
        parentData->loaded = true;
    }

    bool IsLoaded(TreeItem item) const override {
        const auto* data = GetData(item);
        return data && data->loaded;
    }

    void Expand(TreeItem item) override {
        if (m_items.count(item.id)) m_tree->Expand(m_items.at(item.id));
    }

    void Select(TreeItem item) override {
        if (m_items.count(item.id)) m_tree->SelectItem(m_items.at(item.id));
    }

    const ScanNode* GetNode(TreeItem item) const override {
        const auto* data = GetData(item);
        return data ? &data->node : nullptr;
    }

    void SetExpandingCallback(Callback callback) override {
        m_onExpanding = std::move(callback);
    }

    void SetSelectionChangedCallback(Callback callback) override {
        m_onSelectionChanged = std::move(callback);
    }

private:
    NodeData* GetData(TreeItem item) const {
        const auto it = m_items.find(item.id);
        if (it == m_items.end()) return nullptr;
        return static_cast<NodeData*>(m_tree->GetItemData(it->second));
    }

    TreeItem ToTreeItem(const wxTreeItemId& id) const {
        if (!id.IsOk()) return TreeItem{};
        auto* data = static_cast<NodeData*>(m_tree->GetItemData(id));
        return TreeItem{data ? data->node.id : 0};
    }

    void MarkExpandable(const wxTreeItemId& id, const ScanNode& node) {
        if (node.type == NodeType::Directory && node.subdir_count > 0)
            m_tree->SetItemHasChildren(id, true);
    }

    void ForgetChildren(const wxTreeItemId& id) {
        wxTreeItemIdValue cookie;
        for (wxTreeItemId child = m_tree->GetFirstChild(id, cookie); child.IsOk();
             child = m_tree->GetNextChild(id, cookie)) {
            ForgetChildren(child);
            auto* data = static_cast<NodeData*>(m_tree->GetItemData(child));
            if (data) m_items.erase(data->node.id);
        }
    }

    void OnExpanding(wxTreeEvent& event) {
        if (m_onExpanding) m_onExpanding(ToTreeItem(event.GetItem()));
    }

    void OnSelectionChanged(wxTreeEvent& event) {
        if (m_onSelectionChanged) m_onSelectionChanged(ToTreeItem(event.GetItem()));
    }

    wxTreeCtrl* m_tree = nullptr;
    std::unordered_map<int64_t, wxTreeItemId> m_items;
    Callback m_onExpanding;
    Callback m_onSelectionChanged;
};

}

std::unique_ptr<ITreeView> CreateTreeView(wxWindow* parent) {
    return std::make_unique<TreeCtrlView>(parent);
}
