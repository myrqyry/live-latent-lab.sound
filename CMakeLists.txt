cmake_minimum_required(VERSION 3.16)
project(live-latent-lab-sound VERSION 0.3.0 LANGUAGES C CXX)

# All effects quarantined by default; opt into a named repair build.
set(SOUND_EFFECTS "" CACHE STRING "Semicolon-separated experimental effect IDs")
option(SOUND_EXPERIMENTAL "Permit explicitly selected unverified effects" OFF)
option(SOUND_TOOLS_MENU "Include optional Qt Tools menu" OFF)
option(SOUND_DIFFUSION_DOCK "Include native Qt Audio Diffusion dock" OFF)
option(SOUND_SCYLLA_DOCK "Include native Qt Scylla Voice Explorer dock" OFF)
option(SOUND_SETTINGS_PAGE "Include native Qt Plugins settings page" ${SOUND_DIFFUSION_DOCK})
set(SOUND_SUPPORTED_EFFECTS
    stem_live yamnet gtcrn micro_vad crepe neural_capture neural_inference neural_resonator tts stt diffusion ddsp rvc rave rvc_streaming codec_dac codec_dac44 fargan deepfilter demucs_filter demucs_source whisper
    chatterbox kokoro matchering musicgen mediapipe meanvc2_bridge)
set(SOUND_SELECTED_EFFECTS "")
foreach(effect IN LISTS SOUND_EFFECTS)
    if(NOT effect IN_LIST SOUND_SUPPORTED_EFFECTS)
        message(FATAL_ERROR "Unknown Sound effect '${effect}'. Allowed: ${SOUND_SUPPORTED_EFFECTS}")
    endif()
    if(effect IN_LIST SOUND_SELECTED_EFFECTS)
        message(FATAL_ERROR "Duplicate Sound effect '${effect}'")
    endif()
    list(APPEND SOUND_SELECTED_EFFECTS "${effect}")
endforeach()
if((gtcrn IN_LIST SOUND_SELECTED_EFFECTS OR micro_vad IN_LIST SOUND_SELECTED_EFFECTS OR crepe IN_LIST SOUND_SELECTED_EFFECTS OR neural_capture IN_LIST SOUND_SELECTED_EFFECTS OR neural_inference IN_LIST SOUND_SELECTED_EFFECTS OR neural_resonator IN_LIST SOUND_SELECTED_EFFECTS) AND NOT (UNIX AND NOT APPLE))
    message(FATAL_ERROR "GTCRN, Micro VAD, CREPE and Neural Capture candidates currently support Linux only")
endif()
if(fargan IN_LIST SOUND_SELECTED_EFFECTS AND NOT (UNIX AND NOT APPLE))
    message(FATAL_ERROR "FARGAN currently supports Linux only")
endif()
if((stem_live IN_LIST SOUND_SELECTED_EFFECTS OR ddsp IN_LIST SOUND_SELECTED_EFFECTS OR rvc IN_LIST SOUND_SELECTED_EFFECTS OR rave IN_LIST SOUND_SELECTED_EFFECTS OR rvc_streaming IN_LIST SOUND_SELECTED_EFFECTS OR codec_dac IN_LIST SOUND_SELECTED_EFFECTS OR codec_dac44 IN_LIST SOUND_SELECTED_EFFECTS) AND NOT (UNIX AND NOT APPLE))
    message(FATAL_ERROR "Buffered stem, DDSP, native RVC and DAC filters currently support Linux only")
endif()
if(SOUND_SELECTED_EFFECTS AND NOT SOUND_EXPERIMENTAL)
    message(FATAL_ERROR "Quarantine: enable -DSOUND_EXPERIMENTAL=ON for individual effects")
endif()
message(STATUS "Sound enabled effects: [${SOUND_SELECTED_EFFECTS}]")
if(SOUND_DIFFUSION_DOCK AND NOT diffusion IN_LIST SOUND_SELECTED_EFFECTS)
    message(FATAL_ERROR "Audio Diffusion dock requires the diffusion effect")
endif()

# ===== PLATFORM & LANGUAGE =====
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

# Enable optimization flags
if(CMAKE_BUILD_TYPE STREQUAL "Release")
    set(CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE} -O3")
endif()

# Detect platform
if(WIN32)
    set(OS_PLATFORM "windows")
elseif(APPLE)
    set(OS_PLATFORM "macos")
elseif(UNIX)
    set(OS_PLATFORM "linux")
endif()

# =============================================================================
# Qt6 Integration (OBS Compatible)
# =============================================================================
if(SOUND_SCYLLA_DOCK AND NOT tts IN_LIST SOUND_SELECTED_EFFECTS)
    message(FATAL_ERROR "Voice Explorer dock requires tts")
endif()
if(SOUND_TOOLS_MENU OR SOUND_DIFFUSION_DOCK OR SOUND_SETTINGS_PAGE OR SOUND_SCYLLA_DOCK)
    find_package(Qt6 COMPONENTS Core Gui Widgets REQUIRED)
    set(CMAKE_AUTOMOC ON)
    set(CMAKE_INCLUDE_CURRENT_DIR ON)
endif()

# =============================================================================
# OBS Library Detection & Fetch
# =============================================================================
include(FetchContent)

option(FETCH_OBS "Fetch OBS Studio source" OFF)

if(OBS_DIR)
    message(STATUS "Using Manual OBS_DIR: ${OBS_DIR}")
    set(LibOBS_INCLUDE_DIR 
        "${OBS_DIR}/libobs"
        "${OBS_DIR}/build/config")
    set(LibOBS_LIBRARY "${OBS_DIR}/build/libobs/libobs.so")
elseif(FETCH_OBS)
    message(STATUS "Fetching OBS Studio (latest)...")
    FetchContent_Declare(
        obs-studio
        GIT_REPOSITORY https://github.com/obsproject/obs-studio.git
        GIT_TAG        31.1.1
        GIT_SHALLOW    TRUE
        GIT_SUBMODULES ""
    )
    # We only want the headers/source, we don't want to build the full app if we can avoid it,
    # but we need to ensure headers are available.
    FetchContent_GetProperties(obs-studio)
    if(NOT obs-studio_POPULATED)
        FetchContent_Populate(obs-studio)
    endif()

    # Generate obsconfig.h
    set(OBS_VERSION_MAJOR 31)
    set(OBS_VERSION_MINOR 1)
    set(OBS_VERSION_PATCH 1)
    set(OBS_RELEASE_CANDIDATE 0)
    set(OBS_BETA 0)
    set(OBS_DATA_PATH "/usr/share/obs/data")
    set(OBS_PLUGIN_PATH "/usr/lib/obs-plugins")

    configure_file(
        "${obs-studio_SOURCE_DIR}/libobs/obsconfig.h.in"
        "${obs-studio_BINARY_DIR}/config/obsconfig.h"
    )

    set(LibOBS_INCLUDE_DIR
        "${obs-studio_SOURCE_DIR}/libobs"
        "${obs-studio_BINARY_DIR}/config"
    )

    # On Linux, we can build a module with undefined symbols if we don't have the lib.
    set(LibOBS_LIBRARY "")

else()
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(LIBOBS libobs)
    if(LIBOBS_FOUND)
        set(LibOBS_LIBRARY ${LIBOBS_LIBRARIES})
        find_path(OBS_HEADER_PATH obs-module.h
            PATHS 
                ${LIBOBS_INCLUDE_DIRS}
                /usr/include/obs
                /usr/local/include/obs
            PATH_SUFFIXES libobs obs
        )
        if(OBS_HEADER_PATH)
            set(LibOBS_INCLUDE_DIR ${OBS_HEADER_PATH})
            message(STATUS "Found obs-module.h at: ${OBS_HEADER_PATH}")
        else()
            set(LibOBS_INCLUDE_DIR ${LIBOBS_INCLUDE_DIRS})
        endif()
    else()
        message(STATUS "LibOBS not found via pkg-config, searching standard paths...")
        find_library(LIBOBS_LIBRARY obs)
        find_path(LibOBS_INCLUDE_DIR obs-module.h 
            PATHS /usr/include /usr/local/include
            PATH_SUFFIXES libobs obs)
        if (NOT LIBOBS_LIBRARY OR NOT LibOBS_INCLUDE_DIR)
             message(FATAL_ERROR "LibOBS not found. Please set OBS_DIR or enable FETCH_OBS.")
        endif()
    endif()
endif()

message(STATUS "LibOBS Include: ${LibOBS_INCLUDE_DIR}")

if(SOUND_SELECTED_EFFECTS)
set(SOUND_NEEDS_ONNX FALSE)
foreach(effect IN LISTS SOUND_SELECTED_EFFECTS)
    if(NOT effect STREQUAL "mic" AND NOT effect STREQUAL "matchering" AND
       NOT effect STREQUAL "meanvc2_bridge" AND
       NOT effect STREQUAL "stem_live" AND
       NOT effect STREQUAL "gtcrn" AND NOT effect STREQUAL "neural_resonator" AND NOT effect STREQUAL "neural_capture" AND NOT effect STREQUAL "neural_inference" AND NOT effect STREQUAL "crepe" AND NOT effect STREQUAL "micro_vad" AND NOT effect STREQUAL "yamnet" AND NOT effect STREQUAL "tts" AND NOT effect STREQUAL "stt" AND NOT effect STREQUAL "diffusion" AND NOT effect STREQUAL "ddsp" AND NOT effect STREQUAL "rvc" AND NOT effect STREQUAL "rave" AND NOT effect STREQUAL "rvc_streaming" AND NOT effect STREQUAL "codec_dac" AND NOT effect STREQUAL "codec_dac44" AND NOT effect STREQUAL "fargan")
        set(SOUND_NEEDS_ONNX TRUE)
    endif()
endforeach()
if(SOUND_NEEDS_ONNX)
option(ENABLE_CUDA "Enable NVIDIA CUDA GPU acceleration" OFF)
option(ENABLE_DIRECTML "Enable DirectML GPU acceleration (Windows)" OFF)

if(ENABLE_CUDA)
    message(STATUS "CUDA GPU acceleration enabled")
    if(WIN32)
        set(ORT_URL "https://github.com/microsoft/onnxruntime/releases/download/v1.17.1/onnxruntime-win-x64-gpu-1.17.1.zip")
    else()
        set(ORT_URL "https://github.com/microsoft/onnxruntime/releases/download/v1.17.1/onnxruntime-linux-x64-gpu-1.17.1.tgz")
    endif()
    add_compile_definitions(USE_CUDA=1)
elseif(ENABLE_DIRECTML AND WIN32)
    message(STATUS "DirectML GPU acceleration enabled")
    set(ORT_URL "https://github.com/microsoft/onnxruntime/releases/download/v1.17.1/onnxruntime-win-x64-1.17.1.zip")
    add_compile_definitions(USE_DIRECTML=1)
elseif(APPLE)
    set(ORT_URL "https://github.com/microsoft/onnxruntime/releases/download/v1.17.1/onnxruntime-osx-universal-1.17.1.tgz")
elseif(WIN32)
    set(ORT_URL "https://github.com/microsoft/onnxruntime/releases/download/v1.17.1/onnxruntime-win-x64-1.17.1.zip")
