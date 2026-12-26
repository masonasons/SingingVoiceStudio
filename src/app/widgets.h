// widgets.h -- the pieces every window here is built from, and what makes
// them read properly with a screen reader.
//
// Everything is built to be used without seeing it. Every control states its
// own accessible name rather than leaving Windows to guess it from whatever
// static text happens to precede it, which is wrong more often than not, and
// a spin control's edit box -- a separate window wx does not wrap -- is moved
// to sit behind its own caption, which is where Windows looks.
//
// The lists are the one place the platforms part. wxListCtrl in report mode
// is the native control on Windows and a screen reader reads it as it is.
// On macOS it is not native: wxWidgets draws it itself, and what reaches
// VoiceOver is an empty box. wxDataViewListCtrl there is a real NSOutlineView
// and is read properly, so ReportList is that on macOS and wxListCtrl on
// Windows, with the small part of wxListCtrl's interface this program uses
// over whichever is right, so nothing above it has to care. On Linux it is
// as on macOS: wxDataViewListCtrl is GTK's own GtkTreeView, which Orca reads.
// wxGTK names no control to Orca, though, so the names go to ATK directly.
#pragma once

#include <functional>
#include <initializer_list>
#include <set>
#include <string>
#include <vector>

#include <wx/wx.h>
#include <wx/listctrl.h>
#include <wx/spinctrl.h>
#include <wx/timer.h>
#if wxUSE_ACCESSIBILITY
#include <wx/access.h>
#endif

#if defined(__WXMSW__)
#define SVS_NATIVE_LISTCTRL 1
#else
#define SVS_NATIVE_LISTCTRL 0
#include <wx/dataview.h>
#endif

namespace svs {

wxString W(const std::string &utf8);
std::string U(const wxString &s);

//: A label with the keys named as this platform names them: Ctrl and Alt on
//: Windows, Cmd and Option on macOS. Only the words before any tab are
//: changed; wx reads the accelerator after the tab itself, and already
//: puts Ctrl on the Command key on a Mac. On Linux the keys bigger_step
//: answers to are named, in the accelerator as well.
wxString K(const char *label);
//: The arrow a key stands for with Alt and Shift, or 0. Orca keeps Alt+Shift
//: with the arrows, Home and End for moving about a table, and a list is one,
//: so on Linux the bigger steps are Alt with Page Up and Page Down, an
//: octave, and with End and Home, twice and half as long. Alt+Shift with the
//: arrows does the same wherever it gets through. Always 0 elsewhere.
int bigger_step(const wxKeyEvent &evt);
//: Called once, before any window: has the text of every message box read
//: out on Linux. Elsewhere it is read as it is, and this does nothing.
void read_message_boxes();
//: Called once, before any window: has every window that comes up over another
//: open in the middle of the screen, as the main one does, wherever that has
//: been moved to. The system's own are among them, its messages and pickers.
void centre_windows();
//: Called before a window is shown, once it has its size and place: has it
//: open there, or maximized, and go back there from being maximized.
void open_as_put(wxTopLevelWindow *window, bool maximized);
//: True on macOS, where some keys are the system's own (Cmd+H hides the
//: program) and have to be given up.
bool is_mac();

//: A size as it is at Windows' usual text, made right for the text `window`
//: has: `x` goes by how wide its letters are and `y` by how tall, so that what
//: is written still fits where the text is larger, as it is on Linux, on a
//: display scaled up, or chosen so. -1 stays -1.
wxSize sized(const wxWindow *window, int x, int y = -1);

#if SVS_NATIVE_LISTCTRL
//: A report list. wx.ListCtrl is native, and accessible, on Windows.
class ReportList : public wxListCtrl {
public:
    ReportList(wxWindow *parent, long style = wxLC_REPORT, const wxSize &size = wxDefaultSize);
#else
//: The same interface over the control macOS exposes to VoiceOver, and GTK
//: to Orca.
class ReportList : public wxDataViewListCtrl {
public:
    ReportList(wxWindow *parent, long style = wxLC_REPORT, const wxSize &size = wxDefaultSize);
    long InsertColumn(long col, const wxString &heading, int format = wxLIST_FORMAT_LEFT,
                      int width = -1);
    long InsertItem(long index, const wxString &label);
    bool SetItem(long index, int column, const wxString &label);
    int GetItemCount() const { return int(wxDataViewListCtrl::GetItemCount()); }
    //: the columns InsertColumn added, and what a row shows in one of them
    int Columns() const { return cols_; }
    wxString GetItemText(int index, int column) const {
        return GetTextValue(unsigned(index), unsigned(column + (checks_ ? 1 : 0)));
    }
#endif
    //: A column, after the others, no narrower than `width` (sized). What room
    //: the list has over goes to the columns by their `share` of it, up to
    //: twice the width: any more would only set what a row says far apart, for
    //: whoever sees a part of the screen at a time. One dragged to another
    //: width is left as it was put, and so are the rest.
    void AddColumn(const wxString &heading, int width, int share = 0);

