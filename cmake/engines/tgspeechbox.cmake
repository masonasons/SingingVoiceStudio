# TGSpeechBox: Tamas Geczy's formant synthesiser, grown out of NV Access's NV
# Speech Player, with rules for joining sounds that are kept in text files, a
# pack to a language.
#
# The engine is third_party/TGSpeechBox (MIT, with NV Access's permission for
# the part of it that is theirs). Compiled are its synthesiser and the part of
# its front end that turns phonemes into the synthesiser's frames, with the US
# English pack built in. The rest is for reading text, which nothing here does,
# and for the screen readers and phones it runs on, some of which is under the
# GPL; none of that is used.
#
# Two changes, made here so the engine stays as its author wrote it:
#
#   The front end reads the pack's files out of the program instead of from a
#   folder.
#
#   The synthesiser leaves out sums whose answer it has already, or that come to
#   nothing: powers of 0 and 1, powers and exponentials of the same number at
#   every sample, the vibrato of a voice with none, and the limiter's search of
#   its last 5 ms for their loudest sample, which is the one it had until a
#   louder comes or it has passed. The sound is the same, in a third less time,
#   or half for a voice with a vocal tract of another size.
#
# Included by the root CMakeLists.txt and by tests/engines/tgspeechbox; both set
# SVS_ROOT.
set(SVS_TGSB_DIR ${SVS_ROOT}/third_party/TGSpeechBox)
set(SVS_TGSB_OUT ${CMAKE_CURRENT_BINARY_DIR}/tgspeechbox)
if(NOT EXISTS ${SVS_TGSB_DIR}/src/frontend/ipa_engine.cpp)
  message(FATAL_ERROR "third_party/TGSpeechBox is empty: git submodule update --init")
endif()

# a file of the engine's, changed a line or a few at a time, and then written out
function(svs_tgsb_read file)
  file(READ ${SVS_TGSB_DIR}/${file} text)
  string(REPLACE "\r\n" "\n" text "${text}")
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${SVS_TGSB_DIR}/${file})
  set(SVS_TGSB_TEXT "${text}" PARENT_SCOPE)
  set(SVS_TGSB_FILE ${file} PARENT_SCOPE)
endfunction()
function(svs_tgsb_patch from to)
  string(FIND "${SVS_TGSB_TEXT}" "${from}" at)
  if(at EQUAL -1)
    message(FATAL_ERROR "TGSpeechBox's ${SVS_TGSB_FILE} has changed: cannot find the line to patch: ${from}")
  endif()
  string(REPLACE "${from}" "${to}" patched "${SVS_TGSB_TEXT}")
  set(SVS_TGSB_TEXT "${patched}" PARENT_SCOPE)
endfunction()
function(svs_tgsb_write name)
  file(WRITE ${SVS_TGSB_OUT}/next/${name} "${SVS_TGSB_TEXT}")
  configure_file(${SVS_TGSB_OUT}/next/${name} ${SVS_TGSB_OUT}/${name} COPYONLY)
endfunction()

svs_tgsb_read(src/frontend/yaml_min.cpp)
svs_tgsb_patch("#include \"yaml_min.h\"\n" "#include \"yaml_min.h\"\n#include \"tgsb_pack.h\"\n")
svs_tgsb_patch("std::ifstream f(nvsp_frontend::pathFromUtf8(path), std::ios::binary)"
               "std::istringstream f(svs_tgsb_pack(path))")
svs_tgsb_patch("  if (!f) {" "  if (!svs_tgsb_has(path)) {")
svs_tgsb_write(yaml_min.cpp)

svs_tgsb_read(src/frontend/pack.cpp)
svs_tgsb_patch("#include \"pack.h\"\n" "#include \"pack.h\"\n#include \"tgsb_pack.h\"\n")
svs_tgsb_patch("fs::exists(" "svs_tgsb_has(")
svs_tgsb_write(pack.cpp)

svs_tgsb_read(src/voiceGenerator.h)
svs_tgsb_patch("        amt = pow(amt, 0.65);\n" "        if (amt != 0.0) amt = pow(amt, 0.65);\n")
svs_tgsb_patch("    double onePoleAlphaFromFc(double fcHz) const {\n"
               "    mutable double svsFc = -1.0, svsAlpha = 0.0;\n    double onePoleAlphaFromFc(double fcHz) const {\n        if (fcHz == svsFc) return svsAlpha;\n        svsFc = fcHz;\n")
