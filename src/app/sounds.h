// sounds.h -- the system's own sounds, so that a question, a failure or an
// export finished is heard as well as read.
#pragma once

namespace svs {

//: The system's exclamation: something is being asked.
void exclaim();
//: The system's critical stop: something failed.
void critical_stop();
//: The system's asterisk: something long is done. macOS has none, and is
//: silent here.
void asterisk();

}  // namespace svs
