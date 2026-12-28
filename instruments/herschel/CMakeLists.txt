# Herschel (working title): editor for the Behringer UB-Xa D.

# Its own version; moduleinfo.json takes it from here. Keep it equal to
# FULL_VERSION_STR in source/version.h.
project(Herschel VERSION 0.1.0 LANGUAGES CXX)

set(HERSCHEL_OPTIONS /W4 /permissive- /utf-8)

# --- Protocol core: standard C++ only, no MIDI interface, no SDK, no window ---
add_library(herschel_core STATIC
    core/dump_receiver.cpp
    core/dump_receiver.h
    core/fields.cpp
    core/fields.h
    core/file_dump.cpp
    core/file_dump.h
    core/nrpn.cpp
    core/nrpn.h
    core/packing.cpp
    core/packing.h
    core/patch.cpp
    core/patch.h
    core/sysex_stream.cpp
    core/sysex_stream.h
    core/syx_file.cpp
    core/syx_file.h)
target_include_directories(herschel_core PUBLIC core)
target_compile_options(herschel_core PRIVATE ${HERSCHEL_OPTIONS})

# --- Session: reading from the synth on top of the TAUREON MIDI Engine --------
add_library(herschel_session STATIC
    session/device_session.cpp
    session/device_session.h
    session/document.cpp
    session/document.h
    session/model.cpp
    session/model.h)
target_include_directories(herschel_session PUBLIC session)
target_compile_options(herschel_session PRIVATE ${HERSCHEL_OPTIONS})
target_link_libraries(herschel_session PUBLIC herschel_core TaureonMidiEngine::MidiEngine)

# --- Audio return -------------------------------------------------------------
add_library(herschel_audio STATIC
    audio/return_queue.cpp
    audio/return_queue.h
    audio/sample_format.h
    audio/wasapi_capture.cpp
    audio/wasapi_capture.h)
target_include_directories(herschel_audio PUBLIC audio)
target_compile_options(herschel_audio PRIVATE ${HERSCHEL_OPTIONS})
target_compile_definitions(herschel_audio PRIVATE NOMINMAX)
target_link_libraries(herschel_audio PRIVATE ole32 avrt)

# --- The plug-in without its factory, so that the tests can drive it ----------
add_library(herschel_shell STATIC
    source/controller.cpp
    source/controller.h
    source/editor.cpp
    source/editor.h
    source/parameters.h
    source/plugin_ids.h
    source/processor.cpp
    source/processor.h
    source/state_io.h
    source/version.h
    source/widgets.cpp
    source/widgets.h)
target_include_directories(herschel_shell PUBLIC source)
target_compile_options(herschel_shell PRIVATE ${HERSCHEL_OPTIONS})
target_compile_definitions(herschel_shell PUBLIC NOMINMAX)
target_link_libraries(herschel_shell PUBLIC
    herschel_session herschel_audio TaureonMidiEngine::WinmmTransport sdk vstgui_support)

smtg_add_vst3plugin(Herschel
    PACKAGE_NAME "Herschel"
    SOURCES_LIST source/factory.cpp)
target_link_libraries(Herschel PRIVATE herschel_shell sdk)

set(HERSCHEL_TARGETS herschel_core herschel_session herschel_audio herschel_shell Herschel)

if(BUILD_TESTING)
    function(herschel_add_test target name)
        add_executable(${target} ${ARGN})
        target_compile_options(${target} PRIVATE ${HERSCHEL_OPTIONS})
        target_compile_definitions(${target} PRIVATE NOMINMAX)
        add_test(NAME herschel.${name} COMMAND ${target})
        set_tests_properties(herschel.${name} PROPERTIES TIMEOUT 120)
        set_target_properties(${target} PROPERTIES FOLDER "Herschel")
    endfunction()

    herschel_add_test(test_herschel_core core tests/test_core.cpp tests/check.h tests/synthetic.h)
    target_link_libraries(test_herschel_core PRIVATE herschel_core)

    # Optional, with dumps that are not in the repository; see the README.
    herschel_add_test(test_herschel_local_dumps local-dumps tests/test_local_banks.cpp)
    target_link_libraries(test_herschel_local_dumps PRIVATE herschel_core)
    set_tests_properties(herschel.local-dumps PROPERTIES SKIP_RETURN_CODE 77)

    herschel_add_test(test_herschel_session session tests/test_session.cpp tests/fake_transport.h)
    target_link_libraries(test_herschel_session PRIVATE
        herschel_session TaureonMidiEngine::WinmmTransport)

    herschel_add_test(test_herschel_audio audio tests/test_audio.cpp)
    target_link_libraries(test_herschel_audio PRIVATE herschel_audio)

    herschel_add_test(test_herschel_plugin plugin tests/test_plugin.cpp
        "${SDK_ROOT}/public.sdk/source/common/memorystream.cpp")
    target_link_libraries(test_herschel_plugin PRIVATE herschel_shell sdk_hosting)
endif()

set_target_properties(${HERSCHEL_TARGETS} PROPERTIES FOLDER "Herschel")
