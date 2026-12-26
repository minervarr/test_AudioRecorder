# test_AudioRecorder: tests of the Audio Recorder (plain assert(), no framework).
# The program lives in a SIBLING repository (src_AudioRecorder); the documentation in another sibling
# (doc_AudioRecorder). Nothing is nested; override the paths with the cache variables.
#
#   cmake -S test_AudioRecorder -B build -G Ninja && cmake --build build && ctest --test-dir build
#
# src_AudioRecorder needs its submodule checked out (git submodule update --init --recursive) and, for
# the GUI, the sibling repositories src_VkCanvasLbLaw and src_VulkanFontEngine (or -DVK_CANVAS_DIR=...).
# -DRECORDER_BUILD_APP=OFF builds only the engine and the tests (no Vulkan/Wayland/slangc).
cmake_minimum_required(VERSION 3.22)
project(audio_recorder_tests LANGUAGES C CXX)

set(RECORDER_SRC_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../src_AudioRecorder" CACHE PATH
    "Path of the Audio Recorder repository (src_AudioRecorder)")
set(RECORDER_DOC_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../doc_AudioRecorder" CACHE PATH
    "Path of the Audio Recorder documentation repository (doc_AudioRecorder)")

get_filename_component(RECORDER_SRC_DIR "${RECORDER_SRC_DIR}" ABSOLUTE BASE_DIR "${CMAKE_BINARY_DIR}")
get_filename_component(RECORDER_DOC_DIR "${RECORDER_DOC_DIR}" ABSOLUTE BASE_DIR "${CMAKE_BINARY_DIR}")
if(NOT EXISTS "${RECORDER_SRC_DIR}/CMakeLists.txt" OR NOT EXISTS "${RECORDER_SRC_DIR}/core/session.cc")
  message(FATAL_ERROR
    "test_AudioRecorder: the program (src_AudioRecorder) was not found at '${RECORDER_SRC_DIR}'.\n"
    "Clone/place src_AudioRecorder next to test_AudioRecorder, or pass -DRECORDER_SRC_DIR=/path/to/src_AudioRecorder.")
endif()
if(NOT EXISTS "${RECORDER_SRC_DIR}/audioengine/CMakeLists.txt")
  message(FATAL_ERROR
    "test_AudioRecorder: the audioengine submodule of '${RECORDER_SRC_DIR}' is empty. Run:\n"
    "  git -C ${RECORDER_SRC_DIR} submodule update --init --recursive")
endif()
if(NOT EXISTS "${RECORDER_DOC_DIR}/audit.tex")
  message(STATUS "test_AudioRecorder: doc_AudioRecorder not found at '${RECORDER_DOC_DIR}' (no test needs it).")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# The tests were Debug-only in the monolith; here Debug is simply the default for this repository.
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Debug CACHE STRING "Build type" FORCE)
endif()
# Same float rule as the program (the capture path moves samples untouched).
add_compile_options(-ffp-contract=off -fno-math-errno)

find_package(Threads REQUIRED)

# The program (engine, recorder_core, and the app unless RECORDER_BUILD_APP=OFF) as a subproject.
add_subdirectory("${RECORDER_SRC_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/program")

# Developer tools (moved out of src_AudioRecorder): headless capture for hardware verification and the offline
# multi-interface session aligner.
set(AE_ROOT "${RECORDER_SRC_DIR}/audioengine")
if(TARGET recorder_core)
  add_executable(multi_capture tools/multi_capture.cc)
  target_link_libraries(multi_capture PRIVATE recorder_core)
endif()
if(TARGET ae_flac)
  add_executable(session_align tools/session_align.cc "${RECORDER_SRC_DIR}/core/align.cc")
  target_include_directories(session_align PRIVATE "${RECORDER_SRC_DIR}/core" ${AE_ROOT}/backends/flac ${AE_ROOT}/core/include)
  target_link_libraries(session_align PRIVATE ae_flac)
endif()
set(SRC     "${RECORDER_SRC_DIR}")
set(AE_ROOT "${RECORDER_SRC_DIR}/audioengine")

# ---------- tests (plain assert) ----------
if(TARGET ae_flac)
    add_executable(flac_roundtrip_test tests/flac_roundtrip_test.cc)
    target_include_directories(flac_roundtrip_test PRIVATE
        ${AE_ROOT}/backends/flac ${AE_ROOT}/core/include)
    target_link_libraries(flac_roundtrip_test PRIVATE ae_flac)

    add_executable(align_test tests/align_test.cc ${SRC}/core/align.cc)
    target_include_directories(align_test PRIVATE ${SRC}/core ${AE_ROOT}/backends/flac ${AE_ROOT}/core/include)
    target_link_libraries(align_test PRIVATE ae_flac)

    add_executable(multi_test tests/multi_test.cc ${SRC}/core/multi.cc)
    target_include_directories(multi_test PRIVATE ${SRC}/core ${AE_ROOT}/backends/flac ${AE_ROOT}/core/include)
    target_link_libraries(multi_test PRIVATE ae_flac ae_usb Threads::Threads)

    add_executable(multi_session_test tests/multi_session_test.cc ${SRC}/core/multi.cc)
    target_include_directories(multi_session_test PRIVATE ${SRC}/core ${AE_ROOT}/backends/flac ${AE_ROOT}/core/include)
    target_link_libraries(multi_session_test PRIVATE ae_flac ae_usb Threads::Threads)

    enable_testing()
    add_test(NAME flac_roundtrip_test COMMAND flac_roundtrip_test)
    add_test(NAME align_test COMMAND align_test)
    add_test(NAME multi_test COMMAND multi_test)
    add_test(NAME multi_session_test COMMAND multi_session_test)
else()
    message(FATAL_ERROR "test_AudioRecorder: target ae_flac missing (libFLAC submodule not checked out in the engine: "
                        "git -C ${RECORDER_SRC_DIR}/audioengine submodule update --init).")
endif()
