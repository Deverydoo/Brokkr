# BrokkrWorker: stable-diffusion.cpp behind a line-based JSON protocol on
# stdin/stdout (see engine/PROTOCOL.md).
#
# stable-diffusion.cpp is a submodule pinned to one commit
# (third_party/stable-diffusion.cpp; the version is in THIRD_PARTY_NOTICES.md).
# It is linked statically, with ggml's static CUDA runtime; cuBLAS comes from
# cublas64_13.dll and cublasLt64_13.dll, copied beside the worker.

set(SD_DIR ${PROJECT_SOURCE_DIR}/third_party/stable-diffusion.cpp)
if(NOT EXISTS ${SD_DIR}/CMakeLists.txt)
    message(FATAL_ERROR "stable-diffusion.cpp is missing: git submodule update --init --recursive")
endif()

# GPU architectures: RTX 20 (75) through RTX 50 (120), real code only.
if(NOT DEFINED CMAKE_CUDA_ARCHITECTURES)
    set(CMAKE_CUDA_ARCHITECTURES "75-real;80-real;86-real;89-real;90-real;120-real" CACHE STRING "CUDA architectures")
endif()

set(SD_CUDA ${BROKKR_CUDA} CACHE BOOL "" FORCE)
set(SD_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(SD_BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(SD_WEBM OFF CACHE BOOL "" FORCE)
set(GGML_STATIC ON CACHE BOOL "" FORCE)
set(GGML_NATIVE OFF CACHE BOOL "" FORCE)      # runs on any x64 CPU with AVX2
set(GGML_AVX2 ON CACHE BOOL "" FORCE)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
add_subdirectory(${SD_DIR} ${CMAKE_BINARY_DIR}/sd EXCLUDE_FROM_ALL)

qt_add_executable(BrokkrWorker
    src/main.cpp
    src/Engine.h
    src/Engine.cpp
    src/Protocol.h
    src/Protocol.cpp
    src/Mp4Writer.h
    src/Mp4Writer.cpp
)
target_link_libraries(BrokkrWorker PRIVATE stable-diffusion Qt6::Core Qt6::Gui)
target_compile_definitions(BrokkrWorker PRIVATE BROKKR_VERSION="${PROJECT_VERSION}")
set_target_properties(BrokkrWorker PROPERTIES WIN32_EXECUTABLE OFF)

if(BROKKR_CUDA)
    find_package(CUDAToolkit REQUIRED)
    foreach(dll cublas64_13.dll cublasLt64_13.dll)
        set(_src "${CUDAToolkit_BIN_DIR}/x64/${dll}")
        if(NOT EXISTS "${_src}")
            set(_src "${CUDAToolkit_BIN_DIR}/${dll}")
        endif()
        add_custom_command(TARGET BrokkrWorker POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different "${_src}" "$<TARGET_FILE_DIR:BrokkrWorker>/${dll}")
    endforeach()
endif()
