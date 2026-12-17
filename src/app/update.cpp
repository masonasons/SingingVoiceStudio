#include "app/update.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <vector>

#include <json.hpp>
#include <wx/app.h>
#include <wx/button.h>
#include <wx/dialog.h>
#include <wx/file.h>
#include <wx/filefn.h>
#include <wx/log.h>
#include <wx/msgdlg.h>
#include <wx/process.h>
#include <wx/progdlg.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>
#include <wx/timer.h>
#include <wx/utils.h>
#if wxUSE_WEBREQUEST
#include <wx/webrequest.h>
#endif

#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#else
#include <spawn.h>
#include <sys/stat.h>
#include <unistd.h>
extern char **environ;
#endif

#include "app/widgets.h"
#include "core/paths.h"

// both from CMakeLists.txt, which sets them on this file alone
#ifndef SVS_VERSION
#define SVS_VERSION "0"
#endif
#ifndef SVS_UPDATE_REPO
#define SVS_UPDATE_REPO "masonasons/SingingVoiceStudio"
#endif

namespace svs {

const char *program_version() { return SVS_VERSION; }

namespace {

using json = nlohmann::json;

const std::string kAppName = "Singing Voice Studio";
const char *const kLatest = "https://api.github.com/repos/" SVS_UPDATE_REPO "/releases/latest";
const char *const kReleases = "https://github.com/" SVS_UPDATE_REPO "/releases/latest";
const char *const kUserAgent = "SingingVoiceStudio/" SVS_VERSION;

//: "v1.10.2" as 1, 10, 2: each part's leading digits, up to the first part
//: that has none
std::vector<long> version_numbers(const std::string &v) {
    std::vector<long> out;
    size_t i = (!v.empty() && (v[0] == 'v' || v[0] == 'V')) ? 1 : 0;
    while (i < v.size() && std::isdigit(static_cast<unsigned char>(v[i]))) {
        long n = 0;
        while (i < v.size() && std::isdigit(static_cast<unsigned char>(v[i]))) {
            // nine digits and no more, which a long holds everywhere
            if (n < 100000000L) n = n * 10 + (v[i] - '0');
            ++i;
        }
        out.push_back(n);
        // the next part, if a dot leads to one
        while (i < v.size() && v[i] != '.') ++i;
        if (i < v.size()) ++i;
    }
    return out;
}

//: The file the release workflow builds for the system this is running on
//: (.github/workflows/release.yml): the zip on Windows, the disk image for
//: this processor on a Mac. There is no Linux release.
bool for_this_system(const std::string &file, const std::string &version) {
#if defined(_WIN32)
    return file == "SingingVoiceStudio-" + version + ".zip";
#elif defined(__APPLE__)
#if defined(__aarch64__) || defined(__arm64__)
    return file == "SingingVoiceStudio-" + version + "-macos-arm64.dmg";
#else
    return file == "SingingVoiceStudio-" + version + "-macos-x86_64.dmg";
#endif
#else
    (void)file;
    (void)version;
    return false;
#endif
}

std::string text_of(const json &doc, const char *key) {
    auto it = doc.find(key);
    return it != doc.end() && it->is_string() ? it->get<std::string>() : std::string();
}

}  // namespace

bool later_version(const std::string &a, const std::string &b) {
    std::vector<long> x = version_numbers(a), y = version_numbers(b);
    if (x.empty()) return false;
    size_t n = std::max(x.size(), y.size());
    x.resize(n, 0);
    y.resize(n, 0);
    return x > y;
}

bool parse_release(const std::string &text, Release *out, std::string *error) {
    json doc = json::parse(text, nullptr, false);
    if (doc.is_discarded() || !doc.is_object()) {
        *error = "GitHub's answer was not a release";
        return false;
    }
    std::string tag = text_of(doc, "tag_name");
    if (version_numbers(tag).empty()) {
        *error = tag.empty() ? "the newest release has no tag" : "the newest release's tag, " + tag + ", is not a version";
        return false;
    }
    Release r;
    r.version = (tag[0] == 'v' || tag[0] == 'V') ? tag.substr(1) : tag;
    // the release's notes keep the line endings they were typed with
    std::string notes = text_of(doc, "body");
    notes.erase(std::remove(notes.begin(), notes.end(), '\r'), notes.end());
    while (!notes.empty() && (notes.back() == '\n' || notes.back() == ' ')) notes.pop_back();
    r.notes = notes;
    r.page = text_of(doc, "html_url");
    if (r.page.empty()) r.page = kReleases;
    auto assets = doc.find("assets");
    if (assets != doc.end() && assets->is_array())
        for (const json &a : *assets) {
            if (!a.is_object()) continue;
            std::string file = text_of(a, "name"), url = text_of(a, "browser_download_url");
            if (url.empty() || !for_this_system(file, r.version)) continue;
            r.download = url;
            auto size = a.find("size");
            if (size != a.end() && size->is_number_integer()) r.size = size->get<long long>();
        }
    *out = r;
    return true;
}

namespace {

// -- where the update is put together, and where it goes ---------------------

#if defined(_WIN32)
const char *const kDownloadName = "SingingVoiceStudio-update.zip";
#else
const char *const kDownloadName = "SingingVoiceStudio-update.dmg";
#endif

std::string download_path() { return join_path(temp_dir(), kDownloadName); }
//: where the new version is unpacked before the program quits
std::string staging_path() { return join_path(temp_dir(), "SingingVoiceStudio-update"); }

#ifdef _WIN32
std::string running_exe() {
    wchar_t buf[MAX_PATH * 4];
    DWORD n = GetModuleFileNameW(nullptr, buf, DWORD(sizeof buf / sizeof buf[0]));
    return narrow(std::wstring(buf, n));
}
//: the unpacked program, as the zip has it: one folder holding the lot
std::string unpacked_program() { return join_path(staging_path(), "SingingVoiceStudio"); }
#endif

#ifdef __APPLE__
//: the .app the program runs from, or empty when it is not in one
std::string running_bundle() {
    std::string macos = exe_dir();   // .../Singing Voice Studio.app/Contents/MacOS
    std::string contents = dir_name(macos), bundle = dir_name(contents);
    if (base_name(macos) != "MacOS" || base_name(contents) != "Contents" || extension_lower(bundle) != ".app")
        return "";
    return bundle;
}
//: the app as the disk image has it (scripts/build_mac.sh)
std::string unpacked_program() { return join_path(staging_path(), "Singing Voice Studio.app"); }

//: a single-quoted shell word
std::string sh_quote(const std::string &text) {
    std::string q = "'";
    for (char c : text) q += c == '\'' ? std::string("'\\''") : std::string(1, c);
    return q + "'";
}
#endif

#if !defined(_WIN32) && !defined(__APPLE__)
//: never reached: there is no release to unpack here (can_install)
std::string unpacked_program() { return staging_path(); }
#endif

//: Whether the program can put a new version in place of itself; if not,
//: why, to finish "..., so it can only be downloaded in the browser".
bool can_install(std::string *why) {
#if defined(_WIN32)
    std::string dir = exe_dir();
    std::string probe = join_path(dir, ".svs-update-check");
    wxFile f;
    {
        wxLogNull quiet;
        if (!f.Create(W(probe), true)) {
            *why = kAppName + " cannot write to its own folder, " + dir;
            return false;
        }
    }
    f.Close();
    remove_file(probe);
    return true;
#elif defined(__APPLE__)
    std::string bundle = running_bundle();
    if (bundle.empty()) {
        *why = kAppName + " is not running from its .app";
        return false;
    }
    std::string parent = dir_name(bundle);
    if (access(parent.c_str(), W_OK) != 0) {
        *why = kAppName + " cannot write to " + parent + ", where it is";
        return false;
    }
    return true;
#else
    *why = kAppName + " cannot update itself on this system";
    return false;
#endif
}

void exclaim() {
#ifdef _WIN32
    ::MessageBeep(MB_ICONEXCLAMATION);
#else
    wxBell();
#endif
}

void critical_stop() {
#ifdef _WIN32
    ::MessageBeep(MB_ICONHAND);
#else
    wxBell();
#endif
}

bool write_script(const std::string &path, const std::string &text) {
    wxFile f;
    wxLogNull quiet;
    if (!f.Create(W(path), true)) return false;
    bool ok = f.Write(text.data(), text.size()) == text.size();
    f.Close();
#ifndef _WIN32
    chmod(path.c_str(), 0755);
#endif
    return ok;
}

//: A program started and waited for without blocking: `done` is told its
//: exit code on the window's thread.
class Waiter : public wxProcess {
public:
    explicit Waiter(std::function<void(int)> done) : done_(std::move(done)) {}
    void OnTerminate(int, int status) override {
        std::function<void(int)> d;
        d.swap(done_);
        // wx is still using this object when it calls here
        if (d) wxTheApp->CallAfter([d, status] { d(status); });
        delete this;
    }

private:
    std::function<void(int)> done_;
};

bool run_waiting(const std::vector<wxString> &args, std::function<void(int)> done) {
    std::vector<std::wstring> words;
    for (const wxString &a : args) words.push_back(a.ToStdWstring());
    std::vector<const wchar_t *> argv;
    for (const std::wstring &w : words) argv.push_back(w.c_str());
    argv.push_back(nullptr);
    Waiter *w = new Waiter(std::move(done));
    if (wxExecute(argv.data(), wxEXEC_ASYNC | wxEXEC_HIDE_CONSOLE, w) == 0) {
        delete w;
        return false;
    }
    return true;
}

}  // namespace

// -- the updater ---------------------------------------------------------------

#if wxUSE_WEBREQUEST

class Updater::Impl : public wxEvtHandler {
public:
    Impl(wxWindow *owner, UpdateHooks hooks)
        : owner_(owner), hooks_(std::move(hooks)), free_timer_(this, kFreeTimer), work_timer_(this, kWorkTimer) {
        Bind(wxEVT_WEBREQUEST_STATE, &Impl::on_checked, this, kCheckRequest);
        Bind(wxEVT_WEBREQUEST_STATE, &Impl::on_download_state, this, kDownloadRequest);
        Bind(wxEVT_WEBREQUEST_DATA, &Impl::on_data, this, kDownloadRequest);
        Bind(wxEVT_TIMER, &Impl::on_free, this, kFreeTimer);
        Bind(wxEVT_TIMER, &Impl::on_work, this, kWorkTimer);
    }

