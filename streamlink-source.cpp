// ReSharper disable CppParameterMayBeConstPtrOrRef
// ReSharper disable CppClangTidyClangDiagnosticGnuZeroVariadicMacroArguments

#include <obs-module.h>
#include <util/platform.h>
#include <util/dstr.h>
#include <nlohmann/json.hpp>

#include <atomic>
#include <cmath>
#include <cstring>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "python-streamlink.h"
#include "media-playback/media.h"

using namespace streamlinkish_mp;

#define FF_LOG(level, format, ...) \
	blog(level, "[Streamlink Source]: " format, ##__VA_ARGS__)
#define FF_LOG_S(source, level, format, ...)        \
	blog(level, "[Streamlink Source '%s']: " format, \
	     obs_source_get_name(source), ##__VA_ARGS__)
#define FF_BLOG(level, format, ...) \
	FF_LOG_S(s->source, level, format, ##__VA_ARGS__)

const char* URL = "url";
const char* DEFINITIONS = "definitions";
const char* REFRESH_DEFINITIONS = "refresh_definitions";
const char* HW_DECODE = "hw_decode";
const char* IS_ADVANCED_SETTINGS_SHOW = "is_advanced_settings_show";
const char* ADVANCED_SETTINGS = "advanced_settings";
const char* STREAMLINK_OPTIONS = "streamlink_options";
const char* HTTP_PROXY = "http_proxy";
const char* HTTPS_PROXY = "https_proxy";
const char* RING_BUFFER_SIZE = "ringbuffer_size";
const char* HLS_LIVE_EDGE = "hls_live_edge";
const char* HLS_SEGMENT_THREADS = "hls_segment_threads";
const char* STREAMLINK_CUSTOM_OPTIONS = "streamlink_custom_options";
const char* FFMPEG_CUSTOM_OPTIONS = "ffmpeg_custom_options";
const char* STREAMLINK_CUSTOM_OPTIONS_TOOLTIP = "streamlink_custom_options_tooltip";
const char* FFMPEG_CUSTOM_OPTIONS_TOOLTIP = "ffmpeg_custom_options_tooltip";

struct streamlink_source {
	std::mutex media_mutex;
	std::mutex stream_mutex;

	mp_media_t media{};
	bool media_valid{};
	std::atomic<bool> destroy_media{false};

	obs_source_t *source{};
	obs_hotkey_id hotkey{};

	std::string live_room_url;
	std::string pending_url;
	std::string definitions = "best";
	std::vector<std::string> available_definitions;

	char* ffmpeg_options{};
	bool is_hw_decoding{};

	std::shared_ptr<streamlink::Stream> stream;
	std::unique_ptr<streamlink::Session> streamlink_session;
};
using streamlink_source_t = struct streamlink_source;

static void set_streamlink_custom_options(const char* custom_options_s, streamlink_source_t* s)
{
	if (!custom_options_s || strlen(custom_options_s) == 0)
		return;
	using namespace nlohmann;
	auto* session = s->streamlink_session.get();
	if (!session)
		return;
	try
	{
		auto custom_options = json::parse(custom_options_s);
		if (!custom_options.is_object())
			return FF_BLOG(LOG_WARNING, "Failed to set streamlink custom options, given json is not an object.");
		for (auto& [key, value] : custom_options.items())
		{
			if (key.empty())
				continue;
			if (value.is_boolean())
				session->SetOptionBool(key, value.get<bool>());
			else if (value.is_number_integer())
				session->SetOptionInt(key, value.get<long long>());
			else if (value.is_number())
				session->SetOptionDouble(key, value.get<double>());
			else if (value.is_string())
				session->SetOptionString(key, value.get<std::string>());
			else
				FF_BLOG(LOG_WARNING, "Failed to set streamlink custom options %s, value type not recognized.", key.c_str());
		}
	}
	catch (json::exception& ex)
	{
		FF_BLOG(LOG_WARNING, "Failed to set streamlink custom options, bad JSON string: %s", ex.what());
	}
}

static bool update_streamlink_session_locked(streamlink_source_t* s, obs_data_t* settings)
{
	const char* http_proxy_s = obs_data_get_string(settings, HTTP_PROXY);
	const char* https_proxy_s = obs_data_get_string(settings, HTTPS_PROXY);
	const long long ringbuffer_size = obs_data_get_int(settings, RING_BUFFER_SIZE);
	const long long hls_live_edge = obs_data_get_int(settings, HLS_LIVE_EDGE);
	const long long hls_segment_threads = obs_data_get_int(settings, HLS_SEGMENT_THREADS);
	const char* custom_options_s = obs_data_get_string(settings, STREAMLINK_CUSTOM_OPTIONS);

	streamlink::ThreadGIL state;
	try {
		s->streamlink_session.reset();
		auto session = std::make_unique<streamlink::Session>();

		if (http_proxy_s && strlen(http_proxy_s) > 1)
			session->SetOptionString("http-proxy", http_proxy_s);
		if (https_proxy_s && strlen(https_proxy_s) > 1)
			session->SetOptionString("https-proxy", https_proxy_s);
		if (ringbuffer_size > 0)
			session->SetOptionInt("ringbuffer-size", ringbuffer_size * 1024 * 1024);
		session->SetOptionInt("hls-live-edge", hls_live_edge);
		session->SetOptionInt("hls-segment-threads", hls_segment_threads);
		session->SetOptionDouble("http-timeout", 5.0);
		session->SetOptionString("ffmpeg-ffmpeg", "DISABLED");

		s->streamlink_session = std::move(session);
		set_streamlink_custom_options(custom_options_s, s);
		return true;
	}
	catch (std::exception & ex) {
		s->streamlink_session.reset();
		FF_BLOG(LOG_WARNING, "Error initializing streamlink session: %s", ex.what());
		return false;
	}
}

static void streamlink_source_defaults(obs_data_t *settings)
{
	obs_data_set_default_string(settings, DEFINITIONS, "best");
	obs_data_set_default_int(settings, RING_BUFFER_SIZE, 16);
	obs_data_set_default_int(settings, HLS_LIVE_EDGE, 8);
	obs_data_set_default_int(settings, HLS_SEGMENT_THREADS, 3);
	obs_data_set_default_string(settings, STREAMLINK_CUSTOM_OPTIONS, "{}");
}

static bool refresh_definitions(obs_properties_t* props, obs_property_t* prop, void* data)
{
	UNUSED_PARAMETER(prop);
	auto* s = static_cast<streamlink_source_t*>(data);

	obs_data_t* settings = obs_source_get_settings(s->source);
	const char* raw_url = obs_data_get_string(settings, URL);
	const std::string url = raw_url ? raw_url : "";

	std::lock_guard<std::mutex> lock(s->media_mutex);
	const std::string fetch_url = !s->pending_url.empty() ? s->pending_url : url;
	const bool session_ok = update_streamlink_session_locked(s, settings);
	obs_data_release(settings);
	if (!session_ok || !s->streamlink_session)
		return false;

	streamlink::ThreadGIL state;
	try {
		// Fetch first so a failure keeps the current list intact.
		auto streams = s->streamlink_session->GetStreamsFromUrl(fetch_url);
		obs_property_t* list = obs_properties_get(props, DEFINITIONS);
		obs_property_list_clear(list);
		s->available_definitions.clear();
		for (auto& stream : streams) {
			const char* definition = stream.first.c_str();
			obs_property_list_add_string(list, definition, definition);
			s->available_definitions.push_back(stream.first);
		}
		return true;
	}
	catch (std::exception & ex) {
		FF_BLOG(LOG_WARNING, "Error fetching stream definitions for URL %s: %s", fetch_url.c_str(), ex.what());
		return false;
	}
}

static obs_properties_t *streamlink_source_getproperties(void *data)
{
	// ReSharper disable CppAssignedValueIsNeverUsed
	// ReSharper disable CppJoinDeclarationAndAssignment
	auto* s = static_cast<streamlink_source_t*>(data);
	obs_properties_t *props = obs_properties_create();
	obs_properties_set_flags(props, OBS_PROPERTIES_DEFER_UPDATE);
	obs_property_t* prop;
	{
		std::lock_guard<std::mutex> lock(s->media_mutex);
		s->pending_url = s->live_room_url;
	}
	prop = obs_properties_add_text(props, URL, obs_module_text(URL), OBS_TEXT_DEFAULT);
	obs_property_set_modified_callback2(prop, [](void* priv, obs_properties_t*, obs_property_t*, obs_data_t* data) -> bool {
		auto* s = static_cast<streamlink_source_t*>(priv);
		const char* draft_url = obs_data_get_string(data, URL);
		std::lock_guard<std::mutex> lock(s->media_mutex);
		s->pending_url = draft_url ? draft_url : "";
		return false;
	}, s);
	prop = obs_properties_add_list(props, DEFINITIONS, obs_module_text(DEFINITIONS), OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_STRING);
	obs_property_set_modified_callback2(prop, [](void* priv, obs_properties_t*, obs_property_t* prop, obs_data_t* data) -> bool {
		auto* s = static_cast<streamlink_source_t*>(priv);
		const char* propName = obs_property_name(prop);
		if (!propName || strcmp(propName, DEFINITIONS) != 0)
			return false;
		const char* def = obs_data_get_string(data, DEFINITIONS);
		if (def && *def) {
			std::lock_guard<std::mutex> lock(s->media_mutex);
			s->definitions = def;
		}
		return false;
	}, s);
	{
		std::lock_guard<std::mutex> lock(s->media_mutex);
		bool has_current_def = false;
		for (const auto& def : s->available_definitions) {
			obs_property_list_add_string(prop, def.c_str(), def.c_str());
			if (def == s->definitions)
				has_current_def = true;
		}
		// The list is only filled by "refresh"; keep the saved choice
		// selectable so the combo box isn't empty after restarting OBS.
		if (!has_current_def && !s->definitions.empty())
			obs_property_list_add_string(prop, s->definitions.c_str(), s->definitions.c_str());
	}
	prop = obs_properties_add_button2(props, REFRESH_DEFINITIONS, obs_module_text(REFRESH_DEFINITIONS), refresh_definitions, s);
#ifndef __APPLE__
	obs_properties_add_bool(props, HW_DECODE,
				obs_module_text(HW_DECODE));
#endif
	obs_property_t* is_advanced_settings_show = obs_properties_add_bool(props, IS_ADVANCED_SETTINGS_SHOW, obs_module_text(IS_ADVANCED_SETTINGS_SHOW));
	obs_property_set_modified_callback(is_advanced_settings_show, [](obs_properties_t* props, obs_property_t* prop, obs_data_t* settings) -> bool {
		UNUSED_PARAMETER(prop);
		bool show = obs_data_get_bool(settings, IS_ADVANCED_SETTINGS_SHOW);
		obs_property_t* advanced_settings = obs_properties_get(props, ADVANCED_SETTINGS);
		obs_property_set_visible(advanced_settings, show);
		return true;
	});
	obs_properties_t* advanced_settings = obs_properties_create();
	prop = obs_properties_add_text(advanced_settings, HTTP_PROXY, obs_module_text(HTTP_PROXY), OBS_TEXT_DEFAULT);
	prop = obs_properties_add_text(advanced_settings, HTTPS_PROXY, obs_module_text(HTTPS_PROXY), OBS_TEXT_DEFAULT);
	prop = obs_properties_add_int(advanced_settings, RING_BUFFER_SIZE, obs_module_text(RING_BUFFER_SIZE), 0, 256, 1);
	prop = obs_properties_add_int(advanced_settings, HLS_LIVE_EDGE, obs_module_text(HLS_LIVE_EDGE), 1, 20, 1);
	prop = obs_properties_add_int(advanced_settings, HLS_SEGMENT_THREADS, obs_module_text(HLS_SEGMENT_THREADS), 1, 10, 1);

	prop = obs_properties_add_text(advanced_settings, STREAMLINK_CUSTOM_OPTIONS, obs_module_text(STREAMLINK_CUSTOM_OPTIONS), OBS_TEXT_MULTILINE);
	obs_property_set_long_description(prop, obs_module_text(STREAMLINK_CUSTOM_OPTIONS_TOOLTIP));

	// Removed since this is rather impractical, this only applies to "input" parameters of the "playback" FFmpeg.
	// Therefore it can't affect the "demux-remuxing" FFmpeg used by the Streamlink. Only the decoding and playback one.
	// Filters placed here is useless.
	// Introducing this options will only cause confusion.
	//prop = obs_properties_add_text(advanced_settings, FFMPEG_CUSTOM_OPTIONS, obs_module_text(FFMPEG_CUSTOM_OPTIONS), OBS_TEXT_MULTILINE);
	//obs_property_set_long_description(prop, obs_module_text(FFMPEG_CUSTOM_OPTIONS_TOOLTIP));

	obs_properties_add_group(props, ADVANCED_SETTINGS, obs_module_text(ADVANCED_SETTINGS), OBS_GROUP_NORMAL, advanced_settings);

	return props;
	// ReSharper restore CppAssignedValueIsNeverUsed
	// ReSharper restore CppJoinDeclarationAndAssignment
}

static void get_frame(void *opaque, struct obs_source_frame *f)
{
	auto *s = static_cast<streamlink_source_t*>(opaque);
	obs_source_output_video(s->source, f);
}

static void preload_frame(void *opaque, struct obs_source_frame *f)
{
	auto *s = static_cast<streamlink_source_t*>(opaque);
	obs_source_preload_video(s->source, f);
}

static void seek_frame(void* opaque, struct obs_source_frame* f)
{
	auto* s = static_cast<streamlink_source_t*>(opaque);
	obs_source_set_video_frame(s->source, f);
}

static void get_audio(void *opaque, struct obs_source_audio *a)
{
	auto* s = static_cast<streamlink_source_t*>(opaque);
	obs_source_output_audio(s->source, a);
}

static void media_stopped(void *opaque)
{
	auto* s = static_cast<streamlink_source_t*>(opaque);
	obs_source_output_video(s->source, NULL);
	s->destroy_media.store(true, std::memory_order_release);
}

static int read_packet(void* opaque, uint8_t* buf, int buf_size)
{
	auto* c = static_cast<streamlink_source_t*>(opaque);
	std::shared_ptr<streamlink::Stream> stream;
	std::string url;
	{
		std::lock_guard<std::mutex> lock(c->stream_mutex);
		stream = c->stream;
		url = c->live_room_url;
	}
	if (!stream)
		return AVERROR_EOF;

	streamlink::ThreadGIL state;
	try {
		return stream->Read(buf, buf_size);
	}
	catch (const streamlink::stream_ended&) {
		return AVERROR_EOF;
	}
	catch (std::exception & ex) {
		FF_LOG(LOG_WARNING, "Failed read from video stream for livestream %s! %s", url.c_str(), ex.what());
		return AVERROR_EOF;
	}
}

static void streamlink_close_stream(streamlink_source_t* c)
{
	std::shared_ptr<streamlink::Stream> stream;
	{
		std::lock_guard<std::mutex> lock(c->stream_mutex);
		stream = std::move(c->stream);
	}
	if (!stream)
		return;

	streamlink::ThreadGIL state;
	try {
		stream->Close();
	}
	catch (std::exception & ex) {
		FF_LOG(LOG_WARNING, "Error closing streamlink stream: %s", ex.what());
	}
}

static void streamlink_stop_media_locked(streamlink_source_t* s)
{
	// Close the Python stream first so any blocking read_packet() call unblocks
	// immediately, while read_packet() retains its own shared_ptr reference
	// until it returns. Then join mp_media_thread via mp_media_free().
	streamlink_close_stream(s);
	if (s->media_valid) {
		mp_media_free(&s->media);
		s->media_valid = false;
	}
	s->destroy_media.store(false, std::memory_order_release);
}

static int streamlink_open_locked(streamlink_source_t* c)
{
	if (!c->streamlink_session) {
		FF_LOG(LOG_WARNING, "Cannot open stream for URL %s: Streamlink session is not initialized", c->live_room_url.c_str());
		return -1;
	}

	streamlink_close_stream(c);

	streamlink::ThreadGIL state;
	try {
		auto streams = c->streamlink_session->GetStreamsFromUrl(c->live_room_url);
		auto pref = streams.find(c->definitions);
		if (pref == streams.end())
			pref = streams.find("best");
		if (pref == streams.end())
			pref = streams.begin();
		if (pref == streams.end()) {
			FF_LOG(LOG_WARNING, "No streams found for live url %s", c->live_room_url.c_str());
			return -1;
		}
		FF_LOG(LOG_INFO, "Selected stream definition '%s'", pref->first.c_str());
		std::shared_ptr<streamlink::Stream> opened(pref->second.Open());
		{
			std::lock_guard<std::mutex> lock(c->stream_mutex);
			c->stream = std::move(opened);
		}
	}
	catch (std::exception & ex) {
		FF_LOG(LOG_WARNING, "Failed to open streamlink stream for URL %s! %s", c->live_room_url.c_str(), ex.what());
		return -1;
	}
	return 0;
}

static void streamlink_source_open_locked(streamlink_source_t *s)
{
	if (!s->live_room_url.empty()) {
		mp_media_info info = {
			s,
			get_frame,
			preload_frame,
			seek_frame,
			get_audio,
			media_stopped,
			read_packet,
			s->live_room_url.c_str(),
			nullptr,
			s->ffmpeg_options,
			0,
			100,
			VIDEO_RANGE_DEFAULT,
			false,
			s->is_hw_decoding,
			false,
			false
		};
		if (streamlink_open_locked(s) == 0) {
			s->media_valid = mp_media_init(&s->media, &info);
			if (!s->media_valid)
				streamlink_close_stream(s);
		} else {
			s->media_valid = false; // streamlink FAILED
		}
	}
}

static void streamlink_source_start_locked(streamlink_source_t *s)
{
	if (!s->media_valid)
		streamlink_source_open_locked(s);

	if (s->media_valid) {
		mp_media_play(&s->media, false, false);
	}
}

static void streamlink_source_tick(void *data, float seconds)
{
	UNUSED_PARAMETER(seconds);

	auto* s = static_cast<streamlink_source_t*>(data);
	if (s->destroy_media.exchange(false, std::memory_order_acq_rel)) {
		std::lock_guard<std::mutex> lock(s->media_mutex);
		streamlink_stop_media_locked(s);
	}
}

static void streamlink_source_update(void *data, obs_data_t *settings)
{
	auto* s = static_cast<streamlink_source_t*>(data);
	std::lock_guard<std::mutex> lock(s->media_mutex);

	update_streamlink_session_locked(s, settings);

	const char* live_room_url = obs_data_get_string(settings, URL);
	const char* definitions = obs_data_get_string(settings, DEFINITIONS);
	{
		std::lock_guard<std::mutex> stream_lock(s->stream_mutex);
		s->live_room_url = live_room_url ? live_room_url : "";
	}
	s->definitions = (definitions && *definitions) ? definitions : "best";
	s->is_hw_decoding = obs_data_get_bool(settings, HW_DECODE);

	streamlink_stop_media_locked(s);

	if (obs_source_showing(s->source))
		streamlink_source_start_locked(s);
}

static const char *streamlink_source_getname(void *unused)
{
	UNUSED_PARAMETER(unused);
	return obs_module_text("StreamlinkSource");
}

static void streamlink_source_restart(void* data);

static void restart_hotkey(void *data, obs_hotkey_id id, obs_hotkey_t *hotkey,
			   bool pressed)
{
	UNUSED_PARAMETER(id);
	UNUSED_PARAMETER(hotkey);

	if (!pressed)
		return;

	auto* s = static_cast<streamlink_source_t*>(data);
	if (obs_source_showing(s->source))
		streamlink_source_restart(s);
}

static void restart_proc(void *data, calldata_t *cd)
{
	restart_hotkey(data, 0, NULL, true);
	UNUSED_PARAMETER(cd);
}

static void get_duration(void *data, calldata_t *cd)
{
	auto* s = static_cast<streamlink_source_t*>(data);
	int64_t dur = 0;
	{
		std::lock_guard<std::mutex> lock(s->media_mutex);
		if (s->media_valid && s->media.fmt &&
		    s->media.fmt->duration != AV_NOPTS_VALUE)
			dur = s->media.fmt->duration;
	}

	calldata_set_int(cd, "duration", dur * 1000);
}

static void get_nb_frames(void *data, calldata_t *cd)
{
	auto* s = static_cast<streamlink_source_t*>(data);
	int64_t frames = 0;

	std::lock_guard<std::mutex> lock(s->media_mutex);
	if (!s->media_valid || !s->media.fmt) {
		calldata_set_int(cd, "num_frames", frames);
		return;
	}

	int video_stream_index = av_find_best_stream(
		s->media.fmt, AVMEDIA_TYPE_VIDEO, -1, -1, NULL, 0);

	if (video_stream_index < 0) {
		FF_BLOG(LOG_WARNING, "Getting number of frames failed: No "
				     "video stream in media file!");
		calldata_set_int(cd, "num_frames", frames);
		return;
	}

	AVStream *stream = s->media.fmt->streams[video_stream_index];

	if (stream->nb_frames > 0) {
		frames = stream->nb_frames;
	} else if (s->media.fmt->duration != AV_NOPTS_VALUE &&
		   stream->avg_frame_rate.den > 0) {
		FF_BLOG(LOG_DEBUG, "nb_frames not set, estimating using frame "
				   "rate and duration");
		const AVRational avg_frame_rate = stream->avg_frame_rate;
		frames = static_cast<int64_t>(ceil(
			static_cast<double>(s->media.fmt->duration) /
			static_cast<double>(AV_TIME_BASE) *
			static_cast<double>(avg_frame_rate.num) /
			static_cast<double>(avg_frame_rate.den)));
	}

	calldata_set_int(cd, "num_frames", frames);
}

static void *streamlink_source_create(obs_data_t *settings, obs_source_t *source)
{
	auto* s = new streamlink_source();
	s->source = source;

	if (!update_streamlink_session_locked(s, settings)) {
		delete s;
		return nullptr;
	}

	const char* live_room_url = obs_data_get_string(settings, URL);
	const char* definitions = obs_data_get_string(settings, DEFINITIONS);
	s->live_room_url = live_room_url ? live_room_url : "";
	s->definitions = (definitions && *definitions) ? definitions : "best";
	s->is_hw_decoding = obs_data_get_bool(settings, HW_DECODE);

	s->hotkey = obs_hotkey_register_source(source, "MediaSource.Restart",
					       obs_module_text("RestartMedia"),
					       restart_hotkey, s);

	proc_handler_t *ph = obs_source_get_proc_handler(source);
	proc_handler_add(ph, "void restart()", restart_proc, s);
	proc_handler_add(ph, "void get_duration(out int duration)",
			 get_duration, s);
	proc_handler_add(ph, "void get_nb_frames(out int num_frames)",
			 get_nb_frames, s);

	if (obs_source_showing(s->source)) {
		std::lock_guard<std::mutex> lock(s->media_mutex);
		streamlink_source_start_locked(s);
	}
	return s;
}

static void streamlink_source_destroy(void *data)
{
	auto* s = static_cast<streamlink_source_t*>(data);
	if (!s)
		return;

	if (s->hotkey)
		obs_hotkey_unregister(s->hotkey);

	{
		std::lock_guard<std::mutex> lock(s->media_mutex);
		streamlink_stop_media_locked(s);
		s->streamlink_session.reset();
	}

	bfree(s->ffmpeg_options);
	delete s;
}

static void streamlink_source_show(void *data)
{
	auto* s = static_cast<streamlink_source_t*>(data);
	std::lock_guard<std::mutex> lock(s->media_mutex);
	streamlink_source_start_locked(s);
}

static void streamlink_source_hide(void *data)
{
	auto* s = static_cast<streamlink_source_t*>(data);
	{
		std::lock_guard<std::mutex> lock(s->media_mutex);
		streamlink_stop_media_locked(s);
	}
	obs_source_output_video(s->source, NULL);
}

static void streamlink_source_restart(void* data)
{
	auto* s = static_cast<streamlink_source_t*>(data);
	{
		std::lock_guard<std::mutex> lock(s->media_mutex);
		streamlink_stop_media_locked(s);
		obs_source_output_video(s->source, NULL);
		streamlink_source_start_locked(s);
	}
}

extern "C" obs_source_info streamlink_source_info = {
	.id = "streamlink_source",
	.type = OBS_SOURCE_TYPE_INPUT,
	.output_flags = OBS_SOURCE_ASYNC_VIDEO
		| OBS_SOURCE_AUDIO
		| OBS_SOURCE_DO_NOT_DUPLICATE
		| OBS_SOURCE_CONTROLLABLE_MEDIA,
	.get_name = streamlink_source_getname,
	.create = streamlink_source_create,
	.destroy = streamlink_source_destroy,
	.get_defaults = streamlink_source_defaults,
	.get_properties = streamlink_source_getproperties,
	.update = streamlink_source_update,
	.show = streamlink_source_show,
	.hide = streamlink_source_hide,
	.video_tick = streamlink_source_tick,
	.icon_type = OBS_ICON_TYPE_MEDIA,
	.media_restart = streamlink_source_restart,
	.media_stop = streamlink_source_hide,
};
