cmake_minimum_required(VERSION 3.24)
project(sound_rave_worker LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(BROTENSOR_WITH_CUDA ON CACHE BOOL "" FORCE)
set(BROTENSOR_TESTS OFF CACHE BOOL "")
set(BROTENSOR_INSTALL OFF CACHE BOOL "")
set(FETCHCONTENT_FULLY_DISCONNECTED ON CACHE BOOL "")
foreach(dep BROTENSOR BROSOUNDML BRONZE BRASS)
 if(NOT EXISTS "${RAVE_${dep}_ROOT}/CMakeLists.txt")
  message(FATAL_ERROR "Specify pinned local RAVE_${dep}_ROOT")
 endif()
endforeach()
set(FETCHCONTENT_SOURCE_DIR_BRONZE "${RAVE_BRONZE_ROOT}" CACHE PATH "")
set(FETCHCONTENT_SOURCE_DIR_BRASS "${RAVE_BRASS_ROOT}" CACHE PATH "")
if(NOT TARGET brotensor::brotensor)
 add_subdirectory("${RAVE_BROTENSOR_ROOT}" brotensor-build EXCLUDE_FROM_ALL)
endif()
option(RAVE_STABLE_CUDA "Experimental shape-stable FP32 convolution for context parity" OFF)
if(RAVE_STABLE_CUDA)
 include(stable-cuda.cmake)
 rave_stable_cuda()
endif()
add_executable(sound-rave-worker worker.cpp
 "${RAVE_BROSOUNDML_ROOT}/src/rave.cpp"
 "${RAVE_BROSOUNDML_ROOT}/src/rave_weights.cpp"
 "${RAVE_BROSOUNDML_ROOT}/src/audio.cpp")
if(RAVE_STABLE_CUDA)
 target_compile_definitions(sound-rave-worker PRIVATE RAVE_STABLE_CUDA=1)
endif()
target_include_directories(sound-rave-worker PRIVATE ../../src "${RAVE_BROSOUNDML_ROOT}/include")
find_package(OpenSSL REQUIRED COMPONENTS Crypto)
target_link_libraries(sound-rave-worker PRIVATE brotensor::brotensor OpenSSL::Crypto)

option(RAVE_BUILD_CONTEXT_REFERENCE "Build real CUDA context reference comparison" OFF)
if(RAVE_BUILD_CONTEXT_REFERENCE)
 add_executable(verify-rave-context-reference ../../tests/verify-rave-context-reference.cpp
  "${RAVE_BROSOUNDML_ROOT}/src/rave.cpp"
  "${RAVE_BROSOUNDML_ROOT}/src/rave_weights.cpp"
  "${RAVE_BROSOUNDML_ROOT}/src/audio.cpp")
 target_include_directories(verify-rave-context-reference PRIVATE ../../src "${RAVE_BROSOUNDML_ROOT}/include")
 target_link_libraries(verify-rave-context-reference PRIVATE brotensor::brotensor OpenSSL::Crypto)
 add_executable(diagnose-rave-context ../../tests/diagnose-rave-context.cpp
  "${RAVE_BROSOUNDML_ROOT}/src/rave.cpp"
  "${RAVE_BROSOUNDML_ROOT}/src/rave_weights.cpp"
  "${RAVE_BROSOUNDML_ROOT}/src/audio.cpp")
 target_include_directories(diagnose-rave-context PRIVATE "${RAVE_BROSOUNDML_ROOT}/include")
 target_link_libraries(diagnose-rave-context PRIVATE brotensor::brotensor)
endif()