    ~Impl() override {
        *alive_ = false;
        free_timer_.Stop();
        work_timer_.Stop();
        delete progress_;
    }

    //: A request still on its way would be answered to this object, so it
    //: is not deleted until the request has stopped (Updater::~Updater).
    bool busy_on_the_web() const { return phase_ == Phase::Checking || phase_ == Phase::Downloading; }

    void abandon() {
        abandoned_ = true;
        free_timer_.Stop();
        work_timer_.Stop();
        waiting_ = nullptr;
        close_progress();
        if (check_.IsOk()) check_.Cancel();
        if (download_.IsOk()) download_.Cancel();
    }

    void check(bool asked) {
        if (phase_ == Phase::Downloading || phase_ == Phase::Unpacking) {
            if (asked) hooks_.say(W(kAppName + " " + release_.version + " is already being downloaded"));
            return;
        }
        if (asked) {
            asked_ = true;
            hooks_.say("checking for updates");
        }
        if (phase_ == Phase::Checking) return;   // on its way, and it answers for both
        wxWebSession &session = wxWebSession::GetDefault();
        if (session.IsOpened()) check_ = session.CreateRequest(this, kLatest, kCheckRequest);
        if (!check_.IsOk()) {
            answered(nullptr, "the system offers no way to reach GitHub");
            return;
        }
        // GitHub refuses a request that does not say what sent it
        check_.SetHeader("User-Agent", kUserAgent);
        check_.SetHeader("Accept", "application/vnd.github+json");
        phase_ = Phase::Checking;
        check_.Start();
    }

private:
    enum { kCheckRequest = 1, kDownloadRequest, kFreeTimer, kWorkTimer };
    enum class Phase { Idle, Checking, Downloading, Unpacking };
    //: how often the progress window is brought up to date, and a question
    //: waiting for a dialog to close looks again
    static constexpr int kTick = 200;