else()
    set(ORT_URL "https://github.com/microsoft/onnxruntime/releases/download/v1.17.1/onnxruntime-linux-x64-1.17.1.tgz")
endif()

FetchContent_Declare(
    onnxruntime
    URL ${ORT_URL}
)
FetchContent_MakeAvailable(onnxruntime)

if(WIN32)
    set(ORT_LIB_REL_PATH "lib/onnxruntime.lib")
else()
    set(ORT_LIB_REL_PATH "lib/libonnxruntime.so")
endif()

add_library(onnx_runtime_lib SHARED IMPORTED)
set_target_properties(onnx_runtime_lib PROPERTIES
    IMPORTED_LOCATION "${onnxruntime_SOURCE_DIR}/${ORT_LIB_REL_PATH}"
    INTERFACE_INCLUDE_DIRECTORIES "${onnxruntime_SOURCE_DIR}/include"
)

endif()

if(whisper IN_LIST SOUND_SELECTED_EFFECTS)
    find_package(Freetype REQUIRED)
    FetchContent_Declare(json
        GIT_REPOSITORY https://github.com/nlohmann/json.git GIT_TAG v3.11.3)
    FetchContent_Declare(pocketfft
        GIT_REPOSITORY https://github.com/mreineck/pocketfft.git GIT_TAG cpp)
    FetchContent_MakeAvailable(json pocketfft)
    FetchContent_Declare(whisper
        GIT_REPOSITORY https://github.com/ggerganov/whisper.cpp.git
        GIT_TAG master)
    set(WHISPER_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    set(WHISPER_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(whisper)
    if(UNIX AND NOT APPLE)
        foreach(dependency IN ITEMS whisper ggml ggml-base ggml-cpu)
            if(TARGET ${dependency})
                set_target_properties(${dependency} PROPERTIES
                    BUILD_WITH_INSTALL_RPATH TRUE INSTALL_RPATH "$ORIGIN")
            endif()
        endforeach()
    endif()
endif()

if(demucs_filter IN_LIST SOUND_SELECTED_EFFECTS OR
   demucs_source IN_LIST SOUND_SELECTED_EFFECTS)
    FetchContent_Declare(eigen
        GIT_REPOSITORY https://gitlab.com/libeigen/eigen.git GIT_TAG 3.4.0)
    FetchContent_Declare(demucs_onnx
        GIT_REPOSITORY https://github.com/sevagh/demucs.onnx.git
        GIT_TAG main GIT_SUBMODULES "")
    FetchContent_MakeAvailable(eigen demucs_onnx)
    set(DEMUCS_ONNX_SRC
        ${demucs_onnx_SOURCE_DIR}/src/dsp.cpp
        ${demucs_onnx_SOURCE_DIR}/src/model_apply.cpp
        ${demucs_onnx_SOURCE_DIR}/src/model_inference.cpp)
endif()
endif() # quarantined-by-default effect frameworks

# =============================================================================
# Plugin Support (Logging)
# =============================================================================
configure_file(src/plugin-support.c.in ${CMAKE_BINARY_DIR}/plugin-support.c)

# =============================================================================
# Build Targets
# =============================================================================
set(PLUGIN_SOURCES
    ${CMAKE_BINARY_DIR}/plugin-support.c
    src/plugin-main.cpp
)
set(SOUND_EFFECT_SOURCE_yamnet src/yamnet-worker-filter.cpp)
set(SOUND_EFFECT_SOURCE_neural_resonator src/neural-resonator-filter.cpp)
set(SOUND_EFFECT_SOURCE_neural_capture "")
set(SOUND_EFFECT_SOURCE_neural_inference src/anira-filter.cpp)
set(SOUND_EFFECT_SOURCE_gtcrn src/gtcrn-filter.cpp)
set(SOUND_EFFECT_SOURCE_crepe src/crepe-filter.cpp)
set(SOUND_EFFECT_SOURCE_micro_vad src/micro-vad-filter.cpp)
set(SOUND_EFFECT_SOURCE_tts src/tts-source.cpp)
set(SOUND_EFFECT_SOURCE_stt src/stt-filter.cpp)
set(SOUND_EFFECT_SOURCE_diffusion src/audio-diffusion-source.cpp)
set(SOUND_EFFECT_SOURCE_ddsp src/ddsp-filter.cpp)
set(SOUND_EFFECT_SOURCE_fargan src/fargan-filter.cpp)
set(SOUND_EFFECT_SOURCE_stem_live src/stem-live-filter.cpp)
set(SOUND_EFFECT_SOURCE_meanvc2_bridge src/meanvc2-bridge-source.cpp)
set(SOUND_EFFECT_SOURCE_rvc src/rvc-native-filter.cpp)
set(SOUND_EFFECT_SOURCE_rave src/rave-filter.cpp)
set(SOUND_EFFECT_SOURCE_rvc_streaming src/rvc-streaming-filter.cpp)
set(SOUND_EFFECT_SOURCE_codec_dac src/dac-native-filter.cpp)
set(SOUND_EFFECT_SOURCE_codec_dac44 src/dac44-native-filter.cpp)
set(SOUND_EFFECT_SOURCE_deepfilter src/deepfilter-filter.cpp)
set(SOUND_EFFECT_SOURCE_demucs_filter src/demucs-filter.cpp)
set(SOUND_EFFECT_SOURCE_demucs_source src/demucs-source.cpp)
set(SOUND_EFFECT_SOURCE_whisper src/whisper-source.cpp src/framework/text_renderer.cpp)
set(SOUND_EFFECT_SOURCE_chatterbox src/chatterbox-source.cpp)
set(SOUND_EFFECT_SOURCE_kokoro src/kokoro-source.cpp)
set(SOUND_EFFECT_SOURCE_matchering src/matchering-filter.cpp)
set(SOUND_EFFECT_SOURCE_musicgen src/musicgen-source.cpp)
set(SOUND_EFFECT_SOURCE_mediapipe src/mediapipe-filter.cpp)
foreach(effect IN LISTS SOUND_SELECTED_EFFECTS)
    list(APPEND PLUGIN_SOURCES ${SOUND_EFFECT_SOURCE_${effect}})
endforeach()
if(SOUND_SELECTED_EFFECTS)
    list(APPEND PLUGIN_SOURCES ${DEMUCS_ONNX_SRC})
endif()
if(SOUND_TOOLS_MENU)
    list(APPEND PLUGIN_SOURCES src/qt-check.cpp src/optimizer_ui.cpp)
endif()

add_library(live-latent-lab-sound MODULE ${PLUGIN_SOURCES})
option(SOUND_RAVE_CONTEXT "Experimental 48 kHz bounded-context RAVE mode" OFF)
if(SOUND_RAVE_CONTEXT AND NOT rave IN_LIST SOUND_SELECTED_EFFECTS)
    message(FATAL_ERROR "SOUND_RAVE_CONTEXT requires the rave effect")
endif()
if(rave IN_LIST SOUND_SELECTED_EFFECTS)
    if(SOUND_RAVE_CONTEXT)
        target_compile_definitions(live-latent-lab-sound PRIVATE SOUND_RAVE_CONTEXT=1)
    endif()
    find_package(ALSA QUIET)
    if(ALSA_FOUND)
        target_link_libraries(live-latent-lab-sound PRIVATE ALSA::ALSA)
        target_compile_definitions(live-latent-lab-sound PRIVATE SOUND_RAVE_WITH_ALSA=1)
    endif()
endif()

if(neural_resonator IN_LIST SOUND_SELECTED_EFFECTS OR crepe IN_LIST SOUND_SELECTED_EFFECTS)
    include(cmake/worker_ort_pack.cmake)
endif()
if(neural_resonator IN_LIST SOUND_SELECTED_EFFECTS)
    set(SOUND_RESONATOR_ORT_INCLUDE "" CACHE PATH "Local ONNX Runtime SDK")
    set(SOUND_RESONATOR_ORT_LIBRARY "" CACHE FILEPATH "Local ONNX Runtime library")
    if(SOUND_WORKER_ORT_CPU_ROOT)
        sound_configure_worker_ort(SOUND_RESONATOR)
    else()
        message(STATUS "sound-neural-resonator: explicit developer runtime; not a self-contained package")
    endif()
    if(NOT EXISTS "${SOUND_RESONATOR_ORT_INCLUDE}/onnxruntime_cxx_api.h" OR NOT EXISTS "${SOUND_RESONATOR_ORT_LIBRARY}")
        message(FATAL_ERROR "Neural Resonator needs explicit local ORT SDK and library")
    endif()
    add_executable(sound-neural-resonator tools/neural-resonator/main.cpp)
    target_include_directories(sound-neural-resonator PRIVATE src "${SOUND_RESONATOR_ORT_INCLUDE}")
    target_link_libraries(sound-neural-resonator PRIVATE "${SOUND_RESONATOR_ORT_LIBRARY}" pthread)
    get_filename_component(resonator_ort_dir "${SOUND_RESONATOR_ORT_LIBRARY}" DIRECTORY)
    set_target_properties(sound-neural-resonator PROPERTIES BUILD_RPATH "${resonator_ort_dir}")
    if(SOUND_WORKER_ORT_CPU_ROOT)
        set_target_properties(sound-neural-resonator PROPERTIES INSTALL_RPATH "$ORIGIN")
        target_compile_definitions(live-latent-lab-sound PRIVATE SOUND_RESONATOR_PACKAGED_CPU=1)
    else()
        set_target_properties(sound-neural-resonator PROPERTIES INSTALL_RPATH "${resonator_ort_dir}")
    endif()
    include(CTest)
    if(BUILD_TESTING)
        add_executable(verify-neural-resonator tests/verify-neural-resonator.cpp)
        target_include_directories(verify-neural-resonator PRIVATE src)
        add_test(NAME sound-neural-resonator-core COMMAND verify-neural-resonator)
        set(SOUND_RESONATOR_TEST_MODELS "" CACHE PATH "Optional locally converted neural resonator pair")
        find_program(SOUND_RESONATOR_XVFB xvfb-run)
        if(LibOBS_LIBRARY AND SOUND_RESONATOR_TEST_MODELS AND SOUND_RESONATOR_XVFB)
            add_executable(verify-neural-resonator-obs tests/verify-neural-resonator-obs.cpp)
            target_include_directories(verify-neural-resonator-obs PRIVATE ${LibOBS_INCLUDE_DIR})
            target_link_libraries(verify-neural-resonator-obs PRIVATE ${LibOBS_LIBRARY} pthread)
            add_test(NAME sound-neural-resonator-obs COMMAND "${SOUND_RESONATOR_XVFB}" -a "$<TARGET_FILE:verify-neural-resonator-obs>" "$<TARGET_FILE:live-latent-lab-sound>" "${CMAKE_CURRENT_SOURCE_DIR}/data" "$<TARGET_FILE:sound-neural-resonator>" "${SOUND_RESONATOR_TEST_MODELS}" 48000 cpu)
            set_tests_properties(sound-neural-resonator-obs PROPERTIES TIMEOUT 45)
        endif()
    endif()
    if(TARGET Qt6::Widgets)
        target_compile_definitions(live-latent-lab-sound PRIVATE SOUND_RESONATOR_QT=1)
        target_link_libraries(live-latent-lab-sound PRIVATE Qt6::Widgets)
    endif()
endif()
if(neural_capture IN_LIST SOUND_SELECTED_EFFECTS)
    include(cmake/neural_capture.cmake)
endif()
if(neural_inference IN_LIST SOUND_SELECTED_EFFECTS)
    include(cmake/neural_inference.cmake)
endif()
if(crepe IN_LIST SOUND_SELECTED_EFFECTS)
    set(SOUND_CREPE_ORT_INCLUDE "" CACHE PATH "Local ONNX Runtime SDK headers")
    set(SOUND_CREPE_ORT_LIBRARY "" CACHE FILEPATH "Local ONNX Runtime library")
    if(SOUND_WORKER_ORT_CPU_ROOT)
        sound_configure_worker_ort(SOUND_CREPE)
    else()
        message(STATUS "sound-crepe-worker: explicit developer runtime; not a self-contained package")
    endif()
    if(NOT EXISTS "${SOUND_CREPE_ORT_INCLUDE}/onnxruntime_cxx_api.h" OR NOT EXISTS "${SOUND_CREPE_ORT_LIBRARY}")
        message(FATAL_ERROR "CREPE requires explicit local ORT SDK and library")
    endif()
    add_executable(sound-crepe-worker tools/crepe-worker/main.cpp)
    target_include_directories(sound-crepe-worker PRIVATE src "${SOUND_CREPE_ORT_INCLUDE}")
    target_link_libraries(sound-crepe-worker PRIVATE "${SOUND_CREPE_ORT_LIBRARY}" pthread)
    get_filename_component(crepe_ort_dir "${SOUND_CREPE_ORT_LIBRARY}" DIRECTORY)
    set_target_properties(sound-crepe-worker PROPERTIES BUILD_RPATH "${crepe_ort_dir}")
    if(SOUND_WORKER_ORT_CPU_ROOT)
        set_target_properties(sound-crepe-worker PROPERTIES INSTALL_RPATH "$ORIGIN")
        target_compile_definitions(live-latent-lab-sound PRIVATE SOUND_CREPE_PACKAGED_CPU=1)
    else()
        set_target_properties(sound-crepe-worker PROPERTIES INSTALL_RPATH "${crepe_ort_dir}")
    endif()
endif()
if(micro_vad IN_LIST SOUND_SELECTED_EFFECTS)
    include(cmake/micro_vad.cmake)
endif()
if(fargan IN_LIST SOUND_SELECTED_EFFECTS)
    include(cmake/fargan.cmake)
endif()
if(codec_dac IN_LIST SOUND_SELECTED_EFFECTS)
    option(SOUND_DAC_LOW_LATENCY "Experimental 360ms DAC transport; default remains 400ms" OFF)
    if(SOUND_DAC_LOW_LATENCY)
        target_compile_definitions(live-latent-lab-sound PRIVATE SOUND_DAC_LOW_LATENCY=1)
    endif()
    set(SOUND_DAC_RUNTIME_DIR "" CACHE PATH "Qualified codec.cpp v0.1.0 Vulkan release")
    foreach(asset include/codec.h lib/libcodec.so lib/libggml-vulkan.so.0 LICENSE)
        if(NOT EXISTS "${SOUND_DAC_RUNTIME_DIR}/${asset}")
            message(FATAL_ERROR "DAC requires matching v0.1.0 Vulkan release: missing ${asset}")
        endif()
    endforeach()
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(DAC_RESAMPLE REQUIRED IMPORTED_TARGET samplerate)
    add_executable(sound-dac-native tools/dac-native-worker.cpp)
    target_include_directories(sound-dac-native PRIVATE src "${SOUND_DAC_RUNTIME_DIR}/include")
    target_link_libraries(sound-dac-native PRIVATE "${SOUND_DAC_RUNTIME_DIR}/lib/libcodec.so" PkgConfig::DAC_RESAMPLE)
    set_target_properties(sound-dac-native PROPERTIES BUILD_RPATH "${SOUND_DAC_RUNTIME_DIR}/lib")
    target_compile_definitions(live-latent-lab-sound PRIVATE SOUND_DAC_LIB_DIR="${SOUND_DAC_RUNTIME_DIR}/lib")
endif()
if(rvc_streaming IN_LIST SOUND_SELECTED_EFFECTS)
    set(SOUND_RVC_STREAMING_ORT_INCLUDE "" CACHE PATH "Qualified ONNX Runtime headers")
    set(SOUND_RVC_STREAMING_ORT_LIBRARY "" CACHE FILEPATH "Qualified ONNX Runtime CUDA library")
    set(SOUND_RVC_STREAMING_RUNTIME_PATH "" CACHE STRING "Private CUDA runtime library search path")
    if(NOT EXISTS "${SOUND_RVC_STREAMING_ORT_INCLUDE}/onnxruntime_cxx_api.h" OR NOT EXISTS "${SOUND_RVC_STREAMING_ORT_LIBRARY}" OR NOT SOUND_RVC_STREAMING_RUNTIME_PATH)
        message(FATAL_ERROR "Streaming RVC requires explicit qualified GPU runtime and headers")
    endif()
    find_package(OpenSSL REQUIRED)
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(RVC_STREAMING_FFT REQUIRED IMPORTED_TARGET fftw3f)
    add_executable(sound-rvc-native-checkpoint tools/rvc-native-checkpoint.cpp third_party/mobile-rvc-reader/pth_reader.cpp)
    target_include_directories(sound-rvc-native-checkpoint PRIVATE third_party/mobile-rvc-reader)
    target_compile_features(sound-rvc-native-checkpoint PRIVATE cxx_std_17)
    add_executable(sound-rvc-streaming-native tools/rvc-streaming-worker.cpp)
    target_include_directories(sound-rvc-streaming-native PRIVATE src "${SOUND_RVC_STREAMING_ORT_INCLUDE}")
    target_link_libraries(sound-rvc-streaming-native PRIVATE "${SOUND_RVC_STREAMING_ORT_LIBRARY}" PkgConfig::RVC_STREAMING_FFT OpenSSL::Crypto ${CMAKE_DL_LIBS})
    target_compile_definitions(live-latent-lab-sound PRIVATE SOUND_RVC_STREAMING_LIB_DIR="${SOUND_RVC_STREAMING_RUNTIME_PATH}")
endif()
if(codec_dac44 IN_LIST SOUND_SELECTED_EFFECTS)
    set(SOUND_DAC44_ORT_INCLUDE "" CACHE PATH "Trusted ONNX Runtime C API headers")
    set(SOUND_DAC44_ORT_LIBRARY "" CACHE FILEPATH "Qualified ONNX Runtime GPU library")
    set(SOUND_DAC44_RUNTIME_PATH "" CACHE STRING "Private CUDA runtime library search path")
    if(NOT EXISTS "${SOUND_DAC44_ORT_INCLUDE}/onnxruntime_cxx_api.h" OR NOT EXISTS "${SOUND_DAC44_ORT_LIBRARY}" OR NOT SOUND_DAC44_RUNTIME_PATH)
        message(FATAL_ERROR "DAC44 requires explicit qualified GPU runtime and headers")
    endif()
    add_executable(sound-dac44-native tools/dac44-native-worker.cpp)
    target_include_directories(sound-dac44-native PRIVATE src "${SOUND_DAC44_ORT_INCLUDE}")
    find_package(OpenSSL REQUIRED)
    target_link_libraries(sound-dac44-native PRIVATE "${SOUND_DAC44_ORT_LIBRARY}" OpenSSL::Crypto)
    target_compile_definitions(live-latent-lab-sound PRIVATE SOUND_DAC44_LIB_DIR="${SOUND_DAC44_RUNTIME_PATH}")
    include(CTest)
    if(BUILD_TESTING)
        # Manual native chain probe: trusted local assets required. Do not
        # schedule GPU inference automatically in the ordinary CTest suite.
        if(rvc_streaming IN_LIST SOUND_SELECTED_EFFECTS AND LibOBS_LIBRARY AND CMAKE_SYSTEM_NAME STREQUAL "Linux")
            add_executable(verify-dac44-rvc-chain tests/verify-dac44-rvc-chain.cpp)
            target_compile_features(verify-dac44-rvc-chain PRIVATE cxx_std_20)
            target_include_directories(verify-dac44-rvc-chain PRIVATE ${LibOBS_INCLUDE_DIR})
            target_link_libraries(verify-dac44-rvc-chain PRIVATE ${LibOBS_LIBRARY} pthread dl)
            target_link_options(verify-dac44-rvc-chain PRIVATE -rdynamic)
        endif()
        add_executable(verify-dac44-clock tests/verify-dac44-clock.cpp)
        target_include_directories(verify-dac44-clock PRIVATE src)
        add_test(NAME sound-dac44-clock COMMAND verify-dac44-clock)
        add_executable(verify-dac44-live-crop tests/verify-dac44-live-crop.cpp)
        target_include_directories(verify-dac44-live-crop PRIVATE src)
        add_test(NAME sound-dac44-live-crop COMMAND verify-dac44-live-crop)
        add_executable(verify-dac44-encoder-history tests/verify-dac44-encoder-history.cpp)
        target_include_directories(verify-dac44-encoder-history PRIVATE src)
        add_test(NAME sound-dac44-encoder-history COMMAND verify-dac44-encoder-history)
        add_executable(verify-audio-pressure tests/verify-audio-pressure.cpp)
        target_include_directories(verify-audio-pressure PRIVATE src)
        add_test(NAME sound-audio-pressure COMMAND verify-audio-pressure)
        add_executable(verify-dac44-transport tests/verify-dac44-transport.cpp)
        target_include_directories(verify-dac44-transport PRIVATE src)
        add_test(NAME sound-dac44-transport COMMAND verify-dac44-transport)
        add_executable(verify-dac44-hop-trace tests/verify-dac44-hop-trace.cpp)
        target_include_directories(verify-dac44-hop-trace PRIVATE src)
        add_test(NAME sound-dac44-hop-trace COMMAND verify-dac44-hop-trace)
        add_executable(verify-dac44-child-trace tests/verify-dac44-child-trace.cpp)
        target_include_directories(verify-dac44-child-trace PRIVATE src)
        add_test(NAME sound-dac44-child-trace COMMAND verify-dac44-child-trace)
        add_executable(verify-dac44-pipeline-faults tests/verify-dac44-pipeline-faults.cpp)
        target_include_directories(verify-dac44-pipeline-faults PRIVATE src)
        add_test(NAME sound-dac44-pipeline-faults COMMAND verify-dac44-pipeline-faults)
        set(SOUND_DAC44_TEST_MODELS "" CACHE PATH "Optional verified DAC44 model directory for GPU tests")
        set(SOUND_DAC44_TEST_PCM "" CACHE FILEPATH "Optional mono 48 kHz float32 test audio")
        if(SOUND_DAC44_TEST_MODELS)
            find_package(Python3 COMPONENTS Interpreter REQUIRED)
            add_test(NAME sound-dac44-live-edits COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/verify-dac44-live-edits.py" "$<TARGET_FILE:sound-dac44-native>" "${SOUND_DAC44_TEST_MODELS}")
            set_tests_properties(sound-dac44-live-edits PROPERTIES ENVIRONMENT "LD_LIBRARY_PATH=${SOUND_DAC44_RUNTIME_PATH}" TIMEOUT 90 RUN_SERIAL TRUE)
            if(SOUND_DAC44_TEST_PCM AND LibOBS_LIBRARY)
                find_program(DAC44_XVFB_RUN xvfb-run REQUIRED)
                add_executable(verify-dac44-obs tests/verify-dac44-obs.cpp)
                target_compile_features(verify-dac44-obs PRIVATE cxx_std_20)
                target_compile_definitions(verify-dac44-obs PRIVATE SOUND_RT_PROBE)
                target_include_directories(verify-dac44-obs PRIVATE ${LibOBS_INCLUDE_DIR})
                target_link_libraries(verify-dac44-obs PRIVATE ${LibOBS_LIBRARY} pthread dl)
                target_link_options(verify-dac44-obs PRIVATE -rdynamic)
                add_test(NAME sound-dac44-obs COMMAND "${DAC44_XVFB_RUN}" -a "$<TARGET_FILE:verify-dac44-obs>" "$<TARGET_FILE:live-latent-lab-sound>" "${CMAKE_CURRENT_SOURCE_DIR}/data" "$<TARGET_FILE:sound-dac44-native>" "${SOUND_DAC44_TEST_MODELS}" "${SOUND_DAC44_TEST_PCM}")
                set_tests_properties(sound-dac44-obs PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;SOUND_DAC44_IDLE_TEST=1" TIMEOUT 100 RUN_SERIAL TRUE)
            endif()
        endif()
    endif()

endif()
if(ddsp IN_LIST SOUND_SELECTED_EFFECTS)
    set(SOUND_DDSP_INCLUDE "" CACHE PATH "Pinned LiteRT 2.4.0 C ABI headers")
    if(NOT EXISTS "${SOUND_DDSP_INCLUDE}/litert/c/litert_compiled_model.h")
        message(FATAL_ERROR "DDSP requires pinned LiteRT C API headers")
    endif()
    find_package(OpenSSL REQUIRED)
    target_include_directories(live-latent-lab-sound PRIVATE "${SOUND_DDSP_INCLUDE}")
    target_link_libraries(live-latent-lab-sound PRIVATE OpenSSL::Crypto ${CMAKE_DL_LIBS})
endif()
if(SOUND_SETTINGS_PAGE)
    target_sources(live-latent-lab-sound PRIVATE src/ui/sound_settings.cpp)
    target_compile_definitions(live-latent-lab-sound PRIVATE SOUND_WITH_SETTINGS_PAGE=1)
    target_link_libraries(live-latent-lab-sound PRIVATE Qt6::Widgets)
endif()
if(SOUND_SCYLLA_DOCK)
    find_package(obs-frontend-api REQUIRED)
    target_sources(live-latent-lab-sound PRIVATE src/ui/scylla_dock.cpp)
    target_compile_definitions(live-latent-lab-sound PRIVATE SOUND_WITH_SCYLLA_DOCK=1)
    target_link_libraries(live-latent-lab-sound PRIVATE Qt6::Widgets OBS::obs-frontend-api)
endif()
if(SOUND_DIFFUSION_DOCK)
    find_package(obs-frontend-api REQUIRED)
    target_sources(live-latent-lab-sound PRIVATE src/ui/diffusion_dock.cpp)
    target_compile_definitions(live-latent-lab-sound PRIVATE SOUND_WITH_DIFFUSION_DOCK=1)
    target_link_libraries(live-latent-lab-sound PRIVATE Qt6::Widgets OBS::obs-frontend-api)
endif()

if(stt IN_LIST SOUND_SELECTED_EFFECTS)
    if(NOT (UNIX AND NOT APPLE))
        message(FATAL_ERROR "Sound STT currently supports Linux only")
    endif()
    set(SOUND_STT_WHISPER_INCLUDE "" CACHE PATH "Matched whisper.cpp C API include directory")
    set(SOUND_STT_RUNTIME_DIR "" CACHE PATH "Qualified Whisper CPU shared libraries with sibling RUNPATH")
    set(SOUND_STT_MEDIAPIPE_WHEEL "" CACHE FILEPATH "Official pinned Linux x86_64 MediaPipe 1.2.3 wheel")
    if(SOUND_STT_MEDIAPIPE_WHEEL)
        if(NOT CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64)$")
            message(FATAL_ERROR "MediaPipe runtime pack is qualified only on Linux x86_64")
        endif()
        find_package(Python3 REQUIRED COMPONENTS Interpreter)
        set(SOUND_STT_MEDIAPIPE_PACK "${CMAKE_CURRENT_BINARY_DIR}/mediapipe-runtime-pack")
        execute_process(COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/acquire_mediapipe.py"
            "${SOUND_STT_MEDIAPIPE_WHEEL}" "${SOUND_STT_MEDIAPIPE_PACK}" --pack
            RESULT_VARIABLE _sound_mp_result)
        if(NOT _sound_mp_result EQUAL 0)
            message(FATAL_ERROR "MediaPipe runtime provisioning failed")
        endif()
    endif()
    set(SOUND_STT_NEMOTRON_RUNTIME_DIR "" CACHE PATH "Qualified isolated Nemotron runtime and license notices")
    if(SOUND_STT_NEMOTRON_RUNTIME_DIR)
        foreach(asset libsound-nemotron-runtime.so NEMOTRON-TRANSCRIBE-LICENSE NEMOTRON-GGML-LICENSE NEMOTRON-THIRD-PARTY-LICENSES)
            if(NOT EXISTS "${SOUND_STT_NEMOTRON_RUNTIME_DIR}/${asset}")
                message(FATAL_ERROR "Missing Nemotron runtime asset: ${asset}")
            endif()
        endforeach()
    endif()

    if(NOT EXISTS "${SOUND_STT_WHISPER_INCLUDE}/whisper.h" OR NOT EXISTS "${SOUND_STT_RUNTIME_DIR}/libwhisper.so.1")
        message(FATAL_ERROR "STT requires explicit matched Whisper headers and runtime")
    endif()
    target_include_directories(live-latent-lab-sound PRIVATE "${SOUND_STT_WHISPER_INCLUDE}")
    target_link_libraries(live-latent-lab-sound PRIVATE ${CMAKE_DL_LIBS})
endif()

set(SOUND_TRANSLATION_SDK_ROOT "" CACHE PATH "Optional matched native CTranslate2 4.8.5 and SentencePiece SDK")
if(SOUND_TRANSLATION_SDK_ROOT)
    if(NOT stt IN_LIST SOUND_SELECTED_EFFECTS OR NOT (UNIX AND NOT APPLE))
        message(FATAL_ERROR "Native translation currently requires the Linux STT build")
    endif()
    foreach(asset include/ctranslate2/translator.h include/sentencepiece_processor.h
                  lib/libctranslate2.so.4 lib/libsentencepiece.so.0
                  licenses/CT2-LICENSE licenses/SPM-COPYRIGHT)
        if(NOT EXISTS "${SOUND_TRANSLATION_SDK_ROOT}/${asset}")
            message(FATAL_ERROR "Missing native translation SDK asset: ${asset}")
        endif()
    endforeach()
    target_compile_definitions(live-latent-lab-sound PRIVATE SOUND_WITH_TRANSLATION=1)
    target_include_directories(live-latent-lab-sound PRIVATE "${SOUND_TRANSLATION_SDK_ROOT}/include")
    target_link_libraries(live-latent-lab-sound PRIVATE
        "${SOUND_TRANSLATION_SDK_ROOT}/lib/libctranslate2.so.4"
        "${SOUND_TRANSLATION_SDK_ROOT}/lib/libsentencepiece.so.0")
endif()

set(SOUND_HYMT_SDK_ROOT "" CACHE PATH "Optional isolated Hy-MT3 llama.cpp SDK")
if(SOUND_HYMT_SDK_ROOT)
    if(NOT SOUND_TRANSLATION_SDK_ROOT)
        message(FATAL_ERROR "Hy-MT3 requires the native translation stage")
    endif()
    foreach(asset include/llama.h include/ggml-backend.h licenses/LLAMA-LICENSE
                  lib/liblll-hymt-llama.so.0 lib/liblll-hymt-ggml.so.0
                  lib/liblll-hymt-ggml-base.so.0 lib/liblll-hymt-ggml-cpu.so.0 lib/liblll-hymt-ggml-cuda.so.0)
        if(NOT EXISTS "${SOUND_HYMT_SDK_ROOT}/${asset}")
            message(FATAL_ERROR "Missing isolated Hy-MT3 SDK asset: ${asset}")
        endif()
    endforeach()
    target_compile_definitions(live-latent-lab-sound PRIVATE SOUND_WITH_HYMT=1)
    target_sources(live-latent-lab-sound PRIVATE src/engines/translation_hymt_bridge.cpp)
    set_source_files_properties(src/engines/translation_hymt_bridge.cpp PROPERTIES
        INCLUDE_DIRECTORIES "${SOUND_HYMT_SDK_ROOT}/include")
endif()

set(SOUND_ZIPFORMER_RUNTIME_DIR "" CACHE PATH "Optional pinned Sherpa-ONNX CPU runtime")
if((stt IN_LIST SOUND_SELECTED_EFFECTS OR gtcrn IN_LIST SOUND_SELECTED_EFFECTS) AND SOUND_ZIPFORMER_RUNTIME_DIR)
    foreach(asset c-api.h libsound-zipformer-sherpa.so libsound-zipformer-onnxruntime.so SHERPA-LICENSE ONNXRUNTIME-LICENSE ONNXRUNTIME-THIRDPARTYNOTICES.TXT SHA256SUMS)
        if(NOT EXISTS "${SOUND_ZIPFORMER_RUNTIME_DIR}/${asset}")
            message(FATAL_ERROR "Missing Zipformer runtime asset: ${asset}")
        endif()
    endforeach()
    file(SHA256 "${SOUND_ZIPFORMER_RUNTIME_DIR}/c-api.h" SOUND_ZIPFORMER_HEADER_HASH)
    if(NOT SOUND_ZIPFORMER_HEADER_HASH STREQUAL "584fab7e0a2e5efc2655fcf181f5949bf2fb506fbec0994c042cdf57b3ed277b")
        message(FATAL_ERROR "Unqualified Sherpa-ONNX ABI header")
    endif()
    find_package(OpenSSL REQUIRED)
    if(stt IN_LIST SOUND_SELECTED_EFFECTS)
        target_compile_definitions(live-latent-lab-sound PRIVATE SOUND_WITH_ZIPFORMER)
    endif()
    target_include_directories(live-latent-lab-sound PRIVATE "${SOUND_ZIPFORMER_RUNTIME_DIR}")
    target_link_libraries(live-latent-lab-sound PRIVATE OpenSSL::Crypto)
endif()

if(gtcrn IN_LIST SOUND_SELECTED_EFFECTS OR rvc IN_LIST SOUND_SELECTED_EFFECTS)
    find_package(PkgConfig REQUIRED)
    find_package(OpenSSL REQUIRED)
    pkg_check_modules(SOUND_MODEL_CURL REQUIRED IMPORTED_TARGET libcurl>=7.85)
    target_link_libraries(live-latent-lab-sound PRIVATE PkgConfig::SOUND_MODEL_CURL OpenSSL::Crypto)
endif()
if(gtcrn IN_LIST SOUND_SELECTED_EFFECTS)
    if(NOT SOUND_ZIPFORMER_RUNTIME_DIR)
        message(FATAL_ERROR "GTCRN requires the qualified Sherpa 2.0.4 runtime directory")
    endif()
    set(SOUND_GTCRN_TEST_MODEL "" CACHE FILEPATH "Qualified GTCRN test model")
    set(SOUND_GTCRN_TEST_PCM "" CACHE FILEPATH "Synthetic noisy 16 kHz float32 speech fixture")
    include(CTest)
    if(BUILD_TESTING)
        add_executable(verify-gtcrn-stereo-transport tests/verify-gtcrn-stereo-transport.cpp)
        target_include_directories(verify-gtcrn-stereo-transport PRIVATE src)
        add_test(NAME sound-gtcrn-stereo-transport COMMAND verify-gtcrn-stereo-transport)
        add_executable(verify-gtcrn-native tests/verify-gtcrn-native.cpp)
        target_include_directories(verify-gtcrn-native PRIVATE src "${SOUND_ZIPFORMER_RUNTIME_DIR}")
        target_link_libraries(verify-gtcrn-native PRIVATE OpenSSL::Crypto ${CMAKE_DL_LIBS})
        if(SOUND_GTCRN_TEST_MODEL AND SOUND_GTCRN_TEST_PCM)
            add_test(NAME sound-gtcrn-native COMMAND verify-gtcrn-native "${SOUND_ZIPFORMER_RUNTIME_DIR}/libsound-zipformer-sherpa.so" "${SOUND_GTCRN_TEST_MODEL}" "${SOUND_GTCRN_TEST_PCM}" "${SOUND_GTCRN_TEST_PCM}")
        endif()
    endif()
endif()

if(diffusion IN_LIST SOUND_SELECTED_EFFECTS)
    if(NOT (UNIX AND NOT APPLE))
        message(FATAL_ERROR "Sound Audio Diffusion currently supports Linux only")
    endif()
    set(SOUND_SA3_RUNTIME_DIR "" CACHE PATH "Qualified SA3 runtime with private GGML libraries")
    if(NOT EXISTS "${SOUND_SA3_RUNTIME_DIR}/libsa3.so" OR NOT EXISTS "${SOUND_SA3_RUNTIME_DIR}/libsa3_v1.h"
       OR NOT EXISTS "${SOUND_SA3_RUNTIME_DIR}/LICENSE-sa3.txt" OR NOT EXISTS "${SOUND_SA3_RUNTIME_DIR}/LICENSE-ggml.txt")
        message(FATAL_ERROR "Audio Diffusion requires the qualified SA3 runtime, header and licenses")
    endif()
    file(SHA256 "${SOUND_SA3_RUNTIME_DIR}/libsa3_v1.h" SOUND_SA3_HEADER_HASH)
    if(NOT SOUND_SA3_HEADER_HASH STREQUAL "cf00245d5ff407177342d25d1c1c994a9f09da22edc10c9c3588cc8c3c45a1f1")
        message(FATAL_ERROR "Unqualified SA3 ABI header")
    endif()
    target_include_directories(live-latent-lab-sound PRIVATE "${SOUND_SA3_RUNTIME_DIR}")
    target_link_libraries(live-latent-lab-sound PRIVATE ${CMAKE_DL_LIBS})
    set(SOUND_SAME_SOURCE_DIR "" CACHE PATH "Pinned sa3.cpp checkout for isolated SAME-S morph helper")
    if(SOUND_SAME_SOURCE_DIR)
        foreach(pair "${SOUND_SAME_SOURCE_DIR}|89f8f2a2a3faf64a39bff9d2b58aa0ab5699c437" "${SOUND_SAME_SOURCE_DIR}/ggml|4789417a650f598c3fa70cfe59f9544d15d81a7a")
            string(REPLACE "|" ";" parts "${pair}")
            list(GET parts 0 checkout)
            list(GET parts 1 expected)
            execute_process(COMMAND git -C "${checkout}" rev-parse HEAD OUTPUT_VARIABLE revision OUTPUT_STRIP_TRAILING_WHITESPACE RESULT_VARIABLE result)
            execute_process(COMMAND git -C "${checkout}" status --porcelain --untracked-files=no OUTPUT_VARIABLE dirty OUTPUT_STRIP_TRAILING_WHITESPACE RESULT_VARIABLE status_result)
            if(NOT result EQUAL 0 OR NOT status_result EQUAL 0 OR NOT revision STREQUAL expected OR NOT dirty STREQUAL "")
                message(FATAL_ERROR "SAME-S requires clean pinned upstream sources")
            endif()
        endforeach()
        find_package(OpenSSL REQUIRED)
        set(same_ggml "${SOUND_SA3_RUNTIME_DIR}/libsa3-cuda-4789417a-ggml.so.0.29.0")
        set(same_base "${SOUND_SA3_RUNTIME_DIR}/libsa3-cuda-4789417a-ggml-base.so.0.29.0")
        if(NOT EXISTS "${same_ggml}" OR NOT EXISTS "${same_base}")
            message(FATAL_ERROR "SAME-S requires the qualified private GGML runtime")
        endif()
        add_executable(sound-sa3-morph tools/sa3-latent-morph.cpp)
        target_compile_features(sound-sa3-morph PRIVATE cxx_std_17)
        target_include_directories(sound-sa3-morph PRIVATE "${SOUND_SAME_SOURCE_DIR}/src" "${SOUND_SAME_SOURCE_DIR}/ggml/include")
        target_link_libraries(sound-sa3-morph PRIVATE "${same_ggml}" "${same_base}" OpenSSL::Crypto)
        set_target_properties(sound-sa3-morph PROPERTIES INSTALL_RPATH "$ORIGIN")
        target_compile_definitions(live-latent-lab-sound PRIVATE SOUND_WITH_SAME_MORPH=1)
    endif()
endif()

if(tts IN_LIST SOUND_SELECTED_EFFECTS)
    set(SOUND_NANO_RUNTIME_DIR "" CACHE PATH "Builder-provisioned independent CUDA Chatterbox Nano runtime")
    if(SOUND_NANO_RUNTIME_DIR)
        if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux" OR NOT CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64)$")
            message(FATAL_ERROR "Nano runtime candidate is qualified only on Linux x86_64")
        endif()
        foreach(asset SOURCE-PINS requirements.lock python/bin/python3.11 python/lib/python3.11/LICENSE.txt
                      source/chatterbox/LICENSE source/perth/LICENSE
                      source/chatterbox/src/chatterbox/tts_turbo.py
                      source/perth/src/perth/perth_net/pretrained/implicit/perth_net_250000.pth.tar)
            if(NOT EXISTS "${SOUND_NANO_RUNTIME_DIR}/${asset}")
                message(FATAL_ERROR "Missing Nano runtime asset: ${asset}")
            endif()
        endforeach()
        file(SHA256 "${SOUND_NANO_RUNTIME_DIR}/requirements.lock" nano_lock)
        file(SHA256 "${CMAKE_CURRENT_SOURCE_DIR}/tools/nano-runtime/requirements.lock" source_lock)
        if(NOT nano_lock STREQUAL source_lock)
            message(FATAL_ERROR "Nano runtime lock mismatch")
        endif()
        file(READ "${SOUND_NANO_RUNTIME_DIR}/SOURCE-PINS" nano_pins)
        if(NOT nano_pins STREQUAL "chatterbox=5de7a54aa4e5e2baadb0182dde554908b48b85c2\nperth=ff1c8ac55a976971245cdd53c18d6131ca00d993\n")
            message(FATAL_ERROR "Nano source pins mismatch")
        endif()
    endif()
    set(SOUND_READER_RUNTIME_DIR "" CACHE PATH "Builder-provisioned relocatable CPU Kokoro/Piper reader")
    if(SOUND_READER_RUNTIME_DIR)
        if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux" OR NOT CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64)$")
            message(FATAL_ERROR "Reader runtime candidate is qualified only on Linux x86_64")
        endif()
        foreach(asset run-reader requirements.lock python/bin/python3.12 python/lib/python3.12/LICENSE.txt
                      worker/tts_worker.py worker/native_codec_cpp.py worker/native_zonos3.py)
            if(NOT EXISTS "${SOUND_READER_RUNTIME_DIR}/${asset}")
                message(FATAL_ERROR "Missing reader runtime asset: ${asset}")
            endif()
        endforeach()
        file(SHA256 "${SOUND_READER_RUNTIME_DIR}/requirements.lock" runtime_lock)
        file(SHA256 "${CMAKE_CURRENT_SOURCE_DIR}/tools/reader-runtime/requirements.lock" source_lock)
        if(NOT runtime_lock STREQUAL source_lock)
            message(FATAL_ERROR "Reader runtime lock mismatch")
        endif()
    endif()
    include(cmake/reader_native_speech.cmake)
    set(SOUND_SPECTRAL_LOCAL_SOURCE "" CACHE PATH "Local-only voice-synth-lab source checkout; not for redistribution")
    if(SOUND_SPECTRAL_LOCAL_SOURCE)
        if(NOT SOUND_READER_RUNTIME_DIR OR DEFINED ENV{CI})
            message(FATAL_ERROR "Spectral requires the private reader runtime and a local-only build; redistribution not cleared")
        endif()
        find_package(Git REQUIRED)
        find_program(SOUND_SPECTRAL_CARGO cargo REQUIRED)
        execute_process(COMMAND "${GIT_EXECUTABLE}" -C "${SOUND_SPECTRAL_LOCAL_SOURCE}" rev-parse HEAD
            OUTPUT_VARIABLE spectral_revision OUTPUT_STRIP_TRAILING_WHITESPACE RESULT_VARIABLE result)
        if(NOT result EQUAL 0 OR NOT spectral_revision STREQUAL "cc3224b18dac8293566f98ef8eee123ecb464a93")
            message(FATAL_ERROR "Unqualified spectral source revision")
        endif()
        execute_process(COMMAND "${GIT_EXECUTABLE}" -C "${SOUND_SPECTRAL_LOCAL_SOURCE}" status --porcelain --untracked-files=no
            OUTPUT_VARIABLE spectral_dirty RESULT_VARIABLE result)
        if(NOT result EQUAL 0 OR spectral_dirty)
            message(FATAL_ERROR "Spectral source has tracked modifications")
        endif()
        set(spectral_target "${CMAKE_CURRENT_BINARY_DIR}/spectral-cargo")
        add_custom_target(sound_spectral_local ALL
            COMMAND "${SOUND_SPECTRAL_CARGO}" build --locked --offline --release
                --manifest-path "${SOUND_SPECTRAL_LOCAL_SOURCE}/Cargo.toml"
                --target-dir "${spectral_target}" --example text-voice --example pitched-score
            VERBATIM)
        file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/spectral-LOCAL-ONLY.txt"
            "Local qualification only; no redistribution license established. Source revision: ${spectral_revision}\n")
    endif()

    foreach(gen v2 v4)
        string(TOUPPER "${gen}" upper)
        set(SOUND_SCYLLA_${upper}_PACK "" CACHE PATH "Builder-provisioned Scylla ${gen} runtime")
        set(pack "${SOUND_SCYLLA_${upper}_PACK}")
        if(pack)
            if(NOT SOUND_READER_RUNTIME_DIR)
                message(FATAL_ERROR "Scylla requires the packaged interpreter")
            endif()
            foreach(asset requirements.lock SOURCE-REVISION source/LICENSE native/libscyllasband.so site/ai_edge_litert/libLiteRt.so)
                if(NOT EXISTS "${pack}/${asset}")
                    message(FATAL_ERROR "Missing Scylla ${gen} pack member: ${asset}")
                endif()
            endforeach()
            file(SHA256 "${pack}/requirements.lock" actual)
            file(SHA256 "${CMAKE_CURRENT_SOURCE_DIR}/tools/scylla-runtime/${gen}.lock" expected)
            if(NOT actual STREQUAL expected)
                message(FATAL_ERROR "Scylla ${gen} lock mismatch")
            endif()
            if(gen STREQUAL "v2")
                set(digest ca9f72762cbbb285202fdbf8b61b9cf4d2f37edacd25a811b887c1fb579bc3c7)
                set(revision a32552b28021a60eeb9ebab10f644b08e5cea0a5)
            else()
                set(digest 8ece4e96f067a5a45a2cf3f4dedbee927bf5a41d13f64a0a703d9cbce9648513)
                set(revision 2753ac1eb72fd4623915da4d8d12fcc6bfca7058)
            endif()
            sound_check_speech_member("${pack}/native/libscyllasband.so" "${digest}")
            file(READ "${pack}/SOURCE-REVISION" actual_revision)
            string(STRIP "${actual_revision}" actual_revision)
            if(NOT actual_revision STREQUAL revision)
                message(FATAL_ERROR "Scylla source revision mismatch")
            endif()
        endif()
    endforeach()

    set(SOUND_READER_CODEC_CPU_ARCHIVE "" CACHE FILEPATH "Qualified codec.cpp v0.1.0 Linux x64 CPU release archive")
    if(SOUND_READER_CODEC_CPU_ARCHIVE)
        if(NOT SOUND_READER_RUNTIME_DIR)
            message(FATAL_ERROR "Soprano package requires the managed reader runtime")
        endif()
        find_package(Python3 REQUIRED COMPONENTS Interpreter)
        set(SOUND_READER_CODEC_PACK "${CMAKE_CURRENT_BINARY_DIR}/codec-cpu-pack")
        execute_process(COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/acquire_codec_cpu.py"
            "${SOUND_READER_CODEC_CPU_ARCHIVE}" "${SOUND_READER_CODEC_PACK}" RESULT_VARIABLE result)
        if(NOT result EQUAL 0)
            message(FATAL_ERROR "Codec CPU runtime provisioning failed")
        endif()
    endif()
    if(NOT (UNIX AND NOT APPLE))
        message(FATAL_ERROR "Sound TTS workers currently support Linux only")
    endif()
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(SOUND_CURL REQUIRED IMPORTED_TARGET libcurl)
    pkg_check_modules(SOUND_TTS_AV REQUIRED IMPORTED_TARGET libavformat libavcodec libavutil libswresample)
    target_link_libraries(live-latent-lab-sound PRIVATE PkgConfig::SOUND_CURL PkgConfig::SOUND_TTS_AV)
endif()
foreach(effect IN LISTS SOUND_SELECTED_EFFECTS)
    string(TOUPPER "${effect}" effect_define)
    target_compile_definitions(live-latent-lab-sound PRIVATE SOUND_WITH_${effect_define}=1)
endforeach()
if(SOUND_TOOLS_MENU)
    target_compile_definitions(live-latent-lab-sound PRIVATE SOUND_WITH_TOOLS_MENU=1)
endif()

# MeanVC2's isolated helper and runtime belong to the installed package.
# Runtime paths here are build inputs, never end-user settings.
if(meanvc2_bridge IN_LIST SOUND_SELECTED_EFFECTS)
    if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
        message(FATAL_ERROR "MeanVC2 bridge currently requires Linux")
    endif()
    option(SOUND_MEANVC2_EXTERNAL_ONLY "Developer-only external MeanVC2 bridge without packaged helper" OFF)
    set(SOUND_MEANVC2_AUDIOCPP_ROOT "" CACHE PATH "Builder-owned pinned audio.cpp source checkout")
    set(SOUND_MEANVC2_AUDIOCPP_LIBRARY "" CACHE FILEPATH "Builder-owned dedicated audio.cpp MeanVC2 shared library")
    if(NOT SOUND_MEANVC2_EXTERNAL_ONLY)
        foreach(asset include/audiocpp.h LICENSE external/ggml/LICENSE external/cJSON/LICENSE
                      external/libyaml/License external/sentencepiece/LICENSE
                      external/sentencepiece/third_party/absl/LICENSE
                      external/sentencepiece/third_party/protobuf-lite/LICENSE
                      external/sentencepiece/third_party/esaxx/LICENSE
                      external/sentencepiece/third_party/darts_clone/LICENSE)
            if(NOT EXISTS "${SOUND_MEANVC2_AUDIOCPP_ROOT}/${asset}")
                message(FATAL_ERROR "Missing audio.cpp build input: ${asset}")
            endif()
        endforeach()
        if(NOT EXISTS "${SOUND_MEANVC2_AUDIOCPP_LIBRARY}")
            message(FATAL_ERROR "MeanVC2 requires a builder-provisioned dedicated audio.cpp runtime")
        endif()
        find_package(Git REQUIRED)
        execute_process(COMMAND "${GIT_EXECUTABLE}" -C "${SOUND_MEANVC2_AUDIOCPP_ROOT}" rev-parse HEAD
            RESULT_VARIABLE _mvc_revision_result OUTPUT_VARIABLE _mvc_revision OUTPUT_STRIP_TRAILING_WHITESPACE)
        if(NOT _mvc_revision_result EQUAL 0 OR NOT _mvc_revision STREQUAL "26b89278100deedf4d2c54488648b9ed43b9788c")
            message(FATAL_ERROR "MeanVC2 requires the qualified audio.cpp source revision")
        endif()
        execute_process(COMMAND "${GIT_EXECUTABLE}" -C "${SOUND_MEANVC2_AUDIOCPP_ROOT}" diff --quiet HEAD --
            RESULT_VARIABLE _mvc_dirty)
        if(NOT _mvc_dirty EQUAL 0)
            message(FATAL_ERROR "MeanVC2 requires unmodified tracked audio.cpp source")
        endif()
        add_executable(sound-meanvc2-native tools/meanvc2-sidecar.c)
        target_include_directories(sound-meanvc2-native PRIVATE src "${SOUND_MEANVC2_AUDIOCPP_ROOT}/include")
        target_link_libraries(sound-meanvc2-native PRIVATE "${SOUND_MEANVC2_AUDIOCPP_LIBRARY}")
        set_target_properties(sound-meanvc2-native PROPERTIES INSTALL_RPATH "$ORIGIN")
        target_compile_definitions(live-latent-lab-sound PRIVATE SOUND_WITH_MEANVC2_NATIVE=1)
    endif()
endif()

# Native separation lives in a private helper, not the OBS module.
# Match the headers and runtime supplied by a qualified audio.cpp build.
set(SOUND_STEM_NATIVE_RUNTIME_DIR "" CACHE PATH "Optional qualified native RoFormer runtime directory")
# A local module-only upgrade can preserve an already qualified and deployed
# stem helper, without relinking it against a different audio.cpp SDK.
set(SOUND_STEM_NATIVE_EXISTING_HELPER "" CACHE FILEPATH "Existing installed native stem helper for local module-only builds")
if(SOUND_STEM_NATIVE_EXISTING_HELPER)
    if(NOT stem_live IN_LIST SOUND_SELECTED_EFFECTS OR SOUND_STEM_NATIVE_RUNTIME_DIR)
        message(FATAL_ERROR "Existing stem helper requires stem_live and no SDK rebuild")
    endif()
    get_filename_component(stem_existing_dir "${SOUND_STEM_NATIVE_EXISTING_HELPER}" DIRECTORY)
    foreach(asset "${SOUND_STEM_NATIVE_EXISTING_HELPER}" "${stem_existing_dir}/libaudiocpp.so.0")
        if(NOT EXISTS "${asset}" OR IS_DIRECTORY "${asset}")
            message(FATAL_ERROR "Missing deployed native stem asset: ${asset}")
        endif()
    endforeach()
    target_compile_definitions(live-latent-lab-sound PRIVATE SOUND_WITH_STEM_NATIVE=1)
endif()

if(stem_live IN_LIST SOUND_SELECTED_EFFECTS AND SOUND_STEM_NATIVE_RUNTIME_DIR)
    foreach(asset audiocpp.h libaudiocpp.so.0.1.0 LICENSE-audiocpp.txt LICENSE-ggml.txt)
        if(NOT EXISTS "${SOUND_STEM_NATIVE_RUNTIME_DIR}/${asset}")
            message(FATAL_ERROR "Native stem runtime missing ${asset}")
        endif()
    endforeach()
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(STEM_SAMPLERATE REQUIRED IMPORTED_TARGET samplerate)
    add_executable(sound-stem-native src/stem-native-worker.cpp)
    target_include_directories(sound-stem-native PRIVATE "${SOUND_STEM_NATIVE_RUNTIME_DIR}")
    target_link_libraries(sound-stem-native PRIVATE "${SOUND_STEM_NATIVE_RUNTIME_DIR}/libaudiocpp.so.0.1.0" PkgConfig::STEM_SAMPLERATE)
    set_target_properties(sound-stem-native PROPERTIES INSTALL_RPATH "$ORIGIN")
    target_compile_definitions(live-latent-lab-sound PRIVATE SOUND_WITH_STEM_NATIVE=1)
endif()

# Unique log tokens identify exact candidate builds.
if(stem_live IN_LIST SOUND_SELECTED_EFFECTS AND NOT SOUND_TOOLS_MENU)
    string(RANDOM LENGTH 16 ALPHABET 0123456789abcdef SOUND_STEM_BUILD_NONCE)
    target_compile_definitions(live-latent-lab-sound PRIVATE
        "SOUND_STEM_BUILD_MARKER=\"SOUND_STEM_LIVE_CANDIDATE_${SOUND_STEM_BUILD_NONCE}\"")
    file(WRITE "${CMAKE_BINARY_DIR}/sound-stem-build-nonce.txt" "${SOUND_STEM_BUILD_NONCE}\n")
endif()
if(SOUND_SELECTED_EFFECTS STREQUAL "yamnet" AND NOT SOUND_TOOLS_MENU)
    string(RANDOM LENGTH 16 ALPHABET 0123456789abcdef SOUND_YAMNET_BUILD_NONCE)
    target_compile_definitions(live-latent-lab-sound PRIVATE
        "SOUND_YAMNET_BUILD_MARKER=\"SOUND_YAMNET_ASYNC_CANDIDATE_${SOUND_YAMNET_BUILD_NONCE}\"")
    file(WRITE "${CMAKE_BINARY_DIR}/sound-yamnet-build-nonce.txt"
        "${SOUND_YAMNET_BUILD_NONCE}\n")
endif()

# Check if LibOBS_LIBRARY is set (it might be empty if we just fetched headers)
if(LibOBS_LIBRARY)
    target_link_libraries(live-latent-lab-sound PRIVATE ${LibOBS_LIBRARY})
else()
    # If no library, we rely on dynamic lookup (Linux/macOS)
    if(APPLE)
        set_target_properties(live-latent-lab-sound PROPERTIES LINK_FLAGS "-undefined dynamic_lookup")
    elseif(UNIX AND NOT WIN32)
        set_target_properties(live-latent-lab-sound PROPERTIES LINK_FLAGS "-Wl,-undefined,dynamic_lookup")
    endif()
endif()

target_include_directories(live-latent-lab-sound PRIVATE
    src
    ${LibOBS_INCLUDE_DIR}
)
if(SOUND_NEEDS_ONNX)
    target_link_libraries(live-latent-lab-sound PRIVATE onnx_runtime_lib)
endif()
if(whisper IN_LIST SOUND_SELECTED_EFFECTS)
    target_link_libraries(live-latent-lab-sound PRIVATE
        Freetype::Freetype whisper nlohmann_json::nlohmann_json)
    target_include_directories(live-latent-lab-sound PRIVATE
        ${pocketfft_SOURCE_DIR})
endif()
if(demucs_filter IN_LIST SOUND_SELECTED_EFFECTS OR
   demucs_source IN_LIST SOUND_SELECTED_EFFECTS)
    target_link_libraries(live-latent-lab-sound PRIVATE Eigen3::Eigen)
    target_include_directories(live-latent-lab-sound PRIVATE
        ${demucs_onnx_SOURCE_DIR}/src ${eigen_SOURCE_DIR})
endif()
if(SOUND_SELECTED_EFFECTS)
    target_link_libraries(live-latent-lab-sound PRIVATE pthread)
endif()
if(SOUND_TOOLS_MENU)
    target_link_libraries(live-latent-lab-sound PRIVATE
        Qt6::Core Qt6::Gui Qt6::Widgets)
endif()

# Properties
set_target_properties(live-latent-lab-sound PROPERTIES
    PREFIX ""
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON
    INSTALL_RPATH "$ORIGIN"
    BUILD_WITH_INSTALL_RPATH TRUE
)

if(WIN32)
    set_target_properties(live-latent-lab-sound PROPERTIES SUFFIX ".dll")
elseif(APPLE)
    set_target_properties(live-latent-lab-sound PROPERTIES SUFFIX ".so" BUNDLE FALSE)
else()
    set_target_properties(live-latent-lab-sound PROPERTIES SUFFIX ".so")
endif()

# =============================================================================
# Installation
# =============================================================================
include(GNUInstallDirs)
if(NOT DEFINED OBS_PLUGIN_DESTINATION)
    set(OBS_PLUGIN_DESTINATION "${CMAKE_INSTALL_LIBDIR}/obs-plugins")
endif()
if(NOT DEFINED OBS_DATA_DESTINATION)
    set(OBS_DATA_DESTINATION "${CMAKE_INSTALL_DATAROOTDIR}/obs/obs-plugins/${CMAKE_PROJECT_NAME}")
endif()

install(TARGETS live-latent-lab-sound LIBRARY DESTINATION ${OBS_PLUGIN_DESTINATION})
if(tts IN_LIST SOUND_SELECTED_EFFECTS AND SOUND_NANO_RUNTIME_DIR)
    install(DIRECTORY "${SOUND_NANO_RUNTIME_DIR}/"
        DESTINATION "${OBS_DATA_DESTINATION}/nano-runtime" USE_SOURCE_PERMISSIONS
        PATTERN "__pycache__" EXCLUDE PATTERN "*.pyc" EXCLUDE
        PATTERN "site-packages/bin" EXCLUDE
        PATTERN "t3_nano_v1.safetensors" EXCLUDE PATTERN "s3gen_meanflow.safetensors" EXCLUDE
        PATTERN "ve.safetensors" EXCLUDE PATTERN "conds.pt" EXCLUDE)
    install(PROGRAMS tools/nano-runtime/run-nano DESTINATION "${OBS_DATA_DESTINATION}/nano-runtime")
    install(FILES tools/tts_worker.py tools/native_zonos3.py tools/native_codec_cpp.py DESTINATION "${OBS_DATA_DESTINATION}/nano-runtime/worker")
endif()
if(tts IN_LIST SOUND_SELECTED_EFFECTS AND SOUND_READER_RUNTIME_DIR)
    # Package dependency closure, but install the current project-owned
    # worker sources, not a stale copy from the provisioning build.
    install(DIRECTORY "${SOUND_READER_RUNTIME_DIR}/python/"
        DESTINATION "${OBS_DATA_DESTINATION}/reader-runtime/python" USE_SOURCE_PERMISSIONS
        PATTERN "__pycache__" EXCLUDE PATTERN "*.pyc" EXCLUDE
        PATTERN "*.onnx" EXCLUDE PATTERN "*.gguf" EXCLUDE PATTERN "*.safetensors" EXCLUDE
        PATTERN "site-packages/bin" EXCLUDE)
    foreach(gen v2 v4)
        string(TOUPPER "${gen}" upper)
        if(SOUND_SCYLLA_${upper}_PACK)
            install(DIRECTORY "${SOUND_SCYLLA_${upper}_PACK}/"
                DESTINATION "${OBS_DATA_DESTINATION}/reader-runtime/scylla-${gen}" USE_SOURCE_PERMISSIONS
                PATTERN "__pycache__" EXCLUDE PATTERN "*.pyc" EXCLUDE
                PATTERN "*.onnx" EXCLUDE PATTERN "*.tflite" EXCLUDE PATTERN "*.safetensors" EXCLUDE)
        endif()
    endforeach()
    if(SOUND_SCYLLA_V2_PACK OR SOUND_SCYLLA_V4_PACK)
        install(PROGRAMS tools/reader-runtime/run-scylla DESTINATION "${OBS_DATA_DESTINATION}/reader-runtime")
        install(FILES tools/scylla_tts_worker.py DESTINATION "${OBS_DATA_DESTINATION}/reader-runtime/worker")
    endif()
    if(SOUND_SPECTRAL_LOCAL_SOURCE)
        install(PROGRAMS "${spectral_target}/release/examples/text-voice" "${spectral_target}/release/examples/pitched-score"
            DESTINATION "${OBS_DATA_DESTINATION}/reader-runtime/spectral-native")
        install(FILES "${CMAKE_CURRENT_BINARY_DIR}/spectral-LOCAL-ONLY.txt"
            DESTINATION "${OBS_DATA_DESTINATION}/reader-runtime/spectral-native" RENAME LOCAL-ONLY.txt)
        install(PROGRAMS tools/reader-runtime/run-spectral DESTINATION "${OBS_DATA_DESTINATION}/reader-runtime")
        install(FILES tools/spectral_tts_worker.py DESTINATION "${OBS_DATA_DESTINATION}/reader-runtime/worker")
    endif()
    if(SOUND_READER_BARK_BINARY)
        install(PROGRAMS "${SOUND_READER_BARK_BINARY}" DESTINATION "${OBS_DATA_DESTINATION}/reader-runtime/bark-native" RENAME sound-bark)
        install(FILES tools/bark-worker/LICENSE-BARK tools/bark-worker/LICENSE-GGML tools/bark-worker/LICENSE-SUNO tools/bark-worker/NOTICE-ENCODEC
            DESTINATION "${OBS_DATA_DESTINATION}/reader-runtime/bark-native")
        sound_install_native_speech_cuda("${OBS_DATA_DESTINATION}/reader-runtime/bark-native")
        install(PROGRAMS tools/reader-runtime/run-bark DESTINATION "${OBS_DATA_DESTINATION}/reader-runtime")
        install(FILES tools/bark_tts_worker.py DESTINATION "${OBS_DATA_DESTINATION}/reader-runtime/worker")
    endif()
    if(SOUND_READER_ZONOS_RUNTIME)
        sound_zonos_member(zonos3-server b22d43f2e560bb14b05b510df80916e1be202ab9530051e6b12dcabd130e9a47 zonos3-server)
        sound_zonos_member(libggml-base.so.0.27.0 fa9cc0800c492168dd5bd33c57ab723e810082cc3d1f38da664faa13f241c33c libggml-base.so.0)
        sound_zonos_member(libggml-cpu.so.0.27.0 1d92b167658c78da6a25ad5708bb5bd4ab49174d33059efe0474a36234273807 libggml-cpu.so.0)
        sound_zonos_member(libggml-cuda.so.0.27.0 1143b575223e02043e02ea3a984ec24ac61691f6524da3df3a9213d9b813368f libggml-cuda.so.0)
        sound_zonos_member(libggml.so.0.27.0 256f2dbd9dd90d979055d086f3e387533411575c0d883953ebc71e8ce05ef28e libggml.so.0)
        sound_zonos_member(LICENSE-ggml 94f29bbed6a22c35b992c5c6ebf0e7c92f13b836b90f36f461c9cf2f0f1d010d LICENSE-ggml)
        sound_zonos_member(LICENSE-textnorm 98216c34413fa17aeaaba8aeec41d157609b6b8f6c07cf6250239128cf616bb5 LICENSE-textnorm)
        sound_zonos_member(LICENSE-zonos3 98216c34413fa17aeaaba8aeec41d157609b6b8f6c07cf6250239128cf616bb5 LICENSE-zonos3)
        sound_zonos_member(SOURCE-PINS.json c016e531e730e43dfbe68672b9243f2aaa2aa6c7a46aa540f4ff4fdea2e1d4e0 SOURCE-PINS.json)
        sound_install_native_speech_cuda("${OBS_DATA_DESTINATION}/reader-runtime/zonos-native")
    endif()
    if(SOUND_READER_NATIVE_TURBO_LIBRARY)
        sound_install_native_speech("${SOUND_READER_NATIVE_TURBO_LIBRARY}" "${OBS_DATA_DESTINATION}/reader-runtime/native-turbo")
    endif()
    if(SOUND_READER_NATIVE_KOKORO_LIBRARY)
        sound_install_native_speech("${SOUND_READER_NATIVE_KOKORO_LIBRARY}" "${OBS_DATA_DESTINATION}/reader-runtime/native-kokoro")
        sound_install_native_speech_cuda("${OBS_DATA_DESTINATION}/reader-runtime/native-kokoro")
    endif()
    if(SOUND_READER_CODEC_CPU_ARCHIVE)
        install(DIRECTORY "${SOUND_READER_CODEC_PACK}/" DESTINATION "${OBS_DATA_DESTINATION}/reader-runtime/codec-cpu" USE_SOURCE_PERMISSIONS)
    endif()
    install(PROGRAMS tools/reader-runtime/run-reader DESTINATION "${OBS_DATA_DESTINATION}/reader-runtime")
    install(FILES tools/reader-runtime/requirements.lock DESTINATION "${OBS_DATA_DESTINATION}/reader-runtime")
    install(FILES tools/tts_worker.py tools/native_zonos3.py tools/native_codec_cpp.py tools/native_kokoro.py tools/native_turbo.py tools/native_moshi.py
        DESTINATION "${OBS_DATA_DESTINATION}/reader-runtime/worker")
endif()
if(neural_resonator IN_LIST SOUND_SELECTED_EFFECTS)
    install(TARGETS sound-neural-resonator RUNTIME DESTINATION "${OBS_DATA_DESTINATION}/neural-resonator")
    install(FILES tools/neural-resonator/LICENSE-UPSTREAM DESTINATION "${OBS_DATA_DESTINATION}/neural-resonator")
    if(SOUND_WORKER_ORT_CPU_ROOT)
        sound_install_worker_ort("${OBS_DATA_DESTINATION}/neural-resonator")
    endif()
endif()

if(neural_inference IN_LIST SOUND_SELECTED_EFFECTS AND SOUND_ANIRA_LOCAL_STAGE)
    # This is a private local stage only: upstream alpha archive omits
    # redistribution notices. Do not include it in public release artifacts.
    install(TARGETS sound-anira-worker RUNTIME DESTINATION "${OBS_DATA_DESTINATION}/anira-worker" COMPONENT anira-local EXCLUDE_FROM_ALL)
    install(FILES ${SOUND_ANIRA_LOCAL_LIBRARIES} "${CMAKE_CURRENT_SOURCE_DIR}/tools/anira-worker/LOCAL-ONLY.txt"
        DESTINATION "${OBS_DATA_DESTINATION}/anira-worker" COMPONENT anira-local EXCLUDE_FROM_ALL)
endif()
if(neural_capture IN_LIST SOUND_SELECTED_EFFECTS)
    install(FILES "${SOUND_NAM_ROOT}/LICENSE" DESTINATION "${OBS_DATA_DESTINATION}/licenses/nam" RENAME LICENSE-NAM)
    file(GLOB nam_eigen_notices "${SOUND_NAM_ROOT}/Dependencies/eigen/COPYING.*" "${SOUND_NAM_ROOT}/Dependencies/eigen/LICENSE")
    install(FILES ${nam_eigen_notices} third_party/nam-notices/LICENSE-nlohmann DESTINATION "${OBS_DATA_DESTINATION}/licenses/nam")
endif()
if(crepe IN_LIST SOUND_SELECTED_EFFECTS)
    install(TARGETS sound-crepe-worker RUNTIME DESTINATION "${OBS_DATA_DESTINATION}/crepe-worker")
    install(FILES tools/crepe-worker/LICENSE-CREPE DESTINATION "${OBS_DATA_DESTINATION}/crepe-worker")
    if(SOUND_WORKER_ORT_CPU_ROOT)
        sound_install_worker_ort("${OBS_DATA_DESTINATION}/crepe-worker")
    endif()
endif()

if(fargan IN_LIST SOUND_SELECTED_EFFECTS)
    install(FILES "${SOUND_FARGAN_LICENSE}" DESTINATION "${OBS_DATA_DESTINATION}/licenses/opus")
endif()
if(TARGET sound-dac44-native)
    install(TARGETS sound-dac44-native RUNTIME DESTINATION "${OBS_DATA_DESTINATION}/dac44-native")
endif()
if(TARGET sound-dac-native)
    install(TARGETS sound-dac-native RUNTIME DESTINATION "${OBS_DATA_DESTINATION}/dac-native")
endif()

# Package only maintained runtime resources, never ignored local assets.
install(FILES data/manifest.json DESTINATION "${OBS_DATA_DESTINATION}")
install(FILES data/locale/en-US.ini DESTINATION "${OBS_DATA_DESTINATION}/locale")
if(rvc_streaming IN_LIST SOUND_SELECTED_EFFECTS)
    install(TARGETS sound-rvc-native-checkpoint RUNTIME DESTINATION "${OBS_DATA_DESTINATION}/rvc-import")
    install(FILES third_party/mobile-rvc-reader/LICENSE DESTINATION "${OBS_DATA_DESTINATION}/licenses/mobile-rvc-reader")
    install(FILES tests/rvc_native_weights.py tests/qualify-rvc-decoder.py tests/benchmark-rvc-decoder-precision.py tests/rvc_decoder_precision.py tests/prepare-rvc-precision-package.py tests/rvc_precision_import.py tests/check-rvc-import-setup.py tests/prepare-rvc-import.py tests/prepare-rvc-streaming-package.py
        tests/import-rvc-template.py tests/prepare-rvc-static-encoder.py
        tests/package-rvc-streaming-voice.py tests/prepare-rvc-retrieval-package.py
        DESTINATION "${OBS_DATA_DESTINATION}/rvc-import")
endif()
if(stem_live IN_LIST SOUND_SELECTED_EFFECTS)
    install(FILES tools/sound-stems.py tools/live_stem_sidecar.py tools/live_stem_v2.py
        tools/melband_model.py DESTINATION "${OBS_DATA_DESTINATION}/stem-worker")
endif()
if(TARGET sound-meanvc2-native)
    install(TARGETS sound-meanvc2-native RUNTIME DESTINATION "${OBS_DATA_DESTINATION}/meanvc2-native")
    install(FILES "${SOUND_MEANVC2_AUDIOCPP_LIBRARY}"
        DESTINATION "${OBS_DATA_DESTINATION}/meanvc2-native" RENAME libaudiocpp.so.0)
    function(sound_meanvc2_notice source name)
        install(FILES "${SOUND_MEANVC2_AUDIOCPP_ROOT}/${source}"
            DESTINATION "${OBS_DATA_DESTINATION}/meanvc2-native" RENAME "${name}")
    endfunction()
    sound_meanvc2_notice(LICENSE LICENSE-audiocpp.txt)
    sound_meanvc2_notice(external/ggml/LICENSE LICENSE-ggml.txt)
    sound_meanvc2_notice(external/cJSON/LICENSE LICENSE-cJSON.txt)
    sound_meanvc2_notice(external/libyaml/License LICENSE-libyaml.txt)
    sound_meanvc2_notice(external/sentencepiece/LICENSE LICENSE-sentencepiece.txt)
    foreach(dep absl protobuf-lite esaxx darts_clone)
        sound_meanvc2_notice(external/sentencepiece/third_party/${dep}/LICENSE LICENSE-${dep}.txt)
    endforeach()
endif()
if(TARGET sound-stem-native)
    install(TARGETS sound-stem-native RUNTIME DESTINATION "${OBS_DATA_DESTINATION}/stem-native")
    install(FILES "${SOUND_STEM_NATIVE_RUNTIME_DIR}/libaudiocpp.so.0.1.0"
        DESTINATION "${OBS_DATA_DESTINATION}/stem-native" RENAME libaudiocpp.so.0)
    install(FILES "${SOUND_STEM_NATIVE_RUNTIME_DIR}/LICENSE-audiocpp.txt"
        "${SOUND_STEM_NATIVE_RUNTIME_DIR}/LICENSE-ggml.txt"
        DESTINATION "${OBS_DATA_DESTINATION}/stem-native")
endif()


if(SOUND_NEEDS_ONNX AND UNIX AND NOT APPLE)
    install(DIRECTORY "${onnxruntime_SOURCE_DIR}/lib/"
        DESTINATION "${OBS_PLUGIN_DESTINATION}"
        FILES_MATCHING PATTERN "libonnxruntime.so*")
endif()
if(whisper IN_LIST SOUND_SELECTED_EFFECTS AND UNIX AND NOT APPLE)
    install(DIRECTORY "${CMAKE_BINARY_DIR}/bin/"
        DESTINATION "${OBS_PLUGIN_DESTINATION}"
        FILES_MATCHING
            PATTERN "libwhisper.so*"
            PATTERN "libggml.so*"
            PATTERN "libggml-base.so*"
            PATTERN "libggml-cpu.so*")
endif()

if(stt IN_LIST SOUND_SELECTED_EFFECTS)
    install(DIRECTORY "${SOUND_STT_RUNTIME_DIR}/" DESTINATION "${OBS_PLUGIN_DESTINATION}/stt-runtime"
        FILES_MATCHING PATTERN "libwhisper.so*" PATTERN "libggml.so*" PATTERN "libggml-base.so*" PATTERN "libggml-cpu.so*" PATTERN "LICENSE")
    if(SOUND_STT_MEDIAPIPE_WHEEL)
        install(FILES "${SOUND_STT_MEDIAPIPE_PACK}/libmediapipe-1.2.3.so"
                      "${SOUND_STT_MEDIAPIPE_PACK}/LICENSE"
                      "${SOUND_STT_MEDIAPIPE_PACK}/NOTICE"
            DESTINATION "${OBS_PLUGIN_DESTINATION}/stt-runtime/mediapipe")
    endif()
    if(SOUND_STT_NEMOTRON_RUNTIME_DIR)
        install(DIRECTORY "${SOUND_STT_NEMOTRON_RUNTIME_DIR}/" DESTINATION "${OBS_PLUGIN_DESTINATION}/stt-runtime"
            FILES_MATCHING PATTERN "libsound-nemotron-runtime.so" PATTERN "NEMOTRON-*-LICENSE" PATTERN "NEMOTRON-THIRD-PARTY-LICENSES")
    endif()

endif()


if(diffusion IN_LIST SOUND_SELECTED_EFFECTS)
    if(TARGET sound-sa3-morph)
        install(TARGETS sound-sa3-morph RUNTIME DESTINATION "${OBS_PLUGIN_DESTINATION}/sa3-runtime")
    endif()
    install(DIRECTORY "${SOUND_SA3_RUNTIME_DIR}/" DESTINATION "${OBS_PLUGIN_DESTINATION}/sa3-runtime"
        FILES_MATCHING PATTERN "libsa3*.so*" PATTERN "LICENSE*.txt" PATTERN "THIRD_PARTY_NOTICES.md" PATTERN "SHA256SUMS")
endif()

if((stt IN_LIST SOUND_SELECTED_EFFECTS OR gtcrn IN_LIST SOUND_SELECTED_EFFECTS) AND SOUND_ZIPFORMER_RUNTIME_DIR)
    install(DIRECTORY "${SOUND_ZIPFORMER_RUNTIME_DIR}/" DESTINATION "${OBS_PLUGIN_DESTINATION}/stt-runtime/zipformer"
        FILES_MATCHING PATTERN "libsound-zipformer-*.so" PATTERN "*LICENSE*" PATTERN "*NOTICES*" PATTERN "SHA256SUMS")
endif()

if(SOUND_TRANSLATION_SDK_ROOT)
    install(FILES "${SOUND_TRANSLATION_SDK_ROOT}/lib/libctranslate2.so.4"
                  "${SOUND_TRANSLATION_SDK_ROOT}/lib/libsentencepiece.so.0"
        DESTINATION "${OBS_PLUGIN_DESTINATION}")
    install(DIRECTORY "${SOUND_TRANSLATION_SDK_ROOT}/licenses/"
        DESTINATION "${OBS_DATA_DESTINATION}/licenses/translation"
        FILES_MATCHING PATTERN "*LICENSE*" PATTERN "*COPYRIGHT*" PATTERN "*NOTICE*")
endif()

if(SOUND_HYMT_SDK_ROOT)
    install(DIRECTORY "${SOUND_HYMT_SDK_ROOT}/lib/" DESTINATION "${OBS_DATA_DESTINATION}/translation-hymt"
        FILES_MATCHING PATTERN "liblll-hymt-*.so.0")
    install(FILES "${SOUND_HYMT_SDK_ROOT}/licenses/LLAMA-LICENSE"
        DESTINATION "${OBS_DATA_DESTINATION}/licenses/translation-hymt")
endif()
