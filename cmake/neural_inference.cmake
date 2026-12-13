# Explicit developer SDK; do not load Anira or its engines into OBS.
set(SOUND_ANIRA_ROOT "" CACHE PATH "Qualified Anira 3.x Linux shared SDK")
if(NOT EXISTS "${SOUND_ANIRA_ROOT}/include/anira/anira.hpp" OR NOT EXISTS "${SOUND_ANIRA_ROOT}/lib/libanira.so")
    message(FATAL_ERROR "Select the local qualified Anira SDK (SOUND_ANIRA_ROOT)")
endif()
add_executable(sound-anira-worker tools/anira-worker/main.cpp)
target_include_directories(sound-anira-worker PRIVATE src "${SOUND_ANIRA_ROOT}/include")
target_compile_features(sound-anira-worker PRIVATE cxx_std_20)
target_link_libraries(sound-anira-worker PRIVATE "${SOUND_ANIRA_ROOT}/lib/libanira.so" pthread)
set_target_properties(sound-anira-worker PROPERTIES BUILD_RPATH "${SOUND_ANIRA_ROOT}/lib" INSTALL_RPATH "$ORIGIN")
option(SOUND_ANIRA_LOCAL_STAGE "Stage pinned Anira worker/runtime for local use only (not redistribution)" OFF)
if(SOUND_ANIRA_LOCAL_STAGE)
    include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/anira-local-runtime.cmake")
endif()
# Developer build only until upstream runtime distribution notices and all
# dependent libraries are staged and verified. No implicit SDK downloads.
message(STATUS "Anira: local developer runtime, not a redistributable bundle")

include(CTest)
if(BUILD_TESTING)
    add_executable(verify-anira-clock tests/verify-anira-clock.cpp)
    target_include_directories(verify-anira-clock PRIVATE src)
    add_test(NAME sound-anira-clock COMMAND verify-anira-clock)
endif()
if(BUILD_TESTING AND LibOBS_LIBRARY)
    add_executable(verify-anira-obs tests/verify-anira-obs.cpp)
    target_include_directories(verify-anira-obs PRIVATE ${LibOBS_INCLUDE_DIR})
    target_link_libraries(verify-anira-obs PRIVATE ${LibOBS_LIBRARY} pthread)
    set(SOUND_ANIRA_TEST_MODELS "" CACHE PATH "Directory of trusted planar NNComp ONNX manifests")
    set(SOUND_ANIRA_TEST_TORCH_MODELS "" CACHE PATH "Directory of trusted planar NNComp TorchScript manifests")
    find_program(SOUND_ANIRA_XVFB xvfb-run)
    if(SOUND_ANIRA_TEST_MODELS AND SOUND_ANIRA_XVFB)
        foreach(kind rnn gru lstm)
            add_test(NAME sound-anira-${kind}-obs COMMAND "${SOUND_ANIRA_XVFB}" -a
                "$<TARGET_FILE:verify-anira-obs>" "$<TARGET_FILE:live-latent-lab-sound>"
                "${CMAKE_CURRENT_SOURCE_DIR}/data" "${SOUND_ANIRA_TEST_MODELS}/${kind}-8-1.model.json"
                "$<TARGET_FILE:sound-anira-worker>")
            set_tests_properties(sound-anira-${kind}-obs PROPERTIES TIMEOUT 55)
        endforeach()
    endif()
endif()

if(BUILD_TESTING AND TARGET verify-anira-obs AND SOUND_ANIRA_TEST_TORCH_MODELS AND SOUND_ANIRA_XVFB)
    foreach(kind rnn gru lstm)
        add_test(NAME sound-anira-torch-${kind}-obs COMMAND "${SOUND_ANIRA_XVFB}" -a
            "$<TARGET_FILE:verify-anira-obs>" "$<TARGET_FILE:live-latent-lab-sound>"
            "${CMAKE_CURRENT_SOURCE_DIR}/data" "${SOUND_ANIRA_TEST_TORCH_MODELS}/${kind}-8-1.model.json"
            "$<TARGET_FILE:sound-anira-worker>")
        set_tests_properties(sound-anira-torch-${kind}-obs PROPERTIES TIMEOUT 55)
    endforeach()
endif()

if(BUILD_TESTING AND SOUND_ANIRA_TEST_MODELS)
    find_package(Python3 QUIET COMPONENTS Interpreter)
    if(Python3_Interpreter_FOUND)
        add_test(NAME sound-anira-provider-rejection COMMAND "${Python3_EXECUTABLE}"
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/verify-anira-provider.py"
            "$<TARGET_FILE:sound-anira-worker>"
            "${SOUND_ANIRA_TEST_MODELS}/gru-8-1.model.json")
        set_tests_properties(sound-anira-provider-rejection PROPERTIES TIMEOUT 20)
    endif()
endif()