    // -- asking GitHub ----------------------------------------------------

    void on_checked(wxWebRequestEvent &evt) {
        if (abandoned_) {
            // the window is gone: nothing is told, and this goes once the
            // request has stopped
            wxWebRequest::State s = evt.GetState();
            if (s == wxWebRequest::State_Completed || s == wxWebRequest::State_Failed ||
                s == wxWebRequest::State_Cancelled)
                finish_check();
            return;
        }
        switch (evt.GetState()) {
            case wxWebRequest::State_Completed: {
                std::string body = body_of(evt.GetResponse());
                finish_check();
                answered(&body, "");
                break;
            }
            case wxWebRequest::State_Failed: {
                std::string why = failure(evt, "GitHub");
                finish_check();
                answered(nullptr, why);
                break;
            }
            case wxWebRequest::State_Cancelled:
                finish_check();
                answered(nullptr, "the check was cancelled");
                break;
            default:
                break;   // still on its way
        }
    }

    void finish_check() {
        check_ = wxWebRequest();
        phase_ = Phase::Idle;
        if (abandoned_) wxTheApp->ScheduleForDestruction(this);
    }

    static std::string body_of(const wxWebResponse &res) {
        std::string body;
        wxInputStream *in = res.IsOk() ? res.GetStream() : nullptr;
        if (!in) return body;
        char buf[4096];
        for (;;) {
            in->Read(buf, sizeof buf);
            size_t n = in->LastRead();
            if (n == 0) break;
            body.append(buf, n);
        }
        return body;
    }

