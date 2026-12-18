#include "app/widgets.h"

#include <algorithm>
#include <cstring>

#include <wx/display.h>

#include "app/announce.h"

#if defined(__WXMSW__)
#include <windows.h>
#include <commctrl.h>
#include <wx/msw/private.h>
#elif defined(__WXGTK__)
#include <gtk/gtk.h>
#endif

namespace svs {

wxString W(const std::string &utf8) { return wxString::FromUTF8(utf8.c_str()); }
std::string U(const wxString &s) { return std::string(s.ToUTF8().data()); }

bool is_mac() {
#ifdef __WXOSX__
    return true;
#else
    return false;
#endif
}

wxString K(const char *label) {
    std::string text = label;
    auto swap = [](std::string &in, const char *from, const char *to) {
        size_t at = 0;
        while ((at = in.find(from, at)) != std::string::npos) {
            in.replace(at, std::string(from).size(), to);
            at += std::string(to).size();
        }
    };
#ifdef __WXGTK__
    swap(text, "Alt+Shift+Up", "Alt+Page Up");
    swap(text, "Alt+Shift+Down", "Alt+Page Down");
    swap(text, "Alt+Shift+Right", "Alt+End");
    swap(text, "Alt+Shift+Left", "Alt+Home");
#endif
    if (!is_mac()) return W(text);
    size_t tab = text.find('\t');
    std::string head = tab == std::string::npos ? text : text.substr(0, tab);
    std::string tail = tab == std::string::npos ? std::string() : text.substr(tab);
    swap(head, "Ctrl", "Cmd");
    swap(head, "Alt", "Option");
    return W(head + tail);
}

// How wide and how tall these are in Windows' usual text, Segoe UI at 9 points.
const char *const kSample = "abcdefghijklmnopqrstuvwxyz0123456789";
const int kSampleWide = 215, kSampleTall = 15;

wxSize sized(const wxWindow *window, int x, int y) {
    wxSize has = window->GetTextExtent(kSample);
    return {x < 0 ? x : wxMulDivInt32(x, has.x, kSampleWide), y < 0 ? y : wxMulDivInt32(y, has.y, kSampleTall)};
}

int bigger_step(const wxKeyEvent &evt) {
#ifdef __WXGTK__
    if (!evt.AltDown() || evt.ShiftDown() || evt.ControlDown()) return 0;
    switch (evt.GetKeyCode()) {
        case WXK_PAGEUP: case WXK_NUMPAD_PAGEUP: return WXK_UP;
        case WXK_PAGEDOWN: case WXK_NUMPAD_PAGEDOWN: return WXK_DOWN;
        case WXK_END: case WXK_NUMPAD_END: return WXK_RIGHT;
        case WXK_HOME: case WXK_NUMPAD_HOME: return WXK_LEFT;
        default: return 0;
    }
#else
    (void)evt;
    return 0;
#endif
}

#ifdef __WXGTK__
// wx makes a message box's text selectable, and so a place the keyboard can
// go, and Orca leaves such a label out of what it reads when a window opens:
// "Question, Yes button", and not what is asked. The keyboard is kept off it,
// which leaves it to be selected with the mouse, and the text is given as the
// box's description as well, which is what goes to a braille display.
static gboolean describe_message_box(GSignalInvocationHint *, guint, const GValue *values, gpointer) {
    GObject *shown = G_OBJECT(g_value_get_object(values));
    if (!GTK_IS_MESSAGE_DIALOG(shown)) return TRUE;
    gchar *text = nullptr, *more = nullptr;
    g_object_get(shown, "text", &text, "secondary-text", &more, nullptr);
    wxString all = wxString::FromUTF8(text ? text : "");
    if (more && *more) all += (all.empty() ? "" : "\n") + wxString::FromUTF8(more);
    g_free(text);
    g_free(more);
    atk_object_set_description(gtk_widget_get_accessible(GTK_WIDGET(shown)), all.utf8_str());
    GtkWidget *area = gtk_message_dialog_get_message_area(GTK_MESSAGE_DIALOG(shown));
    GList *labels = gtk_container_get_children(GTK_CONTAINER(area));
    for (GList *l = labels; l; l = l->next)
        if (GTK_IS_LABEL(l->data)) gtk_widget_set_can_focus(GTK_WIDGET(l->data), FALSE);
    g_list_free(labels);
    return TRUE;   // and the next one
}

void read_message_boxes() {
    g_type_class_ref(GTK_TYPE_WIDGET);   // its signals are there once it is
    g_signal_add_emission_hook(g_signal_lookup("show", GTK_TYPE_WIDGET), 0, describe_message_box, nullptr,
                               nullptr);
}

// wx makes a window some time before it shows it, and the place it was given
// may not have reached it by then: it opens in the corner more often than not.
// So it is put there as it is made.
static void place_as_made(GtkWidget *widget, wxTopLevelWindow *window) {
    wxPoint at = window->GetPosition();
    gdk_window_move(gtk_widget_get_window(widget), at.x, at.y);
}

// One that opens maximized has never had its own size on the screen, and goes
// back to next to none. The first time it does, it is given the size and the
// middle of the screen it would have opened with.
struct FirstRestore {
    wxTopLevelWindow *window;
    wxSize size;
};

static gboolean first_restored(GtkWidget *widget, GdkEventWindowState *evt, FirstRestore *first) {
    if (!(evt->changed_mask & GDK_WINDOW_STATE_MAXIMIZED) || (evt->new_window_state & GDK_WINDOW_STATE_MAXIMIZED))
        return FALSE;
    wxTopLevelWindow *window = first->window;
    wxSize size = first->size;
    window->CallAfter([window, size] {
        if (window->IsMaximized()) return;
        window->SetSize(size);
        window->Centre();
        // said again to GTK, as wx says nothing when it believes it is there
        gtk_window_move(GTK_WINDOW(window->GetHandle()), window->GetPosition().x, window->GetPosition().y);
    });
    g_signal_handlers_disconnect_by_data(widget, first);   // and frees it
    return FALSE;
}

void open_as_put(wxTopLevelWindow *window, bool maximized) {
    GtkWidget *widget = window->GetHandle();
    g_signal_connect_after(widget, "realize", G_CALLBACK(place_as_made), window);
    if (!maximized) return;
    g_signal_connect_data(widget, "window-state-event", G_CALLBACK(first_restored),
                          new FirstRestore{window, window->GetSize()},
                          +[](gpointer first, GClosure *) { delete static_cast<FirstRestore *>(first); },
                          G_CONNECT_AFTER);
    window->Maximize();
}
// The middle of the screen the window it came up over is on, its frame and all.
static void put_in_middle(GtkWindow *window) {
    GtkWindow *over = gtk_window_get_transient_for(window);
    GdkWindow *own = gtk_widget_get_window(GTK_WIDGET(window));
    GdkWindow *under = over ? gtk_widget_get_window(GTK_WIDGET(over)) : nullptr;
    if (!own || !under) return;
    GdkRectangle room, frame;
    gdk_monitor_get_workarea(gdk_display_get_monitor_at_window(gdk_window_get_display(under), under), &room);
    gdk_window_get_frame_extents(own, &frame);
    int x = room.x + std::max(0, (room.width - frame.width) / 2);
    int y = room.y + std::max(0, (room.height - frame.height) / 2);
    if (std::abs(x - frame.x) > 1 || std::abs(y - frame.y) > 1) gtk_window_move(window, x, y);
}

// Asked for as the window is made, and seen to once it is there: not every
// window manager asks where a dialog wants to be. On Wayland a program has no
// say in it, and the desktop puts a dialog over the window it came from.
static int centring;   // what the handler below is known by
static gboolean centre_shown(GSignalInvocationHint *, guint, const GValue *values, gpointer) {
    GObject *shown = G_OBJECT(g_value_get_object(values));
    if (!GTK_IS_WINDOW(shown) || !gtk_window_get_transient_for(GTK_WINDOW(shown)) ||
        gtk_window_get_window_type(GTK_WINDOW(shown)) != GTK_WINDOW_TOPLEVEL)
        return TRUE;
    gtk_window_set_position(GTK_WINDOW(shown), GTK_WIN_POS_CENTER);
    g_signal_connect_after(shown, "map-event", G_CALLBACK(+[](GtkWidget *window, GdkEvent *, gpointer own) -> gboolean {
                               put_in_middle(GTK_WINDOW(window));
                               g_signal_handlers_disconnect_by_data(window, own);
                               return FALSE;
                           }),
                           &centring);
    return TRUE;   // and the next one
}

void centre_windows() {
    g_type_class_ref(GTK_TYPE_WIDGET);
    g_signal_add_emission_hook(g_signal_lookup("show", GTK_TYPE_WIDGET), 0, centre_shown, nullptr, nullptr);
}
#else
#ifdef __WXMSW__
// Whether a window is one that comes up over another, and not the main one, a
// menu or a tip. A dialog of the system's may have none it came up over, and is
// known by its class.
static bool centred_here(HWND window) {
    if (GetAncestor(window, GA_ROOT) != window || (GetWindowLongPtrW(window, GWL_STYLE) & WS_CAPTION) != WS_CAPTION)
        return false;
    wchar_t kind[8] = L"";
    GetClassNameW(window, kind, 8);
    return GetWindow(window, GW_OWNER) || wcscmp(kind, L"#32770") == 0;
}

// The middle of the screen the window it came up over is on.
static void put_in_middle(HWND window) {
    HWND over = GetWindow(window, GW_OWNER);
    MONITORINFO screen = {sizeof screen};
    RECT at;
    if (!GetMonitorInfoW(MonitorFromWindow(over ? over : window, MONITOR_DEFAULTTONEAREST), &screen) ||
        !GetWindowRect(window, &at))
        return;
    const RECT &room = screen.rcWork;
    int x = room.left + std::max(0L, (room.right - room.left - (at.right - at.left)) / 2);
    int y = room.top + std::max(0L, (room.bottom - room.top - (at.bottom - at.top)) / 2);
    if (x != at.left || y != at.top)
        SetWindowPos(window, nullptr, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_ASYNCWINDOWPOS);
}

// Before it is seen, the first time it comes to the front.
static LRESULT CALLBACK coming_up(int code, WPARAM window, LPARAM more) {
    static const wchar_t *const kDone = L"SingingVoiceStudio.centred";
    LRESULT answer = CallNextHookEx(nullptr, code, window, more);
    if (code == HCBT_ACTIVATE && !GetPropW(HWND(window), kDone)) {
        SetPropW(HWND(window), kDone, HANDLE(1));
        if (centred_here(HWND(window))) put_in_middle(HWND(window));
    } else if (code == HCBT_DESTROYWND) {
        RemovePropW(HWND(window), kDone);
    }
    return answer;
}

// A file picker that has just come up, until it has the size it had last time:
// it takes that only once it is there, the first time one is opened.
static struct {
    HWND window;
    SIZE size;
    ULONGLONG since;
    HWINEVENTHOOK hook;
} settling;
const ULONGLONG kSettles = 2000;   // milliseconds, and then it is whoever uses it who sizes it

static SIZE size_of(HWND window) {
    RECT at = {};
    GetWindowRect(window, &at);
    return {at.right - at.left, at.bottom - at.top};
}

static void CALLBACK settled(HWINEVENTHOOK hook, DWORD, HWND window, LONG object, LONG, DWORD, DWORD) {
    if (GetTickCount64() - settling.since > kSettles) {
        UnhookWinEvent(hook);
        settling.hook = nullptr;
        return;
    }
    if (window != settling.window || object != OBJID_WINDOW) return;
    SIZE now = size_of(window);
    if (now.cx == settling.size.cx && now.cy == settling.size.cy) return;
    settling.size = now;
    GUITHREADINFO input = {sizeof input};
    bool by_hand = GetGUIThreadInfo(GetWindowThreadProcessId(window, nullptr), &input) && (input.flags & GUI_INMOVESIZE);
    if (!by_hand) put_in_middle(window);
}

// And once it is there: a picker goes to where it was last time, and the
// window that shows how far an export has got is another thread's.
static void CALLBACK come_up(HWINEVENTHOOK, DWORD, HWND window, LONG object, LONG child, DWORD, DWORD) {
    if (!window || object != OBJID_WINDOW || child != CHILDID_SELF || !IsWindowVisible(window) || !centred_here(window))
        return;
    put_in_middle(window);
    // the program's own are the size they mean to be, and may be moved at once
    if (wxFindWinFromHandle(window)) return;
    settling.window = window;
    settling.size = size_of(window);
    settling.since = GetTickCount64();
    if (!settling.hook)
        settling.hook = SetWinEventHook(EVENT_OBJECT_LOCATIONCHANGE, EVENT_OBJECT_LOCATIONCHANGE, nullptr, settled,
                                        GetCurrentProcessId(), 0, WINEVENT_OUTOFCONTEXT);
}

void centre_windows() {
    SetWindowsHookExW(WH_CBT, coming_up, nullptr, GetCurrentThreadId());
    SetWinEventHook(EVENT_OBJECT_SHOW, EVENT_OBJECT_SHOW, nullptr, come_up, GetCurrentProcessId(), 0,
                    WINEVENT_OUTOFCONTEXT);
}
#else
void centre_windows() {}
#endif
void read_message_boxes() {}
void open_as_put(wxTopLevelWindow *window, bool maximized) {
    if (maximized) window->Maximize();
}
#endif

void ReportList::AddColumn(const wxString &heading, int width, int share) {
    int least = sized(this, width).x;
    InsertColumn(long(columns_.size()), heading, wxLIST_FORMAT_LEFT, least);
    columns_.push_back({least, share, 0});
}

// Once the list has the size it is given: on Windows a width is not taken while
// it is being resized, and would look like one somebody dragged to.
void ReportList::on_resized(wxSizeEvent &evt) {
    evt.Skip();
    if (resized_) return;
    resized_ = true;
    CallAfter([this] {
        resized_ = false;
        spread();
    });
}

// The room a scroll bar takes is left for one whether it is there or not: a
// list says nothing of putting it up, and would put up another below for the
// columns it then covers.
void ReportList::spread() {
#ifndef __WXOSX__
    if (columns_.empty() || dragged_) return;
    int over = GetSize().x - GetWindowBorderSize().x - wxSystemSettings::GetMetric(wxSYS_VSCROLL_X, this), shares = 0;
    for (size_t i = 0; i < columns_.size(); ++i) {
        over -= columns_[i].least;
        shares += columns_[i].share;
        if (columns_[i].given && width_of(int(i)) != columns_[i].given) dragged_ = true;
    }
    if (dragged_ || !shares) return;
    over = std::max(0, over);
    for (size_t i = 0; i < columns_.size(); ++i) {
        Column &c = columns_[i];
        int part = c.share ? std::min(over * c.share / shares, c.least) : 0;
        over -= part;
        shares -= c.share;
        if (c.given == c.least + part) continue;
        c.given = c.least + part;
        set_width(int(i), c.given);
    }
#endif
}

#if SVS_NATIVE_LISTCTRL

ReportList::ReportList(wxWindow *parent, long style, const wxSize &size)
    : wxListCtrl(parent, wxID_ANY, wxDefaultPosition, size, style) {
    Bind(wxEVT_SIZE, &ReportList::on_resized, this);
}

int ReportList::width_of(int column) const { return GetColumnWidth(column); }
void ReportList::set_width(int column, int width) { SetColumnWidth(column, width); }

std::vector<int> ReportList::SelectedRows() const {
    std::vector<int> rows;
    long i = GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED);
    while (i != -1) {
        rows.push_back(int(i));
        i = GetNextItem(i, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED);
    }
    return rows;
}

