#include "switcher-bridge.hpp"
#include "deck-utils.hpp"

#include <obs-frontend-api.h>

#include <algorithm>
#include <cstring>
#include <unordered_set>

namespace vjdeck {

namespace {

constexpr const char *kKeySources = "sources";
constexpr const char *kKeyTransition = "transition";
constexpr const char *kKeyTransitionDuration = "transition_duration";
constexpr const char *kKeyTransitionScale = "transition_scale";
constexpr const char *kKeyTransitionAlignment = "transition_alignment";
constexpr const char *kKeyTransitionResize = "transition_resize";
constexpr const char *kKeyLoop = "loop";
constexpr const char *kKeyTimeSwitch = "time_switch";
constexpr const char *kKeyTimeSwitchDuration = "time_switch_duration";
constexpr const char *kKeyTimeSwitchBetween = "time_switch_between";

bool CallProcVoid(obs_source_t *source, const char *procName, calldata_t *cd)
{
	if (!source)
		return false;
	proc_handler_t *ph = obs_source_get_proc_handler(source);
	if (!ph)
		return false;
	return proc_handler_call(ph, procName, cd);
}

void EnsureTransitionConfigured(obs_source_t *switcher)
{
	if (!switcher)
		return;
	OBSDataAutoRelease settings = obs_source_get_settings(switcher);
	const char *transId = obs_data_get_string(settings, kKeyTransition);
	if (!transId || !*transId) {
		obs_data_set_string(settings, kKeyTransition, SwitcherBridge::kDefaultTransitionId);
		obs_source_update(switcher, settings);
	}
}

template<typename Fn>
void VisitChildSourcesRecursive(obs_source_t *parent, std::unordered_set<obs_source_t *> &visited, const Fn &fn)
{
	if (!parent)
		return;

	struct EnumState {
		std::unordered_set<obs_source_t *> *visited;
		const Fn *fn;
	} state{&visited, &fn};

	// 1. Walk the entire OBS source tree (calls enum_all_sources recursively across switchers,
	//    nested scenes, and groups).
	obs_source_enum_full_tree(
		parent,
		[](obs_source_t *, obs_source_t *child, void *param) {
			auto *s = static_cast<EnumState *>(param);
			if (!child || obs_source_get_type(child) == OBS_SOURCE_TYPE_TRANSITION)
				return;
			if (s->visited->insert(child).second) {
				(*s->fn)(child);
			}
		},
		&state);

	// 2. Also walk sources listed in source_switcher's S_SOURCES setting (catches newly
	//    dropped clips even before deferred switcher_update has refreshed switcher->sources).
	if (SwitcherBridge::IsSourceSwitcher(parent)) {
		for (const std::string &name : SwitcherBridge::GetSwitcherSources(parent)) {
			OBSSourceAutoRelease child = obs_get_source_by_name(name.c_str());
			if (!child || obs_source_get_type(child) == OBS_SOURCE_TYPE_TRANSITION)
				continue;
			if (visited.insert(child.Get()).second) {
				fn(child.Get());
				VisitChildSourcesRecursive(child.Get(), visited, fn);
			}
		}
	}
}

void ApplyAudioStateToSourceAndChildren(obs_source_t *root, float volume, bool muted)
{
	if (!root || obs_source_get_type(root) == OBS_SOURCE_TYPE_TRANSITION)
		return;
	std::unordered_set<obs_source_t *> visited;
	visited.insert(root);
	obs_source_set_volume(root, volume);
	obs_source_set_muted(root, muted);
	VisitChildSourcesRecursive(root, visited, [volume, muted](obs_source_t *child) {
		obs_source_set_volume(child, volume);
		obs_source_set_muted(child, muted);
	});
}

} // namespace

bool SwitcherBridge::IsSourceSwitcher(obs_source_t *source)
{
	if (!source)
		return false;
	const char *id = obs_source_get_id(source);
	return id && std::strcmp(id, kSwitcherSourceId) == 0;
}

std::vector<OBSSource> SwitcherBridge::DiscoverSwitchersInCurrentScene()
{
	std::vector<OBSSource> result;

	OBSSourceAutoRelease sceneSource = obs_frontend_get_current_scene();
	if (!sceneSource)
		return result;

	obs_scene_t *scene = obs_scene_from_source(sceneSource);
	if (!scene)
		return result;

	struct EnumCtx {
		std::vector<OBSSource> *list;
		std::unordered_set<obs_source_t *> seen;
	} ctx{&result, {}};

	obs_scene_enum_items(
		scene,
		[](obs_scene_t *, obs_sceneitem_t *item, void *param) -> bool {
			auto *c = static_cast<EnumCtx *>(param);
			obs_source_t *src = obs_sceneitem_get_source(item);
			if (SwitcherBridge::IsSourceSwitcher(src) && c->seen.insert(src).second) {
				c->list->emplace_back(src);
			}
			return true;
		},
		&ctx);

	// OBS enumerates bottom-to-top; reverse so top visual layer is top row like Resolume.
	std::reverse(result.begin(), result.end());
	return result;
}

OBSSource SwitcherBridge::CreateSwitcherLayer(const std::string &baseName)
{
	OBSSourceAutoRelease sceneSource = obs_frontend_get_current_scene();
	if (!sceneSource)
		return nullptr;

	obs_scene_t *scene = obs_scene_from_source(sceneSource);
	if (!scene)
		return nullptr;

	// Pick next numbered layer name: "VJ Layer 1", "VJ Layer 2", ...
	std::string candidate;
	for (int idx = 1;; ++idx) {
		candidate = baseName + " " + std::to_string(idx);
		OBSSourceAutoRelease existing = obs_get_source_by_name(candidate.c_str());
		if (!existing)
			break;
	}

	OBSDataAutoRelease settings = obs_data_create();
	obs_data_set_string(settings, kKeyTransition, kDefaultTransitionId);
	obs_data_set_int(settings, kKeyTransitionDuration, 1000);
	obs_data_set_int(settings, kKeyTransitionScale, OBS_TRANSITION_SCALE_ASPECT);
	obs_data_set_int(settings, kKeyTransitionAlignment, OBS_ALIGN_CENTER);
	obs_data_set_bool(settings, kKeyTransitionResize, false);
	obs_data_set_bool(settings, kKeyLoop, true);

	OBSSourceAutoRelease created = obs_source_create(kSwitcherSourceId, candidate.c_str(), settings, nullptr);
	if (!created)
		return nullptr;

	// Start new layer cleared so dropping clips won't unexpectedly pop them live.
	calldata_t cd = {};
	calldata_set_bool(&cd, "cleared", true);
	CallProcVoid(created, "set_cleared", &cd);
	calldata_free(&cd);

	obs_sceneitem_t *item = obs_scene_add(scene, created);
	if (item) {
		obs_video_info ovi = {};
		if (obs_get_video_info(&ovi) && ovi.base_width > 0 && ovi.base_height > 0) {
			vec2 bounds;
			bounds.x = static_cast<float>(ovi.base_width);
			bounds.y = static_cast<float>(ovi.base_height);
			obs_sceneitem_set_bounds_type(item, OBS_BOUNDS_SCALE_INNER);
			obs_sceneitem_set_bounds(item, &bounds);
			obs_sceneitem_set_bounds_alignment(item, OBS_ALIGN_CENTER);
		}
	}

	return OBSSource(created.Get());
}

std::vector<std::string> SwitcherBridge::GetSwitcherSources(obs_source_t *switcher)
{
	std::vector<std::string> names;
	if (!switcher)
		return names;

	OBSDataAutoRelease settings = obs_source_get_settings(switcher);
	if (!settings)
		return names;

	OBSDataArrayAutoRelease arr = obs_data_get_array(settings, kKeySources);
	if (!arr)
		return names;

	const size_t count = obs_data_array_count(arr);
	names.reserve(count);
	for (size_t i = 0; i < count; ++i) {
		OBSDataAutoRelease item = obs_data_array_item(arr, i);
		const char *val = obs_data_get_string(item, "value");
		if (val && *val) {
			names.emplace_back(val);
		}
	}
	return names;
}

std::string SwitcherBridge::GetActiveSourceName(obs_source_t *switcher)
{
	if (!switcher)
		return {};

	// Primary path: modified source-switcher exposes get_current_source directly.
	calldata_t cd = {};
	if (CallProcVoid(switcher, "get_current_source", &cd)) {
		const char *name = calldata_string(&cd, "source_name");
		std::string result = (name && *name) ? std::string(name) : std::string();
		calldata_free(&cd);
		return result;
	}
	calldata_free(&cd);

	// Fallback for unmodified upstream source-switcher: inspect active children.
	std::string activeName;
	obs_source_enum_active_sources(
		switcher,
		[](obs_source_t *, obs_source_t *child, void *param) {
			auto *out = static_cast<std::string *>(param);
			if (!out->empty() || !child)
				return;
			if (obs_source_get_type(child) == OBS_SOURCE_TYPE_TRANSITION)
				return;
			const char *name = obs_source_get_name(child);
			if (name && *name)
				*out = name;
		},
		&activeName);
	return activeName;
}

bool SwitcherBridge::TriggerClip(obs_source_t *switcher, const std::string &sourceName, bool restartIfActive)
{
	if (!switcher || sourceName.empty())
		return false;

	// Ensure the target clip (and any nested sources) inherits the row's current volume & mute.
	{
		OBSSourceAutoRelease targetClip = obs_get_source_by_name(sourceName.c_str());
		if (targetClip) {
			ApplyAudioStateToSourceAndChildren(targetClip, GetVolume(switcher), IsMuted(switcher));
		}
	}

	// Primary path: modified source-switcher proc_handler.
	calldata_t cd = {};
	calldata_set_string(&cd, "source_name", sourceName.c_str());
	calldata_set_bool(&cd, "restart_if_active", restartIfActive);
	const bool handled = CallProcVoid(switcher, "switch_to_source", &cd);
	calldata_free(&cd);
	if (handled)
		return true;

	// Fallback path for unmodified upstream source-switcher: compute media_set_time index.
	const std::vector<std::string> sources = GetSwitcherSources(switcher);
	for (size_t i = 0; i < sources.size(); ++i) {
		if (sources[i] == sourceName) {
			OBSDataAutoRelease settings = obs_source_get_settings(switcher);
			const bool timeSwitch = obs_data_get_bool(settings, kKeyTimeSwitch);
			const int64_t dur = obs_data_get_int(settings, kKeyTimeSwitchDuration);
			const int64_t btw = obs_data_get_int(settings, kKeyTimeSwitchBetween);
			const int64_t targetMs = ComputeSwitcherTimeForIndex(i, timeSwitch, dur, btw);
			obs_source_media_set_time(switcher, targetMs);
			if (restartIfActive) {
				OBSSourceAutoRelease clip = obs_get_source_by_name(sourceName.c_str());
				if (clip)
					obs_source_media_restart(clip);
			}
			return true;
		}
	}
	return false;
}

void SwitcherBridge::ClearRow(obs_source_t *switcher)
{
	if (!switcher)
		return;

	calldata_t cd = {};
	const bool handled = CallProcVoid(switcher, "switch_to_none", &cd);
	calldata_free(&cd);
	if (!handled) {
		obs_source_media_stop(switcher);
	}
}

int SwitcherBridge::GetTransitionDurationMs(obs_source_t *switcher)
{
	if (!switcher)
		return 1000;
	OBSDataAutoRelease settings = obs_source_get_settings(switcher);
	if (!settings)
		return 1000;
	int dur = static_cast<int>(obs_data_get_int(settings, kKeyTransitionDuration));
	return std::clamp(dur, 0, 10000);
}

void SwitcherBridge::SetTransitionDurationMs(obs_source_t *switcher, int durationMs)
{
	if (!switcher)
		return;
	durationMs = std::clamp(durationMs, 0, 10000);

	// Make sure a transition is configured when user dials a non-zero speed.
	if (durationMs > 0) {
		EnsureTransitionConfigured(switcher);
	}

	calldata_t cd = {};
	calldata_set_int(&cd, "duration_ms", durationMs);
	const bool handled = CallProcVoid(switcher, "set_transition_duration", &cd);
	calldata_free(&cd);

	if (!handled) {
		OBSDataAutoRelease settings = obs_source_get_settings(switcher);
		obs_data_set_int(settings, kKeyTransitionDuration, durationMs);
		obs_source_update(switcher, settings);
	}
}

float SwitcherBridge::GetOpacity(obs_source_t *switcher)
{
	if (!switcher)
		return 1.0f;

	OBSSourceAutoRelease filter = obs_source_get_filter_by_name(switcher, kOpacityFilterName);
	if (!filter)
		return 1.0f;

	OBSDataAutoRelease settings = obs_source_get_settings(filter);
	if (!settings)
		return 1.0f;

	const double val = obs_data_get_double(settings, "opacity");
	return std::clamp(static_cast<float>(val), 0.0f, 1.0f);
}

void SwitcherBridge::SetOpacity(obs_source_t *switcher, float opacity01)
{
	if (!switcher)
		return;
	opacity01 = std::clamp(opacity01, 0.0f, 1.0f);

	OBSSourceAutoRelease filter = obs_source_get_filter_by_name(switcher, kOpacityFilterName);
	if (!filter) {
		OBSDataAutoRelease settings = obs_data_create();
		obs_data_set_double(settings, "opacity", static_cast<double>(opacity01));
		OBSSourceAutoRelease created = obs_source_create(kOpacityFilterId, kOpacityFilterName, settings, nullptr);
		if (created) {
			obs_source_filter_add(switcher, created);
		}
		return;
	}

	OBSDataAutoRelease settings = obs_source_get_settings(filter);
	obs_data_set_double(settings, "opacity", static_cast<double>(opacity01));
	obs_source_update(filter, settings);
}

float SwitcherBridge::GetVolume(obs_source_t *switcher)
{
	if (!switcher)
		return 1.0f;
	return std::clamp(obs_source_get_volume(switcher), 0.0f, 1.0f);
}

void SwitcherBridge::SetVolume(obs_source_t *switcher, float volume)
{
	if (!switcher)
		return;
	const float clamped = std::clamp(volume, 0.0f, 1.0f);
	obs_source_set_volume(switcher, clamped);

	std::unordered_set<obs_source_t *> visited;
	visited.insert(switcher);
	VisitChildSourcesRecursive(switcher, visited, [clamped](obs_source_t *child) {
		obs_source_set_volume(child, clamped);
	});
}

bool SwitcherBridge::IsMuted(obs_source_t *switcher)
{
	if (!switcher)
		return false;
	return obs_source_muted(switcher);
}

void SwitcherBridge::SetMuted(obs_source_t *switcher, bool muted)
{
	if (!switcher)
		return;
	obs_source_set_muted(switcher, muted);

	std::unordered_set<obs_source_t *> visited;
	visited.insert(switcher);
	VisitChildSourcesRecursive(switcher, visited, [muted](obs_source_t *child) {
		obs_source_set_muted(child, muted);
	});
}

std::string SwitcherBridge::GenerateUniqueSourceName(const std::string &baseName)
{
	const std::string cleanBase = baseName.empty() ? "Clip" : baseName;
	for (int inc = 0;; ++inc) {
		std::string name = cleanBase;
		if (inc > 0) {
			name += " (" + std::to_string(inc + 1) + ")";
		}
		OBSSourceAutoRelease existing = obs_get_source_by_name(name.c_str());
		if (!existing)
			return name;
	}
}

std::string SwitcherBridge::AddDroppedFileToSwitcher(obs_source_t *switcher, const std::string &filePath,
						     OBSSource &outKeepAliveRef)
{
	outKeepAliveRef = nullptr;
	if (!switcher || filePath.empty())
		return {};

	const ClipMediaKind kind = ClassifyFileExtension(filePath);
	if (kind == ClipMediaKind::Unknown)
		return {};

	const std::string baseName = ExtractFileName(filePath);
	const std::string uniqueName = GenerateUniqueSourceName(baseName);

	OBSDataAutoRelease clipSettings = obs_data_create();
	const char *sourceType = nullptr;

	if (kind == ClipMediaKind::Image) {
		sourceType = "image_source";
		obs_data_set_string(clipSettings, "file", filePath.c_str());
		obs_data_set_bool(clipSettings, "unload", false);
	} else {
		sourceType = "ffmpeg_source";
		obs_data_set_bool(clipSettings, "is_local_file", true);
		obs_data_set_string(clipSettings, "local_file", filePath.c_str());
		obs_data_set_bool(clipSettings, "looping", true);
		obs_data_set_bool(clipSettings, "restart_on_activate", true);
		obs_data_set_bool(clipSettings, "clear_on_media_end", false);
		obs_data_set_bool(clipSettings, "close_when_inactive", true);
	}

	OBSSourceAutoRelease newClip = obs_source_create(sourceType, uniqueName.c_str(), clipSettings, nullptr);
	if (!newClip)
		return {};

	// Inherit the row's current volume and mute state immediately.
	obs_source_set_volume(newClip, GetVolume(switcher));
	obs_source_set_muted(newClip, IsMuted(switcher));

	// Append the new source to switcher's S_SOURCES list.
	OBSDataAutoRelease swSettings = obs_source_get_settings(switcher);
	OBSDataArrayAutoRelease arr = obs_data_get_array(swSettings, kKeySources);
	if (!arr) {
		arr = obs_data_array_create();
	}

	OBSDataAutoRelease entry = obs_data_create();
	obs_data_set_string(entry, "value", uniqueName.c_str());
	obs_data_array_push_back(arr, entry);
	obs_data_set_array(swSettings, kKeySources, arr);

	// Ensure a transition exists so transition speed works out-of-the-box.
	const char *transId = obs_data_get_string(swSettings, kKeyTransition);
	if (!transId || !*transId) {
		obs_data_set_string(swSettings, kKeyTransition, kDefaultTransitionId);
	}

	obs_source_update(switcher, swSettings);

	// Hand strong ref back to caller to keep alive until switcher's deferred video-thread
	// update has called obs_get_source_by_name() and taken its own reference.
	outKeepAliveRef = OBSSource(newClip.Get());
	return uniqueName;
}

bool SwitcherBridge::RemoveSourceFromSwitcher(obs_source_t *switcher, const std::string &sourceName)
{
	if (!switcher || sourceName.empty())
		return false;

	OBSDataAutoRelease swSettings = obs_source_get_settings(switcher);
	if (!swSettings)
		return false;

	OBSDataArrayAutoRelease arr = obs_data_get_array(swSettings, kKeySources);
	if (!arr)
		return false;

	bool removed = false;
	const size_t count = obs_data_array_count(arr);
	for (size_t i = count; i-- > 0;) {
		OBSDataAutoRelease item = obs_data_array_item(arr, i);
		const char *val = obs_data_get_string(item, "value");
		if (val && sourceName == val) {
			obs_data_array_erase(arr, i);
			removed = true;
		}
	}

	if (removed) {
		obs_data_set_array(swSettings, kKeySources, arr);
		obs_source_update(switcher, swSettings);
	}
	return removed;
}

std::string SwitcherBridge::GetClipBadge(const std::string &sourceName)
{
	if (sourceName.empty())
		return {};

	OBSSourceAutoRelease src = obs_get_source_by_name(sourceName.c_str());
	if (!src)
		return "SRC";

	const char *id = obs_source_get_id(src);
	if (!id)
		return "SRC";

	if (std::strcmp(id, "image_source") == 0)
		return "IMG";
	if (std::strcmp(id, "ffmpeg_source") == 0 || std::strcmp(id, "vlc_source") == 0)
		return "VID";
	return "SRC";
}

std::string SwitcherBridge::GetClipFilePath(const std::string &sourceName)
{
	if (sourceName.empty())
		return {};

	OBSSourceAutoRelease src = obs_get_source_by_name(sourceName.c_str());
	if (!src)
		return {};

	const char *id = obs_source_get_id(src);
	if (!id)
		return {};

	OBSDataAutoRelease settings = obs_source_get_settings(src);
	if (!settings)
		return {};

	if (std::strcmp(id, "image_source") == 0) {
		const char *path = obs_data_get_string(settings, "file");
		return path ? std::string(path) : std::string();
	}
	if (std::strcmp(id, "ffmpeg_source") == 0) {
		if (obs_data_get_bool(settings, "is_local_file")) {
			const char *path = obs_data_get_string(settings, "local_file");
			return path ? std::string(path) : std::string();
		}
	}
	return {};
}

bool SwitcherBridge::IsVideoClip(const std::string &sourceName)
{
	if (sourceName.empty())
		return false;
	OBSSourceAutoRelease src = obs_get_source_by_name(sourceName.c_str());
	if (!src)
		return false;
	const char *id = obs_source_get_id(src);
	return id && std::strcmp(id, "ffmpeg_source") == 0;
}

bool SwitcherBridge::IsClipLooping(const std::string &sourceName)
{
	OBSSourceAutoRelease src = obs_get_source_by_name(sourceName.c_str());
	if (!src)
		return false;
	OBSDataAutoRelease settings = obs_source_get_settings(src);
	return settings && obs_data_get_bool(settings, "looping");
}

void SwitcherBridge::SetClipLooping(const std::string &sourceName, bool looping)
{
	OBSSourceAutoRelease src = obs_get_source_by_name(sourceName.c_str());
	if (!src)
		return;
	OBSDataAutoRelease settings = obs_source_get_settings(src);
	if (!settings)
		return;
	obs_data_set_bool(settings, "looping", looping);
	obs_source_update(src, settings);
}

void SwitcherBridge::OpenClipProperties(const std::string &sourceName)
{
	OBSSourceAutoRelease src = obs_get_source_by_name(sourceName.c_str());
	if (src) {
		obs_frontend_open_source_properties(src);
	}
}

} // namespace vjdeck