    //: why `who` could not be asked, as plainly as can be said
    static std::string failure(const wxWebRequestEvent &evt, const std::string &who) {
        const wxWebResponse &res = evt.GetResponse();
        int status = res.IsOk() ? res.GetStatus() : 0;
        if (status == 404) return who + " has no such file";
        // an hour's allowance of questions from this address is used up
        if (status == 403 || status == 429) return who + " is not answering this computer for now; try again later";
        if (status != 0) return who + " answered " + std::to_string(status);
        std::string why = evt.GetErrorDescription().utf8_string();
        return why.empty() ? who + " could not be reached" : who + " could not be reached: " + why;
    }

    //: Said in Messages; a window as well for anything asked from the Help
    //: menu, and at starting for a newer version, as FastPlay does.
    void answered(const std::string *body, const std::string &error) {
        bool asked = asked_;
        asked_ = false;
        Release r;
        std::string why = error;
        if (body && !parse_release(*body, &r, &why)) body = nullptr;
        if (!body) {
            hooks_.say(W("could not check for updates: " + why));
            if (asked)
                when_free([this, why] {
                    critical_stop();
                    wxMessageBox(W("Could not check for updates: " + why + "."), "Check for updates",
                                 wxOK | wxICON_ERROR, owner_);
                });
            return;
        }
        if (!later_version(r.version, program_version())) {
            if (!asked) return;
            std::string said = kAppName + " " + program_version() + " is the newest version";
            hooks_.say(W(said));
            when_free([this, said] {
                wxMessageBox(W(said + "."), "Check for updates", wxOK | wxICON_INFORMATION, owner_);
            });
            return;
        }
        hooks_.say(W(kAppName + " " + r.version + " is out, and this is " + program_version()));
        when_free([this, r] { offer(r); });
    }

    //: Shown once no dialog is in front, so nothing is pulled out from
    //: under one. A newer question replaces one still waiting.
    void when_free(std::function<void()> tell) {
        waiting_ = std::move(tell);
        if (!free_timer_.IsRunning()) free_timer_.Start(kTick);
    }

    void on_free(wxTimerEvent &) {
        if (!waiting_) {
            free_timer_.Stop();
            return;
        }
        if (hooks_.busy() || phase_ == Phase::Downloading || phase_ == Phase::Unpacking) return;
        free_timer_.Stop();
        std::function<void()> tell;
        tell.swap(waiting_);
        tell();
    }

