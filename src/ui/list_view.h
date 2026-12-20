#pragma once

#include <wx/defs.h>
#include <wx/string.h>
#include <wx/window.h>

#include <functional>
#include <memory>
#include <vector>

class IListView {
public:
    using Callback = std::function<void()>;

    virtual ~IListView() = default;
    virtual wxWindow* GetWindow() = 0;
    virtual void AddColumn(const wxString& title, wxAlignment align, int width) = 0;
    virtual void Clear() = 0;
    virtual void AppendRow(const std::vector<wxString>& cells) = 0;
    virtual int GetSelectedRow() const = 0;
    virtual void SetSelectionChangedCallback(Callback callback) = 0;
};

std::unique_ptr<IListView> CreateListView(wxWindow* parent);