svs_tgsb_patch("        return exp(-PITWO * fc / (double)sampleRate);\n"
               "        return svsAlpha = exp(-PITWO * fc / (double)sampleRate);\n")
svs_tgsb_patch("lfScale = pow(" "lfScale = sharpMul == 1.0 ? 1.0 : pow(")
svs_tgsb_patch("flowLF = pow(t, openPower) *" "flowLF = (openPower == 2.0 ? t * t : pow(t, openPower)) *")
svs_tgsb_patch("double vibrato=(sin(vibratoGen.getNext(frame->vibratoSpeed)*PITWO)*0.06*frame->vibratoPitchOffset)+1;"
               "double vibrato=frame->vibratoPitchOffset==0.0 ? 1.0 : (sin(vibratoGen.getNext(frame->vibratoSpeed)*PITWO)*0.06*frame->vibratoPitchOffset)+1;")
svs_tgsb_patch("            turbulence *= pow(" "            if (turbulence != 0.0) turbulence *= pow(")
svs_tgsb_patch("            const double meanAlpha = 1.0 - exp(-1.0 / (sampleRate * 0.020));\n"
               "            if (svsMeanAlpha == 0.0) svsMeanAlpha = 1.0 - exp(-1.0 / (sampleRate * 0.020));\n            const double meanAlpha = svsMeanAlpha;\n")
svs_tgsb_patch("    double flowNormMean;\n" "    double flowNormMean;\n    double svsMeanAlpha = 0.0;\n")
svs_tgsb_write(voiceGenerator.h)

svs_tgsb_read(src/formantGenerator.h)
svs_tgsb_patch("    double f4FreqScale;" "    double svsHs1 = 1.0, svsHs2 = 1.0, svsHs3 = 1.0;\n    double f4FreqScale;")
svs_tgsb_patch("        f4FreqScale = scale;\n"
               "        f4FreqScale = scale;\n        svsHs1 = scale != 1.0 ? pow(scale, 0.2) : 1.0;\n        svsHs2 = scale != 1.0 ? pow(scale, 0.5) : 1.0;\n        svsHs3 = scale != 1.0 ? pow(scale, 0.8) : 1.0;\n")
svs_tgsb_patch("hs1 = (f4FreqScale != 1.0) ? pow(f4FreqScale, 0.2) : 1.0;" "hs1 = svsHs1;")
svs_tgsb_patch("hs2 = (f4FreqScale != 1.0) ? pow(f4FreqScale, 0.5) : 1.0;" "hs2 = svsHs2;")
svs_tgsb_patch("hs3 = (f4FreqScale != 1.0) ? pow(f4FreqScale, 0.8) : 1.0;" "hs3 = svsHs3;")
svs_tgsb_write(formantGenerator.h)

# beside the two headers, which it takes from its own folder first
svs_tgsb_read(src/speechWaveGenerator.cpp)
svs_tgsb_patch("    int    limiterDelayIdx;    // write position in circular buffer\n"
               "    int    limiterDelayIdx;    // write position in circular buffer\n    double svsPeak = 0.0;\n")
svs_tgsb_patch("memset(limiterDelayBuf, 0, sizeof(limiterDelayBuf));"
               "memset(limiterDelayBuf, 0, sizeof(limiterDelayBuf)); svsPeak = 0.0;")
