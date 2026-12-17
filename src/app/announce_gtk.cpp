// announce_gtk.cpp -- a screen reader announcement on Linux, without moving
// the keyboard focus.
//
// ATK carries it to the accessibility bus, and Orca speaks it in its own
// voice and puts it on a braille display. announce.cpp is the Windows side of
// the same function and announce_mac.mm the Mac's; only one is ever built.
#include "app/announce.h"

#include <gtk/gtk.h>

namespace svs {

bool announce(wxWindow *control, const wxString &text) {
    GtkWidget *widget = control ? control->GetHandle() : nullptr;
    AtkObject *accessible = widget ? gtk_widget_get_accessible(widget) : nullptr;
    if (!accessible) return false;
    const wxScopedCharBuffer message = text.utf8_str();
    // looked up rather than taken for granted: "notification", which says how
    // urgent it is, came in ATK 2.50, and "announcement" in 2.46
    if (guint id = g_signal_lookup("notification", ATK_TYPE_OBJECT)) {
        const int assertive = 2;   // ATK_LIVE_ASSERTIVE, which older headers lack
        g_signal_emit(accessible, id, 0, message.data(), assertive);
        return true;
    }
    if (guint id = g_signal_lookup("announcement", ATK_TYPE_OBJECT)) {
        g_signal_emit(accessible, id, 0, message.data());
        return true;
    }
    return false;
}

}  // namespace svs