    //: What is new, and whether to take it.
    void offer(const Release &r) {
        std::string why;
        bool here = !r.download.empty() && can_install(&why);
        std::string line = kAppName + " " + r.version + " is out, and this is " + program_version() + ". ";
        if (here)
            line += "Update now downloads it, closes " + kAppName + ", puts the new version in its place and opens it "
                    "again.";
        else if (r.download.empty())
            line += "The release has no download for this system; its page can be opened in the browser.";
        else
            line += why + ", so the new version can only be downloaded in the browser.";

        wxDialog dlg(owner_, wxID_ANY, W(kAppName + " " + r.version + " is out"), wxDefaultPosition, wxDefaultSize,
                     wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER);
        wxBoxSizer *outer = new wxBoxSizer(wxVERTICAL);
        wxStaticText *said = new wxStaticText(&dlg, wxID_ANY, W(line));
        said->Wrap(sized(&dlg, 560).x);
        outer->Add(said);
        new_group(&dlg, outer);
        std::string what = r.notes.empty() ? "The release says nothing of what is new." : r.notes;
        wxTextCtrl *notes = new wxTextCtrl(&dlg, wxID_ANY, W(what), wxDefaultPosition, sized(&dlg, 560, 300),
                                           wxTE_MULTILINE | wxTE_READONLY);
        labelled(&dlg, outer, "What is new", notes, 1);
        wxBoxSizer *buttons = new wxBoxSizer(wxHORIZONTAL);
        wxString take = here ? "&Update now" : (r.download.empty() ? "Open the release &page" : "&Download in the browser");
        wxButton *get = new wxButton(&dlg, wxID_OK, take);
        buttons->Add(get, 0, wxRIGHT, dlg.FromDIP(8));
        buttons->Add(new wxButton(&dlg, wxID_CANCEL, "&Not now"));
        new_group(&dlg, outer);
        outer->Add(buttons, 0, wxALIGN_RIGHT);
        get->SetDefault();
        dlg.SetEscapeId(wxID_CANCEL);
        fit_window(&dlg, outer, false);
        // where the focus goes, so what is new is read the moment it opens:
        // once it is showing, as before that the default button takes it
        dlg.CallAfter([notes] {
            notes->SetFocus();
            notes->SetInsertionPoint(0);
        });
        exclaim();
        if (dlg.ShowModal() != wxID_OK) {
            hooks_.say(W("not updated; Check for updates, on the Help menu, offers " + r.version + " again"));
            return;
        }
        if (here) {
            download(r);
            return;
        }
        const std::string &url = r.download.empty() ? r.page : r.download;
        if (wxLaunchDefaultBrowser(W(url))) {
            hooks_.say(W(r.download.empty() ? "the release's page opened in the browser"
                                            : kAppName + " " + r.version + " is downloading in the browser"));
            return;
        }
        tell_failure("The browser could not be opened. " + kAppName + " " + r.version + " is at " + url);
    }

    void tell_failure(const std::string &said) {
        hooks_.say(W(said));
        critical_stop();
        wxMessageBox(W(said), "Update", wxOK | wxICON_ERROR, owner_);
    }

    // -- downloading ------------------------------------------------------
    //
    // The request's events only take the data down and note how it ended;
    // the progress window is kept up to date, and the next step taken, on
    // the timer, never from inside the window's own Update.

    void download(const Release &r) {
        release_ = r;
        received_ = 0;
        result_ = Result::Pending;
        result_error_.clear();
        cancelling_ = false;
        {
            wxLogNull quiet;
            if (!file_.Create(W(download_path()), true)) {
                tell_failure("The update could not be downloaded: " + download_path() + " could not be written.");
                return;
            }
        }
        wxWebSession &session = wxWebSession::GetDefault();
        download_ = session.CreateRequest(this, W(r.download), kDownloadRequest);
        if (!download_.IsOk()) {
            file_.Close();
            remove_file(download_path());
            tell_failure("The update could not be downloaded: the system offers no way to reach GitHub.");
            return;
        }
        download_.SetHeader("User-Agent", kUserAgent);
        download_.SetHeader("Accept", "application/octet-stream");
        // the data comes to on_data, and is written to file_ as it does
        download_.SetStorage(wxWebRequest::Storage_None);
        phase_ = Phase::Downloading;
        hooks_.say(W("downloading " + kAppName + " " + r.version));
        open_progress(true);
        download_.Start();
        work_timer_.Start(kTick);
    }

    //: "Downloading Singing Voice Studio 1.10: 12.5 of 95.0 MB"
    std::string progress_text(long long total) const {
        char text[200];
        if (total > 0)
            std::snprintf(text, sizeof text, "Downloading %s %s: %.1f of %.1f MB", kAppName.c_str(),
                          release_.version.c_str(), received_ / 1048576.0, total / 1048576.0);
        else
            std::snprintf(text, sizeof text, "Downloading %s %s: %.1f MB", kAppName.c_str(),
                          release_.version.c_str(), received_ / 1048576.0);
        return text;
    }

