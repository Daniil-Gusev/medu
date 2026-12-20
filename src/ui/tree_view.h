#pragma once

#include <wx/window.h>

#include <cstdint>
#include <functional>
#include <memory>
#include <utility>
#include <vector>

#include "core/scan_node.h"

struct TreeItem {
    int64_t id = 0;
    bool IsOk() const { return id != 0; }
};

class ITreeView {
public:
    using Callback = std::function<void(TreeItem)>;

    virtual ~ITreeView() = default;
    virtual wxWindow* GetWindow() = 0;
    virtual void Clear() = 0;
    virtual TreeItem AddRoot(const ScanNode& node) = 0;
    virtual void SetChildren(TreeItem parent,
                             const std::vector<ScanNode>& children) = 0;
    virtual bool IsLoaded(TreeItem item) const = 0;
    virtual void Expand(TreeItem item) = 0;
    virtual void Select(TreeItem item) = 0;
    virtual const ScanNode* GetNode(TreeItem item) const = 0;
    virtual void SetExpandingCallback(Callback callback) = 0;
    virtual void SetSelectionChangedCallback(Callback callback) = 0;
};

std::unique_ptr<ITreeView> CreateTreeView(wxWindow* parent);