svs_tgsb_patch("                    double peakAhead = 0.0;
                    for (int li = 0; li < limiterDelayLen; ++li) {
"              "                    double peakAhead = fabs(bright);
                    if (peakAhead < svsPeak && fabs(delayed) < svsPeak) peakAhead = svsPeak;
                    else if (peakAhead < svsPeak) for (int li = 0; li < limiterDelayLen; ++li) {
")
svs_tgsb_patch("                    // Soft-knee gain from lookahead peak.\n"
               "                    svsPeak = peakAhead;\n\n                    // Soft-knee gain from lookahead peak.\n")
svs_tgsb_write(speechWaveGenerator.cpp)

# the pack, as text in the program
set(SVS_TGSB_PACKS phonemes.yaml lang/default.yaml lang/en.yaml lang/en-us.yaml)
set(SVS_TGSB_CODE "// written by cmake/engines/tgspeechbox.cmake: TGSpeechBox's US English pack\n#include \"tgsb_pack.h\"\n\n")
string(APPEND SVS_TGSB_CODE "static const struct {\n    const char *path, *text;\n} kPacks[] = {\n")
foreach(p ${SVS_TGSB_PACKS})
  svs_tgsb_read(packs/${p})
  get_filename_component(name ${p} NAME)
  string(APPEND SVS_TGSB_CODE "{\"${name}\", R\"svs_pack(${SVS_TGSB_TEXT})svs_pack\"},\n")
endforeach()
string(APPEND SVS_TGSB_CODE "};\n
static const char *find(const std::string &path) {
    std::string name = path.substr(path.find_last_of(\"/\\\\\") + 1);
    for (const auto &p : kPacks)
        if (name == p.path) return p.text;
    return nullptr;
}
bool svs_tgsb_has(const std::filesystem::path &path) { return find(path.generic_string()) != nullptr; }
std::string svs_tgsb_pack(const std::string &path) {
    const char *text = find(path);
    return text ? text : \"\";
}
")
set(SVS_TGSB_TEXT "${SVS_TGSB_CODE}")
svs_tgsb_write(tgsb_pack.cpp)
set(SVS_TGSB_TEXT "// written by cmake/engines/tgspeechbox.cmake
#pragma once
#include <filesystem>
#include <string>
//: whether a file of TGSpeechBox's pack is built in, and what is in it
bool svs_tgsb_has(const std::filesystem::path &path);
std::string svs_tgsb_pack(const std::string &path);
")
svs_tgsb_write(tgsb_pack.h)

file(GLOB SVS_TGSB_PASSES ${SVS_TGSB_DIR}/src/frontend/passes/*.cpp)
set(SVS_TGSB_ENGINE_SOURCES
  ${SVS_TGSB_DIR}/src/frame.cpp
  ${SVS_TGSB_DIR}/src/frontend/frame_emit.cpp
  ${SVS_TGSB_DIR}/src/frontend/ipa_engine.cpp
  ${SVS_TGSB_DIR}/src/frontend/ipa_normalize.cpp
  ${SVS_TGSB_DIR}/src/frontend/ipa_parser.cpp
  ${SVS_TGSB_DIR}/src/frontend/utf8.cpp
  ${SVS_TGSB_DIR}/src/frontend/voice_profile.cpp
  ${SVS_TGSB_PASSES}
  ${SVS_TGSB_OUT}/pack.cpp
  ${SVS_TGSB_OUT}/speechWaveGenerator.cpp
  ${SVS_TGSB_OUT}/tgsb_pack.cpp
  ${SVS_TGSB_OUT}/yaml_min.cpp
)

add_library(svs_tgspeechbox STATIC ${SVS_ROOT}/src/voices/tgspeechbox.cpp ${SVS_TGSB_ENGINE_SOURCES})
target_include_directories(svs_tgspeechbox PUBLIC ${SVS_ROOT}/src
                           PRIVATE ${SVS_TGSB_DIR}/src ${SVS_TGSB_DIR}/src/frontend ${SVS_TGSB_OUT})
set_target_properties(svs_tgspeechbox PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
target_compile_options(svs_tgspeechbox PRIVATE -O2)
# The engine is kept as its author wrote it; its warnings are his.
set_source_files_properties(${SVS_TGSB_ENGINE_SOURCES} PROPERTIES COMPILE_OPTIONS "-w")
target_compile_definitions(svs_tgspeechbox PUBLIC SVS_HAVE_TGSPEECHBOX=1)
# tgspeechbox.cpp uses the studio's phonology and pitch curve, which live in
# svs_core in the program; svs_core in turn links this library, and naming it
# here lets the linker go round the two again. In the engine's own test there is
# no svs_core and the test lists those sources.
target_link_libraries(svs_tgspeechbox PUBLIC $<TARGET_NAME_IF_EXISTS:svs_core>)