    void open_progress(bool downloading) {
        delete progress_;
        if (downloading)
            // opened with its longest message, which sets its width
            progress_ = new wxProgressDialog(
                "Updating", W(progress_text(release_.size)), 1000, owner_,
                wxPD_APP_MODAL | wxPD_AUTO_HIDE | wxPD_CAN_ABORT | wxPD_ELAPSED_TIME | wxPD_REMAINING_TIME);
        else
            progress_ = new wxProgressDialog("Updating", W("Unpacking " + kAppName + " " + release_.version + "..."),
                                             1000, owner_, wxPD_APP_MODAL | wxPD_AUTO_HIDE);
    }

    void close_progress() {
        delete progress_;
        progress_ = nullptr;
    }

    void on_data(wxWebRequestEvent &evt) {
        if (result_ != Result::Pending || !file_.IsOpened()) return;
        size_t n = evt.GetDataSize();
        if (n == 0) return;
        if (file_.Write(evt.GetDataBuffer(), n) != n) {
            result_ = Result::Failed;
            result_error_ = download_path() + " could not be written; is the disk full?";
            cancelling_ = true;
            download_.Cancel();
            return;
        }
        received_ += (long long)n;
    }

    void on_download_state(wxWebRequestEvent &evt) {
        switch (evt.GetState()) {
            case wxWebRequest::State_Completed:
                if (result_ == Result::Pending) result_ = Result::Done;
                break;
            case wxWebRequest::State_Failed:
                if (result_ == Result::Pending) {
                    result_ = Result::Failed;
                    result_error_ = failure(evt, "GitHub");
                }
                break;
            case wxWebRequest::State_Cancelled:
                if (result_ == Result::Pending) result_ = Result::Cancelled;
                break;
            default:
                return;   // still on its way
        }
        download_ = wxWebRequest();
        file_.Close();
        if (abandoned_) {
            remove_file(download_path());
            phase_ = Phase::Idle;
            wxTheApp->ScheduleForDestruction(this);
        }
    }

    void on_work(wxTimerEvent &) {
        if (phase_ == Phase::Downloading) {
            if (result_ != Result::Pending && !download_.IsOk()) {
                downloaded();
                return;
            }
            if (!progress_ || cancelling_) return;
            long long total = download_.IsOk() ? download_.GetBytesExpectedToReceive() : -1;
            if (total <= 0) total = release_.size;
            int permille = total > 0 ? int(std::min<long long>(999, received_ * 1000 / total)) : 0;
            if (!progress_->Update(permille, W(progress_text(total))) && !cancelling_) {
                cancelling_ = true;
                if (download_.IsOk()) download_.Cancel();
            }
        } else if (phase_ == Phase::Unpacking) {
            if (unpack_status_ != kStillUnpacking) {
                unpacked();
                return;
            }
            if (progress_) progress_->Pulse();
        } else {
            work_timer_.Stop();
        }
    }

    void downloaded() {
        if (result_ != Result::Done) {
            stop_work();
            remove_file(download_path());
            if (result_ == Result::Cancelled) {
                hooks_.say("update cancelled");
                return;
            }
            tell_failure("The update could not be downloaded: " + result_error_ + ".");
            return;
        }
        if (release_.size > 0 && received_ != release_.size) {
            stop_work();
            remove_file(download_path());
            tell_failure("The update was not downloaded whole (" + std::to_string(received_) + " of " +
                         std::to_string(release_.size) + " bytes). Try again.");
            return;
        }
        unpack();
    }

    void stop_work() {
        work_timer_.Stop();
        close_progress();
        phase_ = Phase::Idle;
    }

    // -- unpacking --------------------------------------------------------
    //
    // Done now, while the program is open, so that a download that will not
    // unpack is said here rather than found after the program has gone.

    static constexpr int kStillUnpacking = -1000;

