#include "obs-streamlink.h"
#include <Windows.h>
#include "delayimp.h"

#include <filesystem>
#include <string_view>
#include <system_error>

FARPROC WINAPI obs_streamlink_delay_load(unsigned dliNotify, PDelayLoadInfo pdli);
ExternC const PfnDliHook __pfnDliNotifyHook2 = obs_streamlink_delay_load;

namespace {
// Load a delay-loaded DLL from the plugin data directory while also searching
// that directory for its dependencies (e.g. python312.dll needs the
// vcruntime140 DLLs shipped next to it). The bundled FFmpeg DLLs are regular
// imports and live next to obs-streamlink.dll, which OBS loads with
// LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR.
FARPROC LoadFromDirectory(const std::filesystem::path& path)
{
    constexpr DWORD flags = LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS;
    return reinterpret_cast<FARPROC>(LoadLibraryExW(path.wstring().c_str(), nullptr, flags));
}
}

FARPROC WINAPI obs_streamlink_delay_load(unsigned dliNotify, PDelayLoadInfo pdli)
{
    if (dliNotify == dliNotePreLoadLibrary && pdli && pdli->szDll)
    {
        std::error_code ec;
        const std::filesystem::path pathPython =
            obs_streamlink_data_path / std::filesystem::path(obs_streamlink_python_ver) / pdli->szDll;
        if (std::filesystem::exists(pathPython, ec) && !ec)
            return LoadFromDirectory(pathPython);
    }

    return 0;
}
