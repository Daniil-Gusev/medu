#include "core/trash.h"

#include <wx/filefn.h>
#include <wx/log.h>

#if !defined(wxHAS_MOVE_TO_TRASH) && defined(__WXGTK__) && \
    defined(MEDU_USE_GIO_TRASH)
#include <gio/gio.h>

#include <string>
#endif

bool HasTrashSupport() {
#if defined(wxHAS_MOVE_TO_TRASH) || \
    (defined(__WXGTK__) && defined(MEDU_USE_GIO_TRASH))
    return true;
#else
    return false;
#endif
}

bool MovePathToTrash(const wxString& path) {
#if defined(wxHAS_MOVE_TO_TRASH)
    return wxMoveToTrash(path);
#elif defined(__WXGTK__) && defined(MEDU_USE_GIO_TRASH)
    const std::string utf8 = std::string(path.ToUTF8());
    GFile* file = g_file_new_for_path(utf8.c_str());
    if (!file) return false;
    GError* error = nullptr;
    const gboolean moved = g_file_trash(file, nullptr, &error);
    if (error) {
        wxLogError("Failed to move '%s' to the Trash: %s", path,
                   wxString::FromUTF8(error->message));
        g_error_free(error);
    }
    g_object_unref(file);
    return moved != FALSE;
#else
    (void)path;
    return false;
#endif
}
