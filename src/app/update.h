// update.h -- finding a newer Singing Voice Studio and putting it in place of
// this one, the way FastPlay updates itself.
//
// GitHub is asked for the newest release (.github/workflows/release.yml makes
// one for each tag), and its tag, without the "v", is set against the version
// this program was built as, SVS_VERSION in CMakeLists.txt. A newer one is
// offered with what is new in it; taken, its file is downloaded here, with a
// progress window, and unpacked beside it in the temporary folder, so a bad
// download is found while the program is still open. Then a small script is
// started that waits for the program to quit, puts the new one where this
// one is, and opens it again, and the program closes:
//
//   Windows  SingingVoiceStudio-<version>.zip, unpacked with the system's
//            tar; the script (a .bat) copies it over the program's folder.
//   macOS    SingingVoiceStudio-<version>-macos-<arch>.dmg, mounted and the
//            app copied out of it; the script swaps the .app the program
//            runs from for the new one, keeping the old until it is in place.
//
// Elsewhere, or where the program cannot write to its own folder, the
// release's page is offered in the browser instead.
//
// The web requests go through wxWebRequest: WinHTTP on Windows, NSURLSession
// on a Mac, libcurl on Linux.
#pragma once

#include <functional>
#include <memory>
#include <string>

#include <wx/string.h>

class wxWindow;

namespace svs {

//: the version this program was built as: "1.9"
const char *program_version();

struct Release {
    std::string version;    // "1.10", the tag without its "v"
    std::string notes;      // what is new, in the release's own words
    std::string page;       // the release on GitHub
    std::string download;   // this system's file, or empty if it has none
    long long size = 0;     // its size in bytes, if GitHub said
};

//: Whether version `a` comes after `b`, compared number by number: 1.10
//: after 1.9, 1.8.1 after 1.8, and 1.8.0 the same as 1.8. A leading "v" is
//: passed over, as is anything after a part's digits. A version with no
//: number in it comes after nothing.
bool later_version(const std::string &a, const std::string &b);

//: A release from GitHub's JSON for one (what /releases/latest answers),
//: with the file for this system among its assets; false, with why, if the
//: JSON is not one.
bool parse_release(const std::string &json, Release *out, std::string *error);

//: What the updater asks of the window.
struct UpdateHooks {
    //: a line in Messages
    std::function<void(const wxString &)> say;
    //: a dialog is open, so a question waits until it is closed
    std::function<bool()> busy;
    //: the song may be given up for the update (may_discard)
    std::function<bool()> may_close;
    //: close the program without asking again
    std::function<void()> quit;
};

class Updater {
public:
    Updater(wxWindow *owner, UpdateHooks hooks);
    ~Updater();
    //: Ask GitHub for the newest release. `asked`, from the Help menu: every
    //: answer is told in a window. Otherwise, at starting, only a newer
    //: version is, and the rest only in Messages.
    void check(bool asked);

    class Impl;

private:
    std::unique_ptr<Impl> impl_;
};

}  // namespace svs