    void unpack() {
        std::string staging = staging_path();
        remove_tree(staging);
        std::vector<wxString> args;
#if defined(_WIN32)
        make_dirs(staging);
        // tar, on every Windows since 10, reads zips; PowerShell otherwise
        wxString tar = wxGetOSDirectory() + "\\System32\\tar.exe";
        if (wxFileExists(tar)) {
            args = {tar, "-xf", W(download_path()), "-C", W(staging)};
        } else {
            auto ps = [](std::string s) {
                std::string q;
                for (char c : s) q += c == '\'' ? std::string("''") : std::string(1, c);
                return q;
            };
            args = {"powershell.exe", "-NoProfile", "-NonInteractive", "-Command",
                    W("Expand-Archive -LiteralPath '" + ps(download_path()) + "' -DestinationPath '" + ps(staging) +
                      "' -Force")};
        }
#elif defined(__APPLE__)
        // the disk image mounted out of sight, the app copied out, and
        // the image let go of whatever happens
        const char *script =
            "set -e\n"
            "mnt=$(mktemp -d)\n"
            "trap 'hdiutil detach -quiet \"$mnt\" || hdiutil detach -force -quiet \"$mnt\"; rmdir \"$mnt\"' EXIT\n"
            "hdiutil attach -nobrowse -noautoopen -noverify -readonly -mountpoint \"$mnt\" \"$1\" >/dev/null\n"
            "mkdir -p \"$2\"\n"
            "ditto \"$mnt/Singing Voice Studio.app\" \"$2/Singing Voice Studio.app\"\n";
        args = {"/bin/sh", "-c", script, "sh", W(download_path()), W(staging)};
#endif
        phase_ = Phase::Unpacking;
        unpack_status_ = kStillUnpacking;
        open_progress(false);
        std::weak_ptr<bool> alive = alive_;
        bool started = !args.empty() && run_waiting(args, [this, alive](int status) {
            auto a = alive.lock();
            if (a && *a) unpack_status_ = status;
        });
        if (!started) unpack_status_ = -1;
    }

    void unpacked() {
        stop_work();
        std::string staging = staging_path();
        std::string program = unpacked_program();
#ifdef __APPLE__
        bool whole = dir_exists(join_path(program, "Contents/MacOS"));
#else
        bool whole = file_exists(join_path(program, "SingingVoiceStudio.exe"));
#endif
        if (unpack_status_ != 0 || !whole) {
            remove_tree(staging);
            remove_file(download_path());
            tell_failure("The update was downloaded, but could not be unpacked" +
                         (unpack_status_ != 0 ? " (the unpacking ended with " + std::to_string(unpack_status_) + ")"
                                              : std::string()) +
                         ".");
            return;
        }
        install();
    }

    // -- putting it in place ----------------------------------------------

    void install() {
        if (!hooks_.may_close()) {
            remove_tree(staging_path());
            remove_file(download_path());
            hooks_.say(W(kAppName + " " + release_.version + " was downloaded but not installed; "
                         "Check for updates, on the Help menu, offers it again"));
            return;
        }
        std::string why;
        if (!start_installer(&why)) {
            remove_tree(staging_path());
            remove_file(download_path());
            tell_failure("The update could not be installed: " + why + ".");
            return;
        }
        hooks_.say(W("installing " + kAppName + " " + release_.version + "; it opens again when it is in place"));
        hooks_.quit();
    }

