#include "app/sounds.h"

#include <wx/utils.h>

#if defined(__WXMSW__)
#include <windows.h>
#elif defined(__WXGTK__)
#include <dlfcn.h>
#endif

namespace svs {

#ifdef __WXGTK__
namespace {

// The desktop's sound theme, by the names freedesktop.org gives its sounds,
// through libcanberra. It is loaded by hand, as a desktop has it or does
// without: wxBell, all there is otherwise, is silent on many of them.
struct Canberra {
    typedef int (*Create)(void **);
    typedef int (*Play)(void *, unsigned, ...);
    void *context = nullptr;
    Play play = nullptr;
    Canberra() {
        void *lib = dlopen("libcanberra.so.0", RTLD_LAZY | RTLD_LOCAL);
        if (!lib) return;
        Create create = reinterpret_cast<Create>(dlsym(lib, "ca_context_create"));
        play = reinterpret_cast<Play>(dlsym(lib, "ca_context_play"));
        if (!create || !play || create(&context) != 0) context = nullptr;
    }
};

void theme_sound(const char *name) {
    static Canberra canberra;
    if (canberra.context && canberra.play(canberra.context, 0, "event.id", name, static_cast<char *>(nullptr)) == 0)
        return;
    wxBell();
}

}  // namespace
#endif

void exclaim() {
#if defined(__WXMSW__)
    ::MessageBeep(MB_ICONEXCLAMATION);
#elif defined(__WXGTK__)
    theme_sound("dialog-warning");
#else
    wxBell();
#endif
}

void critical_stop() {
#if defined(__WXMSW__)
    ::MessageBeep(MB_ICONHAND);
#elif defined(__WXGTK__)
    theme_sound("dialog-error");
#else
    wxBell();
#endif
}

void asterisk() {
#if defined(__WXMSW__)
    ::MessageBeep(MB_ICONASTERISK);
#elif defined(__WXGTK__)
    theme_sound("dialog-information");
#endif
}

}  // namespace svs
