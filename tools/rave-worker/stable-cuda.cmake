# Opt-in, pinned single-translation-unit variation for shape-stable FP32
# convolution. Do not modify the upstream checkout or the ordinary worker.
function(rave_stable_cuda)
    if(NOT TARGET brotensor_cuda)
        message(FATAL_ERROR "RAVE stable CUDA requires a source-built brotensor_cuda target")
    endif()
    get_target_property(backend_root brotensor_cuda SOURCE_DIR)
    set(relative src/cuda/conv2d_igemm_f32.cpp)
    set(original "${backend_root}/${relative}")
    file(SHA256 "${original}" digest)
    if(NOT digest STREQUAL "95e2b21ef84ed767e2717bfc7143258aefbdfd08c22d999c2392ba31f72dc2d7")
        message(FATAL_ERROR "RAVE stable CUDA patch requires the pinned BroTensor convolution source")
    endif()
    file(READ "${original}" source)
    # A single accumulation partition does not depend on the output shape.
    # Keep FP32, including on newer GPUs: do not choose the shape-dependent
    # mixed-precision MMA path. Only RTX 2070 SUPER is qualified here.
    string(REPLACE "if (gx * gy < slots && n_out < 65535LL * 32 * 256)"
                   "if (false && gx * gy < slots && n_out < 65535LL * 32 * 256)"
                   source "${source}")
    string(REPLACE "if (idx32 && launch_igemm_mma(X, Wt, bias, Y,"
                   "if (false && idx32 && launch_igemm_mma(X, Wt, bias, Y,"
                   source "${source}")
    set(generated "${CMAKE_CURRENT_BINARY_DIR}/stable-cuda/conv2d_igemm_f32.cpp")
    file(CONFIGURE OUTPUT "${generated}" CONTENT "${source}" @ONLY)
    get_target_property(sources brotensor_cuda SOURCES)
    list(FIND sources "${relative}" index)
    if(index EQUAL -1)
        message(FATAL_ERROR "RAVE stable CUDA: expected original source is absent")
    endif()
    list(REMOVE_AT sources ${index})
    list(INSERT sources ${index} "${generated}")
    set_property(TARGET brotensor_cuda PROPERTY SOURCES "${sources}")
    set_source_files_properties("${generated}" TARGET_DIRECTORY brotensor_cuda
        PROPERTIES INCLUDE_DIRECTORIES "${backend_root}/src/cuda")
    message(STATUS "RAVE: isolated pinned shape-stable FP32 convolution")
endfunction()
