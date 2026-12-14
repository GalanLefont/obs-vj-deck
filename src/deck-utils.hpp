#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace vjdeck {

enum class ClipMediaKind {
	Unknown,
	Video,
	Image,
};

struct DeckRowLayout {
	// Maps sparse column index (0-based) -> OBS source name
	std::map<int, std::string> cells;
};

struct DeckLayoutState {
	int columnCount = 8;
	// Maps source_switcher OBS source name -> sparse column layout
	std::map<std::string, DeckRowLayout> rows;
};

ClipMediaKind ClassifyFileExtension(std::string_view filePath);
std::string MediaFileDialogFilter();
std::string ExtractFileName(std::string_view filePath);
std::string ExtractFileStem(std::string_view filePath);
const char *BadgeForMediaKind(ClipMediaKind kind);

int64_t ComputeSwitcherTimeForIndex(size_t index, bool timeSwitch, int64_t timeSwitchDurationMs,
				    int64_t timeSwitchBetweenMs);

std::string FormatTransitionSeconds(int durationMs);

// Perceptual cubic taper between UI slider percent [0..100] and linear OBS volume gain [0.0..1.0].
float SliderPercentToVolumeGain(int percent);
int VolumeGainToSliderPercent(float gain);

// Keeps sparse column assignments in sync with a switcher's current S_SOURCES list:
// - Removes slots whose source is no longer in switcherSources
// - Auto-assigns newly discovered switcherSources to the first free columns
// - Expands columnCount if needed
void ReconcileRowSlots(DeckRowLayout &layout, const std::vector<std::string> &switcherSources, int &columnCount);

// Updates row keys and slot source names when an OBS source is renamed.
void RenameSourceInLayout(DeckLayoutState &state, const std::string &oldName, const std::string &newName);

} // namespace vjdeck