int ReportList::FirstSelected() const {
    return int(GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED));
}

int ReportList::FocusedRow() const {
    return int(GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_FOCUSED));
}

void ReportList::SelectRow(int index, bool on) {
    if (index < 0 || index >= GetItemCount()) return;
    SetItemState(index, on ? wxLIST_STATE_SELECTED : 0, wxLIST_STATE_SELECTED);
}

void ReportList::FocusRow(int index) {
    if (index < 0 || index >= GetItemCount()) return;
    SetItemState(index, wxLIST_STATE_FOCUSED, wxLIST_STATE_FOCUSED);
    EnsureVisible(index);
}

void ReportList::OnActivated(std::function<void()> fn) {
    Bind(wxEVT_LIST_ITEM_ACTIVATED, [fn](wxListEvent &) { fn(); });
}

void ReportList::OnSelected(std::function<void()> fn) {
    Bind(wxEVT_LIST_ITEM_SELECTED, [fn](wxListEvent &evt) {
        evt.Skip();
        fn();
    });
}

void ReportList::OnKey(std::function<void(wxKeyEvent &)> fn) {
    Bind(wxEVT_KEY_DOWN, [fn](wxKeyEvent &evt) { fn(evt); });
}

void ReportList::OnContextMenu(std::function<void(wxPoint at)> fn) {
    Bind(wxEVT_CONTEXT_MENU, [this, fn](wxContextMenuEvent &evt) {
        wxPoint at = wxDefaultPosition;
        wxRect row;
        // from the keyboard, which gives no position: below its row
        if (evt.GetPosition() == wxDefaultPosition && FocusedRow() >= 0 && GetItemRect(FocusedRow(), row))
            at = row.GetBottomLeft();
        fn(at);
    });
}

