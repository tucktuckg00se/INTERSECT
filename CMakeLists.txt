cmake_minimum_required(VERSION 3.22)

if(APPLE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "Minimum macOS version")
endif()

set(INTERSECT_VERSION "" CACHE STRING "Plugin version (injected by CI, or auto-detected from git tag)")
if(INTERSECT_VERSION STREQUAL "")
    find_package(Git QUIET)
    if(Git_FOUND OR GIT_FOUND)
        execute_process(
            COMMAND "${GIT_EXECUTABLE}" describe --tags --match "v*" --abbrev=0
            WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
            OUTPUT_VARIABLE _git_tag
            ERROR_QUIET
            OUTPUT_STRIP_TRAILING_WHITESPACE
        )
        string(REGEX REPLACE "^v" "" _git_version "${_git_tag}")
        if(_git_version STREQUAL "")
            set(_git_version "0.0.0")
        endif()
    else()
        set(_git_version "0.0.0")
    endif()
    set(INTERSECT_VERSION "${_git_version}")
endif()
project(Intersect)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Sanitizer builds for the tests (GCC/Clang), e.g. -DINTERSECT_SANITIZE=address,undefined (CI)
# or -DINTERSECT_SANITIZE=thread. Applies to everything configured below, so use its own build dir.
set(INTERSECT_SANITIZE "" CACHE STRING "Sanitizers for a test build, e.g. address,undefined or thread")
if(INTERSECT_SANITIZE)
    add_compile_options(-fsanitize=${INTERSECT_SANITIZE} -fno-omit-frame-pointer)
    add_link_options(-fsanitize=${INTERSECT_SANITIZE})
    # realtime (Clang 20+): processBlock becomes [[clang::nonblocking]] (see PluginProcessor.h).
    # The compile-time effect analysis would flag every JUCE call, so only the run-time check is on.
    if(INTERSECT_SANITIZE MATCHES "realtime")
        add_compile_definitions(INTERSECT_RTSAN=1)
        add_compile_options(-Wno-function-effects -Wno-perf-constraint-implies-noexcept)
    endif()
endif()

set(INTERSECT_ORT_VERSION "1.24.2" CACHE STRING "ONNX Runtime version the plugin is compiled against")
set(INTERSECT_ORT_HEADERS_ROOT "" CACHE PATH "Optional path to a prebuilt ONNX Runtime package containing include/ (skips header download)")

# ONNX Runtime is not shipped with the plugin. The user downloads a runtime bundle
# (CPU or GPU) on demand via the in-plugin Stem Separation menu. At build time we
# only need the C/C++ API headers so the plugin can compile; the shared library is
# loaded at runtime from the user's chosen bundle path.
set(INTERSECT_HAS_ONNX_RUNTIME OFF)
set(_intersect_ort_supported ON)
if(APPLE)
    if(CMAKE_OSX_ARCHITECTURES STREQUAL "x86_64"
       OR (NOT CMAKE_OSX_ARCHITECTURES AND CMAKE_SYSTEM_PROCESSOR STREQUAL "x86_64"))
        message(STATUS "macOS x86_64: ORT 1.24+ has no x64 package — stem separation disabled")
        set(_intersect_ort_supported OFF)
    endif()
endif()

if(_intersect_ort_supported)
    if(INTERSECT_ORT_HEADERS_ROOT STREQUAL "")
        include(FetchContent)
        # URLs are tried in order. Microsoft's release first; the intersect-tools ORT release of the same
        # version ships the same include/ and keeps builds working when Microsoft's download is unavailable.
        set(_intersect_ort_fetch_args
            URL "https://github.com/microsoft/onnxruntime/releases/download/v${INTERSECT_ORT_VERSION}/onnxruntime-linux-x64-${INTERSECT_ORT_VERSION}.tgz"
                "https://github.com/tucktuckg00se/intersect-tools/releases/download/ort-${INTERSECT_ORT_VERSION}/onnxruntime-linux-x64-cpu.zip"
        )
        if(CMAKE_VERSION VERSION_GREATER_EQUAL "3.24")
            list(APPEND _intersect_ort_fetch_args DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
        endif()
        # Use the smallest official tarball just for headers. The CPU Linux package
        # is ~8 MB and contains the full public include tree shared by every platform.
        FetchContent_Declare(onnxruntime_headers ${_intersect_ort_fetch_args})
        FetchContent_MakeAvailable(onnxruntime_headers)
        set(INTERSECT_ORT_HEADERS_ROOT "${onnxruntime_headers_SOURCE_DIR}")
    endif()

    if(EXISTS "${INTERSECT_ORT_HEADERS_ROOT}/include/onnxruntime_cxx_api.h")
        set(INTERSECT_HAS_ONNX_RUNTIME ON)
    else()
        message(WARNING "INTERSECT_ORT_HEADERS_ROOT does not contain include/onnxruntime_cxx_api.h; stem separation will be disabled")
    endif()
endif()

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/JUCE JUCE)