    std::vector<int> SelectedRows() const;
    int FirstSelected() const;
    //: the row the keyboard is on, or -1
    int FocusedRow() const;
    void SelectRow(int index, bool on = true);
    void FocusRow(int index);

    //: What the window does when a row is activated (Enter, or a double
    //: click), when the selection moves, and when a key is pressed with the
    //: list focused. These stand in for Bind, since the events differ
    //: between the two controls.
    void OnActivated(std::function<void()> fn);
    void OnSelected(std::function<void()> fn);
    void OnKey(std::function<void(wxKeyEvent &)> fn);
    //: What the window does when a context menu is asked for: the
    //: application key, Shift+F10 or a right click. `at` is where in the
    //: list it goes: below the row the keyboard is on when the keyboard
    //: asked, or wxDefaultPosition for where the mouse is.
    void OnContextMenu(std::function<void(wxPoint at)> fn);

    //: A box to tick on every row, ticked and unticked with Space. Called
    //: before the columns are added.
    void EnableChecks();
    bool IsChecked(int index) const;
    //: ticks a row without OnChecked hearing of it
    void SetChecked(int index, bool on);
    //: what the window does when a row is ticked or unticked from the keyboard
    //: or the mouse
    void OnChecked(std::function<void(int)> fn);

    //: the caption above it, and the name a screen reader reads, together
    wxStaticText *caption_text = nullptr;
    class Named *caption_named = nullptr;

private:
    struct Column {
        int least, share;
        int given;   // the width spread gave it, or 0
    };
    std::vector<Column> columns_;
    bool dragged_ = false, resized_ = false;
    void on_resized(wxSizeEvent &evt);
    void spread();
    int width_of(int column) const;
    void set_width(int column, int width);
    std::function<void(int)> checked_;
    bool setting_ = false;
#ifdef __WXGTK__
    //: has GTK, and so Orca, take up what a row now holds: the row the
    //: keyboard is on once the changes pause or the keyboard goes elsewhere,
    //: and any other when the keyboard gets there
    void row_changed(int index);
    void tell_row();
    void focus_cell();
    std::set<int> untold_;
    wxTimer pause_;

public:
    ~ReportList() override;
    void DeleteAllItems();

private:
#endif
#if !SVS_NATIVE_LISTCTRL
    void on_space(wxKeyEvent &evt);
    bool checks_ = false;
    //: Keys the native table claims for itself as well: Option and Command
    //: with the arrows mean "go to the end of the list" to an NSTableView,
    //: and the editor uses those same combinations to transpose a note and
    //: to change its length. The window is given first refusal on them.
    static bool contested(const wxKeyEvent &evt);
    bool owns_focus() const;
    void on_char_hook(wxKeyEvent &evt);
    int cols_ = 0;
    std::function<void(wxKeyEvent &)> key_;
#endif
};

#if wxUSE_ACCESSIBILITY
//: Gives one control the name and description a screen reader reads. The
//: name is kept to a word or two; what the field wants goes in the
//: description, which is read after it and can be turned off.
class Named : public wxAccessible {
public:
    Named(wxWindow *win, const wxString &name, const wxString &hint = "")
        : wxAccessible(win), name(name), hint(hint) {}
    wxAccStatus GetName(int childId, wxString *out) override;
    wxAccStatus GetDescription(int childId, wxString *out) override;
    wxString name, hint;
};
#else
class Named {
public:
    wxString name;
};
#endif

//: A caption beside a control, and the same words to a screen reader. A box of
//: several lines has its caption above it instead, and then `proportion` is
//: its share of the window's height, where for any other control it is of the
//: row's width.
wxWindow *labelled(wxWindow *parent, wxSizer *sizer, const wxString &label, wxWindow *ctrl,
                   int proportion = 0, const wxString &hint = "");
//: Grey a captioned control and its caption together: a screen reader reads
//: the caption of a greyed control as text of the window's own.
void enable_labelled(wxWindow *ctrl, bool on);
//: Has a window about to be shown start with the keyboard on `choice`. GTK
//: has it on OK instead if it is only asked to focus it.
void start_on(wxChoice *choice);
//: A field's text selected whenever the keyboard is put on it, so that what
//: is typed replaces it; not on a click, which places the caret. A spin
//: control given a caption (labelled) is one already.
void select_on_focus(wxWindow *field);
//: A box for a number made `width` wide (sized), or what its two buttons and
//: `longest`, the longest number it is for, need if that is more. The boxes
//: of whole numbers all take -1200, so that they are the same width.
void fit_number(wxControl *box, int width, const char *longest = "-1200");
//: Where a control is typed in: the control itself, except a spin control for
//: decimals on Windows and the Mac, which wx makes of a text box and arrows
//: in a window of their own that never has the keyboard itself.
wxWindow *typed_part(wxWindow *ctrl);
#ifdef __WXGTK__
//: How far Up and Down, and Page Up and Page Down, move spin control `box`:
//: GTK has Page Up move ten times what Up does, and wx no way to change it.
void page_step(wxWindow *box, double step, double page);
//: `text` put in spin control `box` as it is, out of range or not a number:
//: wx would give GTK a number as a number, and GTK put it into range at once.
void entry_text(wxWindow *box, const wxString &text);
#endif
//: Has `fn` called as the keyboard leaves a field, while what was typed is
//: still in it.
void on_leaving(wxWindow *field, std::function<void()> fn);
//: A caption above a control that fills the window, such as a list.
ReportList *caption(wxWindow *parent, wxSizer *sizer, const wxString &label, ReportList *ctrl,
                    int proportion = 1);
// How the windows are laid out. A window's contents are one column: fields
// (labelled), lists (caption) and what goes between them, a little apart, with
// more room between one group of them and the next. fit_window lines the fields
// up, all starting where the widest caption ends, a long one going on to
// another line: its words stay one text, as a screen reader finds it.

//: A button or a tick box, in a row of its own.
void put(wxSizer *sizer, wxWindow *control);
//: Several side by side, or, with `under_field`, below the field before them.
void put(wxSizer *sizer, std::initializer_list<wxWindow *> controls, bool under_field = false);
//: One beside a captioned field, as Browse is.
void put_beside(wxWindow *field, wxWindow *control);
//: Room before another group of fields.
void new_group(wxWindow *window, wxSizer *sizer);
//: Where the fields a tick box turns on go: set in from it, to be seen to be
//: its own.
wxSizer *under_tick(wxWindow *window, wxSizer *sizer);
//: A tick box's words on as many lines as it takes to be no wider than
//: `width` (sized).
void wrap_tick(wxCheckBox *box, int width);
//: Has every caption in `sizer` take the same room, so that the fields start
//: one below the other. Gives it back.
wxSizer *line_up(wxWindow *window, wxSizer *sizer);
//: The same, with the room every window has round its contents: the sizer to
//: give the window.
wxSizer *laid_out(wxWindow *window, wxSizer *sizer);
//: Gives a dialog its contents, laid_out, with OK and Cancel below them
//: unless it has buttons of its own, and the size they need.
void fit_window(wxDialog *dialog, wxSizer *sizer, bool ok_cancel = true);

//: The size a dialog needs now that something in it is shown or hidden, and
//: the middle of the screen again, unless it has been moved from there.
void refit(wxDialog *dialog);

//: Change a captioned list's label and what is read out with it, together.
void relabel(ReportList *ctrl, const wxString &label);
//: Ask a screen reader to read a row again after its contents changed.
void reannounce(ReportList *list, int row);

}  // namespace svs