// The list view's own check boxes: Space ticks them, and a screen reader
// says "checked" and "not checked".
void ReportList::EnableChecks() {
    EnableCheckBoxes(true);
    auto changed = [this](wxListEvent &evt) {
        evt.Skip();
        if (!setting_ && checked_) checked_(int(evt.GetIndex()));
    };
    Bind(wxEVT_LIST_ITEM_CHECKED, changed);
    Bind(wxEVT_LIST_ITEM_UNCHECKED, changed);
}

bool ReportList::IsChecked(int index) const {
    return index >= 0 && index < GetItemCount() && IsItemChecked(index);
}

void ReportList::SetChecked(int index, bool on) {
    if (index < 0 || index >= GetItemCount()) return;
    setting_ = true;
    CheckItem(index, on);
    setting_ = false;
}

void ReportList::OnChecked(std::function<void(int)> fn) { checked_ = std::move(fn); }

#else

ReportList::ReportList(wxWindow *parent, long style, const wxSize &size)
    : wxDataViewListCtrl(parent, wxID_ANY, wxDefaultPosition, size,
                         wxDV_ROW_LINES | ((style & wxLC_SINGLE_SEL) ? wxDV_SINGLE : wxDV_MULTIPLE)) {
    Bind(wxEVT_SIZE, &ReportList::on_resized, this);
#ifdef __WXGTK__
    // wx gives a key to what has the focus before the menus, and GTK's list
    // has uses of its own for some of theirs: Ctrl+N moves down a row and
    // Ctrl+Shift+A selects nothing. Once the window has passed a key up
    // (OnKey), the menus have it before the list does, as on Windows.
    g_signal_connect(GtkGetTreeView(), "key-press-event",
                     G_CALLBACK(+[](GtkWidget *list, GdkEventKey *key, gpointer) -> gboolean {
                         if (!(key->state & (GDK_CONTROL_MASK | GDK_MOD1_MASK))) return FALSE;
                         GtkWidget *top = gtk_widget_get_toplevel(list);
                         return GTK_IS_WINDOW(top) && gtk_window_activate_key(GTK_WINDOW(top), key);
                     }),
                     nullptr);
    g_signal_connect_swapped(GtkGetTreeView(), "cursor-changed",
                             G_CALLBACK(+[](ReportList *list) { list->tell_row(); }), this);
    g_signal_connect(GtkGetTreeView(), "focus-in-event",
                     G_CALLBACK(+[](GtkWidget *, GdkEventFocus *, ReportList *list) -> gboolean {
                         list->focus_cell();
                         return FALSE;
                     }),
                     this);
    g_signal_connect(GtkGetTreeView(), "focus-out-event",
                     G_CALLBACK(+[](GtkWidget *, GdkEventFocus *, ReportList *list) -> gboolean {
                         list->tell_row();
                         return FALSE;
                     }),
                     this);
    pause_.SetOwner(this);
    Bind(wxEVT_TIMER, [this](wxTimerEvent &) { tell_row(); }, pause_.GetId());
#endif
}