# Which decoder reads a file must not change between versions, or slices in saved projects end up at other
# positions: MP3s use the system's decoder on Windows and macOS (JUCE 9 would put its own first) and JUCE's
# on Linux, which has none.
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    add_compile_definitions(JUCE_USE_MP3AUDIOFORMAT=1)
else()
    add_compile_definitions(JUCE_USE_MP3AUDIOFORMAT=0)
endif()
add_compile_definitions(JUCE_USE_OPUS=0)
# Not used here, and on Linux the plugin would export libwebp's functions, which can clash with a host's own copy.
add_compile_definitions(JUCE_USE_WEBP=0)

# --- Bungee (built as static library) ---
set(BUNGEE_ROOT ${CMAKE_CURRENT_SOURCE_DIR}/bungee)

# pffft (C library used by Bungee)
add_library(pffft STATIC EXCLUDE_FROM_ALL
    ${BUNGEE_ROOT}/submodules/pffft/pffft.c
    ${BUNGEE_ROOT}/submodules/pffft/fftpack.c
)
set_target_properties(pffft PROPERTIES POSITION_INDEPENDENT_CODE ON)
if (MSVC)
    target_compile_options(pffft PRIVATE /fp:fast)
    target_compile_definitions(pffft PRIVATE _USE_MATH_DEFINES)
else()
    target_compile_options(pffft PRIVATE -ffast-math -fno-finite-math-only -fno-exceptions)
endif()

