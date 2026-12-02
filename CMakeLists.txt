cmake_minimum_required(VERSION 3.24)
project(Brokkr VERSION 0.2.0 LANGUAGES C CXX)

# Brokkr: local image (and soon video) generation on your own GPU.
#
#   cmake -B build -G "Visual Studio 17 2022" -A x64 -T cuda=13.2 -DCMAKE_PREFIX_PATH=<Qt>/msvc2022_64
#   cmake --build build --config Release
#
# Everything lands in build/bin/Release. Two programs:
#   Brokkr.exe        the app (Qt Quick); never touches the GPU itself
#   BrokkrWorker.exe  the engine (stable-diffusion.cpp on CUDA), started by the
#                     app; a crash or a stuck GPU can't take the app down, and
#                     ending it frees every byte of VRAM.

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)

if(MSVC)
    add_compile_options($<$<COMPILE_LANGUAGE:C,CXX>:/utf-8>)
endif()

option(BROKKR_CUDA "Build the engine with CUDA (NVIDIA RTX 20 series and newer)" ON)
option(BROKKR_ENGINE "Build BrokkrWorker (the engine). OFF: app and tests only (CI)" ON)

find_package(Qt6 6.8 REQUIRED COMPONENTS Core Gui Quick QuickControls2 Network Test)
qt_standard_project_setup(REQUIRES 6.8)

if(BROKKR_ENGINE)
    add_subdirectory(engine)
endif()
add_subdirectory(app)

enable_testing()
add_subdirectory(tests)
