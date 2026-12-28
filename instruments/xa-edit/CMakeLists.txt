# XaEdit (working title): editor for the Behringer UB-Xa D.

# Its own version; moduleinfo.json takes it from here. Keep it equal to
# FULL_VERSION_STR in source/version.h.
project(XaEdit VERSION 0.1.0 LANGUAGES CXX)

set(XAEDIT_OPTIONS /W4 /permissive- /utf-8)

# --- Protocol core: standard C++ only, no MIDI interface, no SDK, no window ---
add_library(xaedit_core STATIC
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
target_include_directories(xaedit_core PUBLIC core)
target_compile_options(xaedit_core PRIVATE ${XAEDIT_OPTIONS})

# --- Session: reading from the synth on top of the TAUREON MIDI Engine --------
add_library(xaedit_session STATIC
    session/device_session.cpp
    session/device_session.h
    session/document.cpp
    session/document.h
    session/model.cpp
    session/model.h)
target_include_directories(xaedit_session PUBLIC session)
target_compile_options(xaedit_session PRIVATE ${XAEDIT_OPTIONS})
target_link_libraries(xaedit_session PUBLIC xaedit_core TaureonMidiEngine::MidiEngine)

# --- Audio return -------------------------------------------------------------
add_library(xaedit_audio STATIC
    audio/return_queue.cpp
    audio/return_queue.h
    audio/sample_format.h
    audio/wasapi_capture.cpp
    audio/wasapi_capture.h)
target_include_directories(xaedit_audio PUBLIC audio)
target_compile_options(xaedit_audio PRIVATE ${XAEDIT_OPTIONS})
target_compile_definitions(xaedit_audio PRIVATE NOMINMAX)
target_link_libraries(xaedit_audio PRIVATE ole32 avrt)

# --- The plug-in without its factory, so that the tests can drive it ----------
add_library(xaedit_shell STATIC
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
target_include_directories(xaedit_shell PUBLIC source)
target_compile_options(xaedit_shell PRIVATE ${XAEDIT_OPTIONS})
target_compile_definitions(xaedit_shell PUBLIC NOMINMAX)
target_link_libraries(xaedit_shell PUBLIC
    xaedit_session xaedit_audio TaureonMidiEngine::WinmmTransport sdk vstgui_support)

smtg_add_vst3plugin(XaEdit
    PACKAGE_NAME "XaEdit"
    SOURCES_LIST source/factory.cpp)
target_link_libraries(XaEdit PRIVATE xaedit_shell sdk)

set(XAEDIT_TARGETS xaedit_core xaedit_session xaedit_audio xaedit_shell XaEdit)

if(BUILD_TESTING)
    function(xaedit_add_test target name)
        add_executable(${target} ${ARGN})
        target_compile_options(${target} PRIVATE ${XAEDIT_OPTIONS})
        target_compile_definitions(${target} PRIVATE NOMINMAX)
        add_test(NAME xa-edit.${name} COMMAND ${target})
        set_tests_properties(xa-edit.${name} PROPERTIES TIMEOUT 120)
        set_target_properties(${target} PROPERTIES FOLDER "XaEdit")
    endfunction()

    xaedit_add_test(test_xaedit_core core tests/test_core.cpp tests/check.h tests/synthetic.h)
    target_link_libraries(test_xaedit_core PRIVATE xaedit_core)

    # Optional, with dumps that are not in the repository; see the README.
    xaedit_add_test(test_xaedit_local_dumps local-dumps tests/test_local_banks.cpp)
    target_link_libraries(test_xaedit_local_dumps PRIVATE xaedit_core)
    set_tests_properties(xa-edit.local-dumps PROPERTIES SKIP_RETURN_CODE 77)

    xaedit_add_test(test_xaedit_session session tests/test_session.cpp tests/fake_transport.h)
    target_link_libraries(test_xaedit_session PRIVATE
        xaedit_session TaureonMidiEngine::WinmmTransport)

    xaedit_add_test(test_xaedit_audio audio tests/test_audio.cpp)
    target_link_libraries(test_xaedit_audio PRIVATE xaedit_audio)

    xaedit_add_test(test_xaedit_plugin plugin tests/test_plugin.cpp
        "${SDK_ROOT}/public.sdk/source/common/memorystream.cpp")
    target_link_libraries(test_xaedit_plugin PRIVATE xaedit_shell sdk_hosting)
endif()

set_target_properties(${XAEDIT_TARGETS} PROPERTIES FOLDER "XaEdit")