#ifdef __WXGTK__
// A value set is drawn afresh by wx and no more, so what Orca reads would stay
// as it was when the row was first read: C4, for a note long since D4. GTK is
// told of a row as the keyboard comes to it: telling it of every row a longer
// note moves along takes seconds in a long song. The row the keyboard is on
// waits for a pause. Orca says a cell it is on again when it hears the cell
// changed, and from a copy it keeps for two seconds: "D4", which is announced,
// and then "C4".
const int kOrcaForgets = 2500;   // milliseconds, with a little over

void ReportList::row_changed(int index) {
    untold_.insert(index);
    if (index != FocusedRow()) return;
    // behind a dialog, or one just closed, Orca is elsewhere, and reads the
    // row as the window comes back
    GtkWidget *top = gtk_widget_get_toplevel(GtkGetTreeView());
    bool here = gtk_widget_has_focus(GtkGetTreeView()) && GTK_IS_WINDOW(top) && gtk_window_is_active(GTK_WINDOW(top));
    if (here) pause_.StartOnce(kOrcaForgets);
    else tell_row();
}

// The row the keyboard is on, if it has changed since GTK last heard of it.
void ReportList::tell_row() {
    if (untold_.empty()) return;
    int row = FocusedRow();
    if (row < 0 || row >= GetItemCount() || !untold_.erase(row)) return;
    wxDataViewListStore *store = GetStore();
    store->ItemChanged(store->GetItem(unsigned(row)));
}

// Told only that a list has the keyboard, Orca goes to whichever cell of the
// row it finds first, and may read that one alone: "Volume, 100%", and not the
// track's name. Told of the right cell before that, it stays there and reads
// the row.
void ReportList::focus_cell() {
    tell_row();
    GtkTreeView *view = GTK_TREE_VIEW(GtkGetTreeView());
    GtkTreePath *path = nullptr;
    GtkTreeViewColumn *column = nullptr;
    gtk_tree_view_get_cursor(view, &path, &column);
    if (!path) return;
    int row = gtk_tree_path_get_indices(path)[0];
    gtk_tree_path_free(path);
    GList *columns = gtk_tree_view_get_columns(view);
    int at = column ? std::max(0, g_list_index(columns, column)) : 0;
    g_list_free(columns);
    if (AtkObject *cell = atk_table_ref_at(ATK_TABLE(gtk_widget_get_accessible(GtkGetTreeView())), row, at)) {
        atk_object_notify_state_change(cell, ATK_STATE_FOCUSED, TRUE);
        g_object_unref(cell);
    }
}

void ReportList::DeleteAllItems() {
    untold_.clear();   // before GTK moves its cursor about as the rows go
    wxDataViewListCtrl::DeleteAllItems();
}

// GTK moves the cursor once more as it takes the list down.
ReportList::~ReportList() {
    if (GtkGetTreeView()) g_signal_handlers_disconnect_by_data(GtkGetTreeView(), this);
}
#endif

// The width GTK was given, which a drag changes, and not the one it has drawn,
// which comes later. The boxes to tick are a column of their own before these.
int ReportList::width_of(int column) const {
    wxDataViewColumn *c = GetColumn(unsigned(column + (checks_ ? 1 : 0)));
#ifdef __WXGTK__
    return gtk_tree_view_column_get_fixed_width(GTK_TREE_VIEW_COLUMN(c->GetGtkHandle()));
#else
    return c->GetWidth();
#endif
}

void ReportList::set_width(int column, int width) {
    GetColumn(unsigned(column + (checks_ ? 1 : 0)))->SetWidth(width);
}

long ReportList::InsertColumn(long col, const wxString &heading, int, int width) {
    AppendTextColumn(heading, wxDATAVIEW_CELL_INERT, width > 0 ? width : -1);
    ++cols_;
    return col;
}

long ReportList::InsertItem(long index, const wxString &label) {
    wxVector<wxVariant> row;
    if (checks_) row.push_back(wxVariant(false));
    row.push_back(wxVariant(label));
    for (int c = 1; c < cols_; ++c) row.push_back(wxVariant(wxString()));
    if (index >= long(GetItemCount()))
        AppendItem(row);
    else
        wxDataViewListCtrl::InsertItem(unsigned(std::max(0L, index)), row);
    return index;
}

bool ReportList::SetItem(long index, int column, const wxString &label) {
    if (index < 0 || index >= long(GetItemCount()) || column < 0 || column >= cols_) return false;
#ifdef __WXGTK__
    if (GetItemText(int(index), column) == label) return true;
#endif
    SetTextValue(label, unsigned(index), unsigned(column + (checks_ ? 1 : 0)));
#ifdef __WXGTK__
    row_changed(int(index));
#endif
    return true;
}