    //: The script that waits for the program to quit, puts the new version
    //: in its place and opens it, started on its own.
    bool start_installer(std::string *why) {
        std::string pid = std::to_string(current_pid());
        std::string staging = staging_path(), program = unpacked_program(), dl = download_path();
#if defined(_WIN32)
        // inside double quotes nothing but % means anything to cmd
        auto q = [](std::string s) {
            while (s.size() > 3 && (s.back() == '\\' || s.back() == '/')) s.pop_back();
            std::string out = "\"";
            for (char c : s) out += c == '%' ? std::string("%%") : std::string(1, c);
            return out + "\"";
        };
        std::string exe = running_exe(), dir = exe_dir();
        std::string text =
            "@echo off\r\n"
            "chcp 65001 >nul\r\n"
            ":wait\r\n"
            "tasklist /fi \"PID eq " + pid + "\" /nh 2>nul | find \" " + pid + " \" >nul && (ping -n 2 127.0.0.1 >nul & goto wait)\r\n"
            // retried, for an antivirus still reading the old files
            "robocopy " + q(program) + " " + q(dir) + " /e /r:10 /w:1 /np /nfl /ndl /njh /njs >nul\r\n"
            "start \"\" " + q(exe) + "\r\n"
            "rmdir /s /q " + q(staging) + "\r\n"
            "del /q " + q(dl) + "\r\n"
            "(goto) 2>nul & del \"%~f0\"\r\n";
        std::string script = join_path(temp_dir(), "SingingVoiceStudio-update.bat");
        if (!write_script(script, text)) {
            *why = script + " could not be written";
            return false;
        }
        HINSTANCE h = ShellExecuteW(nullptr, L"open", widen(script).c_str(), nullptr, widen(temp_dir()).c_str(),
                                    SW_HIDE);
        if (reinterpret_cast<intptr_t>(h) <= 32) {
            remove_file(script);
            *why = "its script could not be started";
            return false;
        }
        return true;
#elif defined(__APPLE__)
        std::string bundle = running_bundle();
        std::string old_app = sh_quote(bundle), backup = sh_quote(bundle + ".old");
        // the old app kept until the new one is in place, and put back if it
        // cannot be
        std::string text =
            "#!/bin/sh\n"
            "while kill -0 " + pid + " 2>/dev/null; do sleep 0.2; done\n"
            "rm -rf " + backup + "\n"
            "if mv " + old_app + " " + backup + "; then\n"
            "  if mv " + sh_quote(program) + " " + old_app + "; then\n"
            "    rm -rf " + backup + "\n"
            "  else\n"
            "    mv " + backup + " " + old_app + "\n"
            "  fi\n"
            "fi\n"
            "xattr -dr com.apple.quarantine " + old_app + " 2>/dev/null\n"
            "rm -rf " + sh_quote(staging) + " " + sh_quote(dl) + "\n"
            "open " + old_app + "\n"
            "rm -f \"$0\"\n";
        std::string script = join_path(temp_dir(), "SingingVoiceStudio-update.sh");
        if (!write_script(script, text)) {
            *why = script + " could not be written";
            return false;
        }
        // in a session of its own, so that it outlives the program
        posix_spawnattr_t attr;
        posix_spawnattr_init(&attr);
        posix_spawnattr_setflags(&attr, POSIX_SPAWN_SETSID);
        std::string shell = "/bin/sh";
        char *argv[] = {&shell[0], &script[0], nullptr};
        pid_t child = 0;
        int err = posix_spawn(&child, "/bin/sh", nullptr, &attr, argv, environ);
        posix_spawnattr_destroy(&attr);
        if (err != 0) {
            remove_file(script);
            *why = "its script could not be started";
            return false;
        }
        return true;
#else
        (void)pid;
        (void)staging;
        (void)program;
        (void)dl;
        *why = kAppName + " cannot update itself on this system";
        return false;
#endif
    }

    enum class Result { Pending, Done, Failed, Cancelled };

    wxWindow *owner_;
    UpdateHooks hooks_;
    Phase phase_ = Phase::Idle;
    bool asked_ = false;
    bool abandoned_ = false;
    wxWebRequest check_, download_;
    //: a question waiting for the dialog in front to close
    std::function<void()> waiting_;
    wxTimer free_timer_, work_timer_;
    Release release_;
    wxFile file_;
    long long received_ = 0;
    Result result_ = Result::Pending;
    std::string result_error_;
    bool cancelling_ = false;
    int unpack_status_ = kStillUnpacking;
    wxProgressDialog *progress_ = nullptr;
    //: false once this is gone, for the unpacking's answer
    std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);
};

#else   // no wxWebRequest in this build of wxWidgets

class Updater::Impl {
public:
    Impl(wxWindow *, UpdateHooks hooks) : hooks_(std::move(hooks)) {}
    bool busy_on_the_web() const { return false; }
    void abandon() {}
    void check(bool asked) {
        if (asked) hooks_.say("this build of Singing Voice Studio cannot check for updates");
    }

private:
    UpdateHooks hooks_;
};

#endif

Updater::Updater(wxWindow *owner, UpdateHooks hooks) : impl_(new Impl(owner, std::move(hooks))) {}

Updater::~Updater() {
    if (impl_ && impl_->busy_on_the_web()) {
        // a request on its way answers to the updater: it is cancelled, and
        // the updater deletes itself once it has stopped
        impl_->abandon();
        impl_.release();
    }
}

void Updater::check(bool asked) { impl_->check(asked); }

}  // namespace svs
