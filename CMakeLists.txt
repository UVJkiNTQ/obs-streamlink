cmake_minimum_required(VERSION 3.20)
set(CMAKE_CXX_STANDARD 20)
project(obs-streamlink)

set(CMAKE_MODULE_PATH "${PROJECT_SOURCE_DIR}")

find_package(FFmpeg REQUIRED
    COMPONENTS avcodec avfilter avdevice avutil swscale avformat swresample)
# Streamlink 8.x requires Python >= 3.10. Keep this in sync with
# obs_streamlink_python_ver in obs-streamlink.h and the bundled runtime
# directory (data/Python312).
find_package(Python3 3.12 EXACT REQUIRED COMPONENTS Interpreter Development)
find_library(Python3Gen NAME "python312.lib" PATHS "${Python3_LIBRARY_DIRS}" NO_DEFAULT_PATH)
#find_library(Python3Gen_Debug NAME "python312_d.lib" PATHS "${Python3_LIBRARY_DIRS}" NO_DEFAULT_PATH)
if(NOT Python3Gen)
    # Some CMake/Python layouts only expose the import library through
    # Python3_LIBRARIES instead of Python3_LIBRARY_DIRS.
    set(Python3Gen "${Python3_LIBRARIES}")
endif()

set(CMAKE_INCLUDE_CURRENT_DIR ON)

add_library(obs-streamlink SHARED
    obs-streamlink.cpp
    streamlink-delayload.cpp
    streamlink-source.cpp
    media-playback/decode.cpp
    media-playback/media.cpp
    python-streamlink.cpp
)
target_include_directories(obs-streamlink PRIVATE
    "${FFMPEG_INCLUDE_DIRS}"
    "${LIBOBS_INCLUDE_DIR}"
    "${W32_PTHREADS_INCLUDE_DIR}"
    "${Python3_INCLUDE_DIRS}"
    "deps/"
)

target_compile_options(obs-streamlink PUBLIC "/utf-8")
target_link_options(obs-streamlink PUBLIC
        "/NODEFAULTLIB:python312_d.lib"
        "/NODEFAULTLIB:python3_d.lib"
        "/NODEFAULTLIB:python312.lib"
        "/NODEFAULTLIB:python3.lib"

        "/DELAYLOAD:python312.dll"
)

target_link_libraries(obs-streamlink PRIVATE
    "${LIBOBS_LIB}"
    "${W32_PTHREADS_LIB}"
    "${FFMPEG_LIBRARIES}"
    "${Python3Gen}"
    delayimp)

if(DEFINED OBS_RUNDIR AND DEFINED OBS_ARCH_NAME)
    add_custom_command(TARGET obs-streamlink POST_BUILD
            # Copy to obs-studio dev environment for immediate testing
            COMMAND powershell -Command "if ($<CONFIG:Debug> -eq 1 ) { robocopy ${PROJECT_SOURCE_DIR}/out/build/x64-Debug ${OBS_RUNDIR}/obs-plugins/64bit ${OBS_ARCH_NAME}; robocopy ${PROJECT_SOURCE_DIR}/data ${OBS_RUNDIR}/data/obs-plugins/obs-streamlink /E;}"
    )
endif()