// The check boxes are a column of their own, ahead of the others.
void ReportList::EnableChecks() {
    if (checks_) return;
    checks_ = true;
    AppendToggleColumn("", wxDATAVIEW_CELL_ACTIVATABLE);
    Bind(wxEVT_DATAVIEW_ITEM_VALUE_CHANGED, [this](wxDataViewEvent &evt) {
        evt.Skip();
        int row = ItemToRow(evt.GetItem());
        if (!setting_ && checked_ && evt.GetColumn() == 0 && row != wxNOT_FOUND) checked_(row);
    });
    Bind(wxEVT_CHAR_HOOK, &ReportList::on_space, this);
}

bool ReportList::IsChecked(int index) const {
    return checks_ && index >= 0 && index < GetItemCount() && GetToggleValue(unsigned(index), 0);
}

void ReportList::SetChecked(int index, bool on) {
    if (!checks_ || index < 0 || index >= GetItemCount()) return;
    setting_ = true;
    SetToggleValue(on, unsigned(index), 0);
#ifdef __WXGTK__
    // at once, with no pause: it is from this that Orca says "checked"
    untold_.insert(index);
    if (index == FocusedRow()) tell_row();
#endif
    setting_ = false;
}

void ReportList::OnChecked(std::function<void(int)> fn) { checked_ = std::move(fn); }

// The table does not tick a box from the keyboard, so Space does it here.
void ReportList::on_space(wxKeyEvent &evt) {
    int row = FocusedRow();
    if (evt.GetKeyCode() != WXK_SPACE || evt.HasAnyModifiers() || !owns_focus() || row < 0) {
        evt.Skip();
        return;
    }
#ifdef __WXGTK__
    // Orca says what became of a box only when that is what it takes the
    // keyboard to be on, and in a window just opened it is the row
    if (AtkObject *box = atk_table_ref_at(ATK_TABLE(gtk_widget_get_accessible(GtkGetTreeView())), row, 0)) {
        atk_object_notify_state_change(box, ATK_STATE_FOCUSED, TRUE);
        g_object_unref(box);
    }
#endif
    SetChecked(row, !IsChecked(row));
    if (checked_) checked_(row);
}

std::vector<int> ReportList::SelectedRows() const {
    std::vector<int> rows;
    wxDataViewItemArray items;
    GetSelections(items);
    for (const wxDataViewItem &item : items) {
        int r = ItemToRow(item);
        if (r != wxNOT_FOUND) rows.push_back(r);
    }
    std::sort(rows.begin(), rows.end());
    return rows;
}

int ReportList::FirstSelected() const {
    std::vector<int> rows = SelectedRows();
    return rows.empty() ? -1 : rows[0];
}

int ReportList::FocusedRow() const {
    wxDataViewItem item = GetCurrentItem();
    return item.IsOk() ? ItemToRow(item) : -1;
}

// The editor drives everything from the keyboard, so where the selection is
// *and* where the focus sits both matter: selecting a row without making it
// current leaves the next arrow key starting from wherever the control was.
void ReportList::SelectRow(int index, bool on) {
    if (index < 0 || index >= GetItemCount()) return;
    if (on)
        wxDataViewListCtrl::SelectRow(unsigned(index));
    else
        UnselectRow(unsigned(index));
}

void ReportList::FocusRow(int index) {
    if (index < 0 || index >= GetItemCount()) return;
    wxDataViewItem item = RowToItem(index);
    EnsureVisible(item);
    SetCurrentItem(item);
}

void ReportList::OnActivated(std::function<void()> fn) {
    Bind(wxEVT_DATAVIEW_ITEM_ACTIVATED, [fn](wxDataViewEvent &) { fn(); });
}

void ReportList::OnSelected(std::function<void()> fn) {
    Bind(wxEVT_DATAVIEW_SELECTION_CHANGED, [fn](wxDataViewEvent &evt) {
        evt.Skip();
        fn();
    });
}

void ReportList::OnContextMenu(std::function<void(wxPoint at)> fn) {
    Bind(wxEVT_DATAVIEW_ITEM_CONTEXT_MENU, [fn](wxDataViewEvent &) { fn(wxDefaultPosition); });
#ifdef __WXGTK__
    // GTK sends that for the mouse alone: the application key and Shift+F10
    // come as the window's own event, which gives no position for them
    Bind(wxEVT_CONTEXT_MENU, [this, fn](wxContextMenuEvent &evt) {
        if (evt.GetPosition() != wxDefaultPosition) {
            evt.Skip();
            return;
        }
        tell_row();   // read again as the menu closes
        wxDataViewItem item = GetCurrentItem();
        wxRect row;
        if (item.IsOk()) row = GetItemRect(item);
        fn(row.IsEmpty() ? wxDefaultPosition : row.GetBottomLeft());
    });
#endif
}

// wxEVT_KEY_DOWN arrives too late for the contested keys: the table has
// already acted by then, and not skipping the event does not undo it.
// wxEVT_CHAR_HOOK is delivered first, so a handler that takes a key there
// stops it reaching the table at all. Anything the handler does not want is
// skipped and carries on as before.
void ReportList::OnKey(std::function<void(wxKeyEvent &)> fn) {
    key_ = std::move(fn);
    Bind(wxEVT_KEY_DOWN, [this](wxKeyEvent &evt) { key_(evt); });
    Bind(wxEVT_CHAR_HOOK, &ReportList::on_char_hook, this);
}

bool ReportList::contested(const wxKeyEvent &evt) {
    if (bigger_step(evt)) return true;
    int code = evt.GetKeyCode();
    bool arrow = code == WXK_UP || code == WXK_DOWN || code == WXK_LEFT || code == WXK_RIGHT;
    return arrow && (evt.AltDown() || evt.ControlDown() || evt.CmdDown() || evt.RawControlDown());
}

bool ReportList::owns_focus() const {
    for (wxWindow *w = wxWindow::FindFocus(); w; w = w->GetParent())
        if (w == this) return true;
    return false;
}

void ReportList::on_char_hook(wxKeyEvent &evt) {
    if (!key_ || !contested(evt) || !owns_focus()) {
        evt.Skip();
        return;
    }
    key_(evt);
}

#endif

#if wxUSE_ACCESSIBILITY
// Only the control itself is named here. Its children -- the rows of a list
// -- are left to the native control, which reads them correctly.
wxAccStatus Named::GetName(int childId, wxString *out) {
    if (childId != wxACC_SELF) return wxACC_NOT_IMPLEMENTED;
    *out = name;
    return wxACC_OK;
}

wxAccStatus Named::GetDescription(int childId, wxString *out) {
    if (childId != wxACC_SELF || hint.empty()) return wxACC_NOT_IMPLEMENTED;
    *out = hint;
    return wxACC_OK;
}
#endif

