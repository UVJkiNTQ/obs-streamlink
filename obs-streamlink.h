#pragma once

#include <filesystem>

/*
 * Version of the embedded Python runtime bundled in the plugin data
 * directory. Streamlink 8.x requires Python >= 3.10, so the runtime was
 * bumped from the old Python 3.8 (Python38) bundle.
 */
constexpr std::string_view obs_streamlink_python_ver { "Python312" };
extern std::filesystem::path obs_streamlink_data_path;
