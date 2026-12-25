#include "obs-streamlink.h"
#include <obs-module.h>

#include <filesystem>
#include <system_error>
#include <Windows.h>

#include "python-streamlink.h"

OBS_DECLARE_MODULE()
OBS_MODULE_USE_DEFAULT_LOCALE("obs-streamlink", "en-US")
MODULE_EXPORT const char *obs_module_description(void)
{
	return "Streamlink Source";
}

extern "C" obs_source_info streamlink_source_info;
std::filesystem::path obs_streamlink_data_path;

bool obs_module_load(void)
{
	const char *data_path = obs_get_module_data_path(obs_current_module());
	if (!data_path)
	{
		blog(LOG_ERROR, "[Streamlink Source] Failed to initialize streamlink source: module data path is null.");
		return false;
	}
	obs_streamlink_data_path = data_path;
	const std::string python_dir(obs_streamlink_python_ver);
	std::error_code ec;
	if (!std::filesystem::exists(obs_streamlink_data_path / std::filesystem::path(obs_streamlink_python_ver), ec) || ec)
	{
		blog(LOG_ERROR, "[Streamlink Source] Failed to initialize streamlink source!! %s not found in plugin data path.", python_dir.c_str());
		return false;
	}

	streamlink::Initialize();
	if (!streamlink::loaded)
	{
		// Without a working interpreter + streamlink module every source
		// would fail to create (or crash taking the GIL), so don't register.
		blog(LOG_ERROR, "[Streamlink Source] Failed to initialize streamlink source!! See the errors above.");
		return false;
	}
	obs_register_source(&streamlink_source_info);
	return true;
}