#ifdef __WXGTK__
// wxGTK tells ATK, and so Orca, nothing of a control's name: SetName is wx's
// own. The name goes on what the keyboard lands on, which for a list or a box
// of several lines is inside the scrolled window wx made for it.
static void name_for_orca(wxWindow *ctrl, const wxString &name, const wxString &hint) {
    GtkWidget *widget = ctrl->GetHandle();
    if (widget && GTK_IS_SCROLLED_WINDOW(widget)) widget = gtk_bin_get_child(GTK_BIN(widget));
    AtkObject *accessible = widget ? gtk_widget_get_accessible(widget) : nullptr;
    if (!accessible) return;
    atk_object_set_name(accessible, wxControl::RemoveMnemonics(name).utf8_str());
    if (!hint.empty()) atk_object_set_description(accessible, hint.utf8_str());
}

// wxGTK makes a caption the label of the control after it, hint and all, and
// Orca reads a label as well as a name and a description: the hint would be
// read twice. The controls here are named outright, so the caption is kept
// from labelling anything. Its Alt key, if it has one, still works.
static void caption_not_label(wxStaticText *text) {
    g_signal_connect(text->GetHandle(), "notify::mnemonic-widget",
                     G_CALLBACK(+[](GObject *label, GParamSpec *, gpointer) {
                         if (GtkWidget *w = gtk_label_get_mnemonic_widget(GTK_LABEL(label)))
                             gtk_widget_remove_mnemonic_label(w, GTK_WIDGET(label));
                     }),
                     nullptr);
}
#endif

// Windows has the name and the hint from an object of wx's, and GTK from
// ATK's. On Cocoa the screen reader reads the control's own name, which
// SetName supplies.
static Named *set_accessible(wxWindow *ctrl, const wxString &name, const wxString &hint) {
#if wxUSE_ACCESSIBILITY
    Named *named = new Named(ctrl, name, hint);
    ctrl->SetAccessible(named);   // the window owns it from here
    return named;
#elif defined(__WXGTK__)
    name_for_orca(ctrl, name, hint);
    return nullptr;
#else
    (void)ctrl;
    (void)name;
    (void)hint;
    return nullptr;
#endif
}

