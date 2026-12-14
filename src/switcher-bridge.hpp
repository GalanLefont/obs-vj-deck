#pragma once

#include <obs.hpp>

#include <string>
#include <vector>

namespace vjdeck {

class SwitcherBridge {
public:
	static constexpr const char *kSwitcherSourceId = "source_switcher";
	static constexpr const char *kOpacityFilterName = "VJ Deck Opacity";
	static constexpr const char *kOpacityFilterId = "color_filter_v2";
	static constexpr const char *kDefaultTransitionId = "fade_transition";

	static bool IsSourceSwitcher(obs_source_t *source);

	// Returns all source_switcher sources in the active OBS scene, ordered top-to-bottom
	// (foreground first, background last — matching Resolume Arena's layer stack).
	static std::vector<OBSSource> DiscoverSwitchersInCurrentScene();

	// Creates a new source_switcher pre-configured with fade_transition, adds it to the
	// current scene fitted to canvas bounds, and starts it in the cleared state.
	static OBSSource CreateSwitcherLayer(const std::string &baseName = "VJ Layer");

	static std::vector<std::string> GetSwitcherSources(obs_source_t *switcher);
	static std::string GetActiveSourceName(obs_source_t *switcher);

	static bool TriggerClip(obs_source_t *switcher, const std::string &sourceName, bool restartIfActive = true);
	static void ClearRow(obs_source_t *switcher);

	static int GetTransitionDurationMs(obs_source_t *switcher);
	static void SetTransitionDurationMs(obs_source_t *switcher, int durationMs);

	static float GetOpacity(obs_source_t *switcher);
	static void SetOpacity(obs_source_t *switcher, float opacity01);

	static float GetVolume(obs_source_t *switcher);
	static void SetVolume(obs_source_t *switcher, float volume);
	static bool IsMuted(obs_source_t *switcher);
	static void SetMuted(obs_source_t *switcher, bool muted);

	// Creates an OBS ffmpeg_source or image_source from filePath, registers it into switcher's
	// sources list, and safely hands off ownership until switcher_update takes its ref.
	// Returns the newly created OBS source name (empty string on failure).
	static std::string AddDroppedFileToSwitcher(obs_source_t *switcher, const std::string &filePath,
						    OBSSource &outKeepAliveRef);

	static bool RemoveSourceFromSwitcher(obs_source_t *switcher, const std::string &sourceName);

	static std::string GetClipBadge(const std::string &sourceName);
	static std::string GetClipFilePath(const std::string &sourceName);
	static bool IsVideoClip(const std::string &sourceName);
	static bool IsClipLooping(const std::string &sourceName);
	static void SetClipLooping(const std::string &sourceName, bool looping);
	static void OpenClipProperties(const std::string &sourceName);

	static std::string GenerateUniqueSourceName(const std::string &baseName);
};

} // namespace vjdeck
