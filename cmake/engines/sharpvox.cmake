# SharpVox TTS: a formant synthesiser in the manner of Klatt's, with DECtalk's
# phonemes.
#
# The engine is third_party/SharpVoxTTS (MIT, C99), compiled as it is: only the
# part that turns phonemes into sound -- the phoneme processor, the renderer,
# its pitch interpolator and tables, the synthesiser, the voice presets and the
# profile one of them is shaped by, and the helpers they share. The
# dictionary, the letter-to-sound rules and the Japanese reader are for reading
# text, which nothing here does, and are most of its size, so they are left out.
#
# Two changes to the synthesiser, made here so the engine stays as its author
# wrote it:
#
#   Its output stage is 12 dB lower. Sung vowels held at full voice go past its
#   16-bit full scale, which it clips; src/voices/sharpvox.cpp gives the 12 dB
#   back in floats.
#
#   A high note is not taken for a strained one. It has the voice crack on a
#   note far above the ones before it, which it goes by as the pitch the speaker
#   is comfortable at; in a song a leap is what is written, so each note is
#   taken as its own.
#
# Included by the root CMakeLists.txt and by tests/engines/sharpvox; both set
# SVS_ROOT.
set(SVS_SHARPVOX_DIR ${SVS_ROOT}/third_party/SharpVoxTTS)
if(NOT EXISTS ${SVS_SHARPVOX_DIR}/src/Synthesizer.c)
  message(FATAL_ERROR "third_party/SharpVoxTTS is empty: git submodule update --init")
endif()

file(READ ${SVS_SHARPVOX_DIR}/src/Synthesizer.c SVS_SHARPVOX_SYNTH)
macro(svs_sharpvox_patch from to)
  string(FIND "${SVS_SHARPVOX_SYNTH}" "${from}" at)
  if(at EQUAL -1)
    message(FATAL_ERROR "Synthesizer.c has changed: cannot find the line to patch: ${from}")
  endif()
  string(REPLACE "${from}" "${to}" SVS_SHARPVOX_SYNTH "${SVS_SHARPVOX_SYNTH}")
endmacro()
svs_sharpvox_patch("s->_outputGain   = 4.10f;" "s->_outputGain   = 4.10f / 4.0f;")
svs_sharpvox_patch("0.995f * s->_f0Ref + 0.005f * f0Now;" "f0Now;")
# its headers are named as ../include/, which from the build folder is the
# include path's
string(REPLACE "#include \"../include/" "#include \"" SVS_SHARPVOX_SYNTH "${SVS_SHARPVOX_SYNTH}")
file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/sharpvox/next/Synthesizer.c "${SVS_SHARPVOX_SYNTH}")
configure_file(${CMAKE_CURRENT_BINARY_DIR}/sharpvox/next/Synthesizer.c
               ${CMAKE_CURRENT_BINARY_DIR}/sharpvox/Synthesizer.c COPYONLY)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${SVS_SHARPVOX_DIR}/src/Synthesizer.c)

set(SVS_SHARPVOX_ENGINE_SOURCES
  ${SVS_SHARPVOX_DIR}/src/AudioProcessor.c
  ${SVS_SHARPVOX_DIR}/src/SpeechRenderer.c
  ${SVS_SHARPVOX_DIR}/src/PitchInterpolator.c
  ${SVS_SHARPVOX_DIR}/src/Tables.c
  ${SVS_SHARPVOX_DIR}/src/SynthData.c
  ${SVS_SHARPVOX_DIR}/src/Frame.c
  ${SVS_SHARPVOX_DIR}/src/VoiceData.c
  ${SVS_SHARPVOX_DIR}/src/VoicePresets.c
  ${SVS_SHARPVOX_DIR}/src/IdentityProfiles.c
  ${SVS_SHARPVOX_DIR}/src/Helpers.c
  ${SVS_SHARPVOX_DIR}/src/stb_ds.c
  ${CMAKE_CURRENT_BINARY_DIR}/sharpvox/Synthesizer.c
)

add_library(svs_sharpvox STATIC ${SVS_ROOT}/src/voices/sharpvox.cpp ${SVS_SHARPVOX_ENGINE_SOURCES})
target_include_directories(svs_sharpvox PUBLIC ${SVS_ROOT}/src PRIVATE ${SVS_SHARPVOX_DIR}/include)
set_target_properties(svs_sharpvox PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON C_STANDARD 99 C_STANDARD_REQUIRED ON)
target_compile_options(svs_sharpvox PRIVATE -O2)
# The engine is kept as its author wrote it; its warnings are his.
set_source_files_properties(${SVS_SHARPVOX_ENGINE_SOURCES} PROPERTIES COMPILE_OPTIONS "-w")
target_compile_definitions(svs_sharpvox PUBLIC SVS_HAVE_SHARPVOX=1)
# sharpvox.cpp uses the studio's phonology and pitch curve, which live in
# svs_core in the program; svs_core in turn links this library, and naming it
# here lets the linker go round the two again. In the engine's own test there is
# no svs_core and the test lists those sources.
target_link_libraries(svs_sharpvox PUBLIC $<TARGET_NAME_IF_EXISTS:svs_core>)
if(NOT WIN32)
  target_link_libraries(svs_sharpvox PUBLIC m)
endif()
