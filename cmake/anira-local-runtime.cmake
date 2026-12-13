# Exact runtime payload from the SHA-verified 3.0.0-alpha.3 Linux x86_64 shared archive.
# The archive contains no redistribution notices. Explicit local use only.
set(_anira_files
    "libanira.so.0|4abd87b28393c9b2bbee9e9a67937a96d571aa133c856473f90dea3ce6041ab7"
    "libonnxruntime.so.1|5bd5bedf736fc501692435d0ec4f6e8b2bdf48cd30af8e6d00d61b3ddc9a7ab8"
    "libLiteRt.so|59ba5b9a33a8bb20c7a65686475c5853ca8223ed73e1823f3c515fb04930d5ac"
    "libtorch.so|59a95807d56ca89993351a173839f160ca9c2c6ec6f6b89a5e691d8f1392d3ff"
    "libtorch_cpu.so|fd998e89b4719ece5513795c980b24fb6dc8e49a15024091288b00907fefa3d9"
    "libc10.so|d1b4e132f4c4661d4c0a4912c7446487a87bc9b2f1cdf13d5b8a90edc365d206"
    "libgomp.so.1|78511033caddec6ccae8f4d62b94d56135f377c4cee33120e6d7df2ef499f69f"
    "libshm.so|0f76baa6cdae9a2834ae087697a8689e93d60cd588855a2f30eb68974754d831")
set(SOUND_ANIRA_LOCAL_LIBRARIES "")
foreach(entry IN LISTS _anira_files)
    string(REPLACE "|" ";" pair "${entry}")
    list(GET pair 0 filename)
    list(GET pair 1 expected)
    set(path "${SOUND_ANIRA_ROOT}/lib/${filename}")
    if(NOT EXISTS "${path}")
        message(FATAL_ERROR "Missing qualified Anira runtime: ${filename}")
    endif()
    file(SHA256 "${path}" actual)
    if(NOT actual STREQUAL expected)
        message(FATAL_ERROR "Anira runtime checksum mismatch: ${filename}")
    endif()
    list(APPEND SOUND_ANIRA_LOCAL_LIBRARIES "${path}")
endforeach()