# Bungee library
file(GLOB BUNGEE_SOURCES "${BUNGEE_ROOT}/src/*.cpp")
add_library(bungee_lib STATIC EXCLUDE_FROM_ALL ${BUNGEE_SOURCES})
set_target_properties(bungee_lib PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(bungee_lib PRIVATE
    ${BUNGEE_ROOT}/submodules/eigen
    ${BUNGEE_ROOT}/submodules
    ${BUNGEE_ROOT}
    $<$<CXX_COMPILER_ID:MSVC>:${CMAKE_CURRENT_SOURCE_DIR}/src/audio/msvc_compat>
)
target_include_directories(bungee_lib PUBLIC ${BUNGEE_ROOT})
target_compile_definitions(bungee_lib PRIVATE
    BUNGEE_SELF_TEST=0
    eigen_assert=BUNGEE_ASSERT1
    EIGEN_DONT_PARALLELIZE=1
    BUNGEE_VERSION="0.0.0"
)
if (MSVC)
    target_compile_options(bungee_lib PRIVATE /W0
        /FI${CMAKE_CURRENT_SOURCE_DIR}/src/audio/bungee_msvc_compat.h)
    target_compile_definitions(bungee_lib PRIVATE _USE_MATH_DEFINES)
else()
    target_compile_options(bungee_lib PRIVATE -fwrapv -w)
endif()
target_link_libraries(bungee_lib PRIVATE pffft)

# --- VelociLoops (REX2 loop import, built as static library) ---
set(VELOCILOOPS_ROOT ${CMAKE_CURRENT_SOURCE_DIR}/third_party/velociloops)
add_library(velociloops STATIC EXCLUDE_FROM_ALL
    ${VELOCILOOPS_ROOT}/src/velociloops.cpp
)
set_target_properties(velociloops PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(velociloops PUBLIC ${VELOCILOOPS_ROOT}/include)
if (MSVC)
    target_compile_options(velociloops PRIVATE /W0)
else()
    target_compile_options(velociloops PRIVATE -w)
endif()

juce_add_plugin(Intersect
    COMPANY_NAME "tucktuckg00se"
    PLUGIN_MANUFACTURER_CODE Intx
    PLUGIN_CODE Ixsr
    FORMATS VST3 AU Standalone
    PRODUCT_NAME "INTERSECT"        # file names: projects and installs look for these, so they stay
    PLUGIN_NAME "Intersect"         # the name hosts show
    VERSION "${INTERSECT_VERSION}"
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT TRUE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
)

juce_add_binary_data(IntersectFonts SOURCES
    src/ui/fonts/Inter_24pt-Regular.ttf
    src/ui/fonts/Inter_24pt-Bold.ttf
)

# Everything but the standalone shell; tests/ builds the processor tests from the same list.
set(INTERSECT_CORE_SOURCES
    src/PluginProcessor.cpp
    src/ProcessorCommands.cpp
    src/ProcessorGroups.cpp
    src/ProcessorHandOffs.cpp
    src/ProcessorKitEdits.cpp
    src/PluginEditor.cpp
    src/PresetFile.cpp
    src/SettingsFile.cpp
    src/HttpFetch.cpp
    src/Download.cpp
    src/UpdateCheck.cpp
    src/state/SessionState.cpp
    src/audio/SampleData.cpp
    src/audio/Rex2Import.cpp
    src/audio/SliceManager.cpp
    src/audio/SliceEdits.cpp
    src/audio/SampleGroups.cpp
    src/audio/KitExport.cpp
    src/audio/StretchEngines.cpp
    src/audio/VoicePool.cpp
    src/audio/VoiceSettings.cpp
    src/audio/GrainEngine.cpp
    src/audio/LazyChopEngine.cpp
    src/audio/StemSeparation.cpp
    src/audio/StemModelDownloadJob.cpp
    src/audio/OrtBundleDownloadJob.cpp
    src/urlimport/UrlImportLogic.cpp
    src/urlimport/ToolProcess.cpp
    src/urlimport/ToolInstall.cpp
    src/urlimport/UrlImportJob.cpp
    src/params/ParamLayout.cpp
    src/params/SampleAutomation.cpp
    src/params/SampleParams.cpp
    src/midi/MidiExport.cpp
    src/ui/IntersectLookAndFeel.cpp
    src/ui/HeaderBar.cpp
    src/ui/Callout.cpp
    src/ui/SetBpmCallout.cpp
    src/ui/UrlImportPanel.cpp
    src/ui/browser/BrowserView.cpp
    src/ui/browser/DirectoryListing.cpp
    src/ui/browser/SearchIndex.cpp
    src/ui/DirectorySearch.cpp
    src/ui/browser/Breadcrumb.cpp
    src/ui/browser/FileTable.cpp
    src/ui/browser/PlacesList.cpp
    src/ui/browser/PreviewPane.cpp
    src/ui/SampleLane.cpp
    src/ui/CalloutMenu.cpp
    src/ui/GroupActions.cpp
    src/ui/ExportActions.cpp
    src/ui/GroupCallouts.cpp
    src/ui/GroupLanes.cpp
    src/ui/GroupUi.cpp
    src/ui/SampleTools.cpp
    src/ui/SliceMembersButton.cpp
    src/ui/TimelineMap.cpp
    src/ui/SignalChainBar.cpp
    src/ui/Playheads.cpp
    src/ui/WaveformView.cpp
    src/ui/WaveformCache.cpp
    src/ui/WaveformRefresh.cpp
    src/ui/ScrollZoomBar.cpp
    src/ui/SliceLane.cpp
    src/ui/ActionPanel.cpp
    src/ui/AutoChopPanel.cpp
    src/ui/stems/StemView.cpp
    src/ui/settings/SettingsControls.cpp
    src/ui/settings/SettingsPages.cpp
    src/ui/settings/StemSettingsPage.cpp
    src/ui/settings/UrlImportSettingsPage.cpp
    src/ui/settings/SettingsView.cpp
    src/audio/StemSeparationJob.cpp
    src/audio/StemGpuInfo.cpp
    src/audio/StemSpectral.cpp
    src/audio/AuditionPlayer.cpp
)
# Native Core ML stem models: the GPU path on Macs (Objective-C++, ARC, CoreML.framework).
if(APPLE AND INTERSECT_HAS_ONNX_RUNTIME)
    list(APPEND INTERSECT_CORE_SOURCES src/audio/StemCoreML.mm)
endif()
list(TRANSFORM INTERSECT_CORE_SOURCES PREPEND "${CMAKE_CURRENT_SOURCE_DIR}/")
if(APPLE AND INTERSECT_HAS_ONNX_RUNTIME)
    # Source properties are per directory: tests/CMakeLists.txt sets the same for its targets.
    set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/src/audio/StemCoreML.mm" PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
endif()

target_sources(Intersect PRIVATE ${INTERSECT_CORE_SOURCES} src/StandaloneApp.cpp)

target_include_directories(Intersect PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/signalsmith-stretch
    ${CMAKE_CURRENT_SOURCE_DIR}/signalsmith-linear
    ${BUNGEE_ROOT}
)

if(INTERSECT_HAS_ONNX_RUNTIME)
    target_include_directories(Intersect PRIVATE "${INTERSECT_ORT_HEADERS_ROOT}/include")
endif()

target_compile_definitions(Intersect PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_USE_CUSTOM_PLUGIN_STANDALONE_APP=1
    INTERSECT_HAS_ONNX_RUNTIME=$<BOOL:${INTERSECT_HAS_ONNX_RUNTIME}>
    INTERSECT_ORT_VERSION="${INTERSECT_ORT_VERSION}"
)

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    find_package(CURL REQUIRED)
    target_compile_definitions(Intersect PUBLIC JUCE_USE_CURL=1)
else()
    target_compile_definitions(Intersect PUBLIC JUCE_USE_CURL=0)
endif()

target_link_libraries(Intersect
    PRIVATE
        juce::juce_audio_utils
        juce::juce_cryptography
        juce::juce_dsp
        bungee_lib
        velociloops
        IntersectFonts
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags
)

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_link_libraries(Intersect PRIVATE CURL::libcurl)
endif()

if(WIN32)
    # DXGI adapter info (name, driver, compute preemption) for the stem separation log.
    target_link_libraries(Intersect PRIVATE dxgi)
endif()

if(APPLE AND INTERSECT_HAS_ONNX_RUNTIME)
    target_link_libraries(Intersect PRIVATE "-framework CoreML")
endif()

if(INTERSECT_HAS_ONNX_RUNTIME AND UNIX AND NOT APPLE)
    # dlopen() with RTLD_LAZY is called at runtime; link libdl for the symbol.
    target_link_libraries(Intersect PRIVATE ${CMAKE_DL_LIBS})
endif()

option(INTERSECT_BUILD_TESTS "Build native audio regression tests" OFF)
if(INTERSECT_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