// A spin control on Windows is two windows: the arrows, and a separate edit
// box beside them that takes the focus and the typing. wx wraps only the
// arrows, so naming the control names the half nobody lands on. The edit box
// is moved to sit behind its own caption in Z-order, which is where Windows
// looks for a name.
static void name_spin_buddy(wxWindow *ctrl, wxStaticText *text) {
#ifdef __WXMSW__
    wxSpinCtrl *spin = wxDynamicCast(ctrl, wxSpinCtrl);
    if (!spin) return;
    HWND buddy = (HWND)SendMessageW((HWND)spin->GetHWND(), UDM_GETBUDDY, 0, 0);
    if (!buddy) {
        // wx's own spin control is the edit box with the arrows as its
        // buddy; either way round, the edit box goes after the caption
        buddy = (HWND)spin->GetHWND();
    }
    SetWindowPos(buddy, (HWND)text->GetHWND(), 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
#else
    (void)ctrl;
    (void)text;
#endif
}

namespace {

// The room between things, at the display's usual scaling.
const int kRow = 4;      // one field and the next
const int kPart = 8;     // a control and the one beside it, or a row of buttons and what is round it
const int kGroup = 8;    // more of it between one group and the next
const int kEdge = 12;    // all round a window's contents
const int kSetIn = 20;   // a tick box and the fields it turns on

//: The most room a caption beside its field takes before it goes on to
//: another line (sized).
const int kCaptionWidth = 320;

//: A caption as labelled puts it beside a field, told by line_up from other text.
class Caption : public wxStaticText {
public:
    using wxStaticText::wxStaticText;
};

//: What a row starts with that goes below a field and not below its caption.
struct UnderField : wxObject {};

}  // namespace

wxWindow *labelled(wxWindow *parent, wxSizer *sizer, const wxString &label, wxWindow *ctrl,
                   int proportion, const wxString &hint) {
    wxStaticText *text =
        new Caption(parent, wxID_ANY, hint.empty() ? label : label + " (" + hint + ")");
    ctrl->MoveAfterInTabOrder(text);
    ctrl->SetName(label);
    // the screen reader is given the name where the keyboard lands. The
    // window round a text box and its arrows would otherwise be read before
    // the box as a pane called wxSpinCtrlDouble, so it is given no name.
    wxWindow *typed = typed_part(ctrl);
    if (typed != ctrl) {
        typed->SetName(label);
        set_accessible(ctrl, "", "");
    }
    set_accessible(typed, label, hint);
#ifdef __WXGTK__
    caption_not_label(text);
#endif
    name_spin_buddy(ctrl, text);
    if (wxDynamicCast(ctrl, wxSpinCtrl) || wxDynamicCast(ctrl, wxSpinCtrlDouble)) select_on_focus(typed);
    int row = parent->FromDIP(kRow);
    if (ctrl->HasFlag(wxTE_MULTILINE) && wxDynamicCast(ctrl, wxTextCtrl)) {
        wxBoxSizer *box = new wxBoxSizer(wxVERTICAL);
        box->Add(text, 0, wxBOTTOM, row);
        box->Add(ctrl, 1, wxEXPAND);
        sizer->Add(box, proportion, wxEXPAND | wxTOP | wxBOTTOM, row / 2);
        return ctrl;
    }
    wxBoxSizer *box = new wxBoxSizer(wxHORIZONTAL);
    box->Add(text, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, parent->FromDIP(kPart));
    box->Add(ctrl, proportion, wxALIGN_CENTER_VERTICAL);
    sizer->Add(box, 0, wxEXPAND | wxTOP | wxBOTTOM, row / 2);
    return ctrl;
}

void put(wxSizer *sizer, wxWindow *control) {
    sizer->Add(control, 0, wxTOP | wxBOTTOM, control->FromDIP(kRow) / 2);
}

void put(wxSizer *sizer, std::initializer_list<wxWindow *> controls, bool under_field) {
    wxBoxSizer *row = new wxBoxSizer(wxHORIZONTAL);
    if (under_field) row->Add(0, 0, 0, 0, 0, new UnderField);
    int gap = 0;
    for (wxWindow *c : controls) {
        row->Add(c, 0, wxLEFT, gap);
        gap = c->FromDIP(kPart);
    }
    sizer->Add(row, 0, wxTOP | wxBOTTOM, gap / 2);
}

void put_beside(wxWindow *field, wxWindow *control) {
    field->GetContainingSizer()->Add(control, 0, wxALIGN_CENTER_VERTICAL | wxLEFT, field->FromDIP(kPart));
}

void new_group(wxWindow *window, wxSizer *sizer) { sizer->AddSpacer(window->FromDIP(kGroup)); }

wxSizer *under_tick(wxWindow *window, wxSizer *sizer) {
    wxBoxSizer *fields = new wxBoxSizer(wxVERTICAL);
    sizer->Add(fields, 0, wxEXPAND | wxLEFT, window->FromDIP(kSetIn));
    return fields;
}

namespace {

//: How a text goes on to other lines, broken between words as Windows and GTK
//: break it: its words are measured once, whatever widths are tried.
struct Words {
    std::vector<int> wide;
    int space, tall;
    Words(const wxWindow *window, const wxString &text) {
        wxSize one = window->GetTextExtent(" ");
        space = one.x;
        tall = one.y;
        for (const wxString &word : wxSplit(text, ' ', 0)) wide.push_back(window->GetTextExtent(word).x);
    }
    //: how many lines no wider than `most` it takes, and how wide the widest is
    std::pair<int, int> lines(int most) const {
        int count = 1, widest = 0, line = -1;
        for (int word : wide) {
            if (line >= 0 && line + space + word > most) {
                ++count;
                line = -1;
            }
            line = line < 0 ? word : line + space + word;
            widest = std::max(widest, line);
        }
        return {count, widest};
    }
};

//: A little more than the words come to: Windows drops the last of a line that
//: only just fits, and GTK measures a line as other than the sum of its words.
const int kSpare = 4;

//: The captions and the blanks that rows start with, and how far in each is.
struct Starts {
    std::vector<std::pair<Caption *, int>> captions;
    std::vector<std::pair<wxSizerItem *, int>> blanks;
    void find(wxSizer *sizer, int in) {
        wxBoxSizer *box = dynamic_cast<wxBoxSizer *>(sizer);
        bool row = box && box->GetOrientation() == wxHORIZONTAL;
        for (wxSizerItem *item : sizer->GetChildren()) {
            int at = in + (item->GetFlag() & wxLEFT ? item->GetBorder() : 0);
            if (item->GetSizer()) find(item->GetSizer(), at);
            else if (row && dynamic_cast<UnderField *>(item->GetUserData())) blanks.push_back({item, at});
            else if (row && dynamic_cast<Caption *>(item->GetWindow()))
                captions.push_back({static_cast<Caption *>(item->GetWindow()), at});
            if (row) return;
        }
    }
};

}  // namespace

// No more than kCaptionWidth, and no more than the captions need without one
// going on to another line because of it.
wxSizer *line_up(wxWindow *window, wxSizer *sizer) {
    Starts starts;
    starts.find(sizer, 0);
    std::vector<Words> words;
    for (const auto &c : starts.captions) words.push_back(Words(window, c.first->GetLabelText()));
    int most = sized(window, kCaptionWidth).x, width = 0;
    for (int tried = most; tried > 0; tried -= 4) {
        int needed = 0;
        bool more = false;
        for (size_t i = 0; i < words.size(); ++i) {
            int in = starts.captions[i].second;
            auto lines = words[i].lines(tried - in);
            needed = std::max(needed, in + lines.second);
            more = more || lines.first > words[i].lines(most - in).first;
        }
        if (width && (more || needed > width)) break;
        width = needed;
    }
    for (size_t i = 0; i < words.size(); ++i) {
        Caption *caption = starts.captions[i].first;
        int room = width - starts.captions[i].second;
#ifdef __WXGTK__
        gtk_label_set_line_wrap(GTK_LABEL(caption->GetHandle()), TRUE);
#endif
        int tall = words[i].lines(room).first * words[i].tall + 1;
        caption->SetMinSize(wxSize(room + kSpare, std::max(caption->GetBestSize().y, tall)));
    }
    width += kSpare;
    for (const auto &b : starts.blanks) b.first->AssignSpacer(width + window->FromDIP(kPart) - b.second, 0);
    return sizer;
}

// The words stay as they are, for a screen reader to find them so: only the
// box is told that it may put them on several lines.
void wrap_tick(wxCheckBox *box, int width) {
    wxSize best = box->GetBestSize();
    int most = sized(box, width).x;
    if (best.x <= most) return;
    wxString text = box->GetLabelText();
    int tick = best.x - box->GetTextExtent(text).x;
    Words words(box, text);
    auto lines = words.lines(most - tick);
#if defined(__WXMSW__)
    HWND hwnd = (HWND)box->GetHWND();
    SetWindowLongPtrW(hwnd, GWL_STYLE, GetWindowLongPtrW(hwnd, GWL_STYLE) | BS_MULTILINE | BS_TOP);
#elif defined(__WXGTK__)
    GtkWidget *label = gtk_bin_get_child(GTK_BIN(box->GetHandle()));
    if (!GTK_IS_LABEL(label)) return;
    gtk_label_set_line_wrap(GTK_LABEL(label), TRUE);
    gtk_label_set_xalign(GTK_LABEL(label), 0);
#else
    return;
#endif
    box->SetMinSize(wxSize(tick + lines.second + kSpare, std::max(best.y, lines.first * words.tall + 2)));
}

wxSizer *laid_out(wxWindow *window, wxSizer *sizer) {
    wxBoxSizer *round = new wxBoxSizer(wxVERTICAL);
    round->Add(line_up(window, sizer), 1, wxEXPAND | wxALL, window->FromDIP(kEdge));
    return round;
}

void fit_window(wxDialog *dialog, wxSizer *sizer, bool ok_cancel) {
    if (ok_cancel)
        sizer->Add(dialog->CreateStdDialogButtonSizer(wxOK | wxCANCEL), 0, wxEXPAND | wxTOP, dialog->FromDIP(kGroup));
    dialog->SetSizerAndFit(laid_out(dialog, sizer));
#ifndef __WXGTK__
    // before it is seen; GTK is asked to as it comes up (centre_windows)
    dialog->CentreOnScreen();
#endif
}

void refit(wxDialog *dialog) {
    wxRect at = dialog->GetRect(), middle = at.CentreIn(wxDisplay(dialog).GetClientArea());
    bool there = std::abs(at.x - middle.x) <= 2 && std::abs(at.y - middle.y) <= 2;
#ifdef __WXGTK__
    there = there && dialog->IsShown();
#endif
    // smaller than it was as well, which Fit would not make it; and laid out
    // afresh even if it comes to the same size, which Windows says nothing of
    dialog->GetSizer()->SetSizeHints(dialog);
    dialog->Layout();
    if (there) dialog->CentreOnScreen();
}

// wx asks GTK for the first thing inside the box that takes the keyboard, and
// before the window is shown there is none. The box itself knows its button.
void start_on(wxChoice *choice) {
    choice->SetFocus();
#ifdef __WXGTK__
    gtk_widget_grab_focus(choice->GetHandle());
#endif
}

// Tabbing into a text box selects its text already. A spin control's edit
// box, and a box the program puts the focus in, get only the caret at the
// start, so what was typed went in front of what was there.
void select_on_focus(wxWindow *field) {
    field->Bind(wxEVT_SET_FOCUS, [field](wxFocusEvent &evt) {
        evt.Skip();
        if (wxGetMouseState().LeftIsDown()) return;
        field->CallAfter([field] {
            if (wxSpinCtrl *s = wxDynamicCast(field, wxSpinCtrl)) s->SetSelection(-1, -1);
            else if (wxSpinCtrlDouble *d = wxDynamicCast(field, wxSpinCtrlDouble)) d->SetSelection(-1, -1);
            else if (wxTextCtrl *t = wxDynamicCast(field, wxTextCtrl)) t->SelectAll();
        });
    });
}

// GTK's buttons take more room than Windows' arrows, and one was cut off. It
// also has a box as wide as its own range needs, if it is let.
void fit_number(wxControl *box, int width, const char *longest) {
    int wide = sized(box, width).x;
#ifdef __WXGTK__
    gtk_entry_set_width_chars(GTK_ENTRY(box->GetHandle()), int(strlen(longest)));
    wide = std::max(wide, box->GetSizeFromText(longest).x);
#else
    (void)longest;
#endif
    box->SetMinSize(wxSize(wide, -1));
}

#ifdef __WXGTK__
void page_step(wxWindow *box, double step, double page) {
    gtk_spin_button_set_increments(GTK_SPIN_BUTTON(box->GetHandle()), step, page);
}

void entry_text(wxWindow *box, const wxString &text) {
    gtk_entry_set_text(GTK_ENTRY(box->GetHandle()), text.utf8_str());
}
#endif

wxWindow *typed_part(wxWindow *ctrl) {
#ifndef wxHAS_NATIVE_SPINCTRLDOUBLE
    if (wxSpinCtrlDouble *s = wxDynamicCast(ctrl, wxSpinCtrlDouble)) return s->GetText();
#endif
    return ctrl;
}

// GTK puts a number typed in a spin control into its range as it is left, and
// wx says it was left only after that. GTK's own word comes before.
void on_leaving(wxWindow *field, std::function<void()> fn) {
#ifdef __WXGTK__
    g_signal_connect_data(field->GetHandle(), "focus-out-event",
                          G_CALLBACK(+[](GtkWidget *, GdkEventFocus *, std::function<void()> *leaving) -> gboolean {
                              (*leaving)();
                              return FALSE;
                          }),
                          new std::function<void()>(std::move(fn)),
                          +[](gpointer leaving, GClosure *) { delete static_cast<std::function<void()> *>(leaving); },
                          GConnectFlags(0));
#else
    field->Bind(wxEVT_KILL_FOCUS, [fn](wxFocusEvent &e) {
        fn();
        e.Skip();
    });
#endif
}

void enable_labelled(wxWindow *ctrl, bool on) {
    ctrl->Enable(on);
    if (wxStaticText *text = wxDynamicCast(ctrl->GetPrevSibling(), wxStaticText)) text->Enable(on);
}

ReportList *caption(wxWindow *parent, wxSizer *sizer, const wxString &label, ReportList *ctrl,
                    int proportion) {
    wxStaticText *text = new wxStaticText(parent, wxID_ANY, label);
    ctrl->MoveAfterInTabOrder(text);
    ctrl->SetName(label);
    ctrl->caption_named = set_accessible(ctrl, label, "");
#ifdef __WXGTK__
    caption_not_label(text);
#endif
    ctrl->caption_text = text;
    int row = parent->FromDIP(kRow);
    sizer->Add(text, 0, wxTOP, row / 2);
    sizer->Add(ctrl, proportion, wxEXPAND | wxTOP | wxBOTTOM, row);
    return ctrl;
}

void relabel(ReportList *ctrl, const wxString &label) {
    if (ctrl->caption_text) ctrl->caption_text->SetLabel(label);
#if wxUSE_ACCESSIBILITY
    if (ctrl->caption_named) ctrl->caption_named->name = label;
#elif defined(__WXGTK__)
    name_for_orca(ctrl, label, "");
#endif
    ctrl->SetName(label);
}

// Changing an item's text tells a screen reader nothing, so the focus event
// is raised by hand. Both ways of making the control raise a real one damage
// it: clearing the focused state moves the selection, and clearing the
// selected state stops the arrow keys moving between rows. Orca passes over a
// focus event for the row it is on already, so there the row is announced as
// it now reads -- but not with a dialog just closed, since the window coming
// back has the row read anyway. On macOS the announcement itself (announce.h)
// does this job, and nothing is raised here.
void reannounce(ReportList *list, int row) {
#if defined(__WXMSW__)
    if (row < 0 || row >= list->GetItemCount()) return;
    NotifyWinEvent(EVENT_OBJECT_FOCUS, (HWND)list->GetHWND(), OBJID_CLIENT, row + 1);
#elif defined(__WXGTK__)
    if (row < 0 || row >= list->GetItemCount()) return;
    GtkWidget *top = gtk_widget_get_toplevel(list->GetHandle());
    if (!GTK_IS_WINDOW(top) || !gtk_window_is_active(GTK_WINDOW(top))) return;
    wxString text;
    for (int c = 0; c < list->Columns(); ++c) {
        wxString cell = list->GetItemText(row, c);
        if (!cell.empty()) text += (text.empty() ? "" : ", ") + cell;
    }
    announce(list, text);
#else
    (void)list;
    (void)row;
#endif
}

}  // namespace svs
