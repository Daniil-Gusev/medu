#pragma once

#include <wx/string.h>

#include <cstdint>

#include "core/scan_node.h"

wxString FormatSize(int64_t bytes);
wxString FormatCount(int64_t value);
wxString NodeTypeLabel(const ScanNode& node);
wxString FormatTreeLabel(const ScanNode& node);
