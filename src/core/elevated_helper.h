#pragma once

#include <wx/string.h>

#include <vector>

class wxProcess;

namespace elevated_helper {

inline constexpr int AuthorizationCancelledExitCode = -60006;

wxString ExecutablePath();
long Run(const std::vector<wxString>& arguments, wxProcess* process,
         const wxString& prompt = {});

}
