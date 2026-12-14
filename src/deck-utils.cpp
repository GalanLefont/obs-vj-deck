#include "deck-utils.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <unordered_set>

namespace vjdeck {

namespace {

std::string ToLowerAscii(std::string_view s)
{
	std::string out;
	out.reserve(s.size());
	for (unsigned char ch : s) {
		out.push_back(static_cast<char>(std::tolower(ch)));
	}
	return out;
}

std::string_view ExtractExtension(std::string_view filePath)
{
	const size_t slashPos = filePath.find_last_of("/\\");
	const size_t dotPos = filePath.find_last_of('.');
	if (dotPos == std::string_view::npos)
		return {};
	if (slashPos != std::string_view::npos && dotPos < slashPos)
		return {};
	if (dotPos + 1 >= filePath.size())
		return {};
	return filePath.substr(dotPos + 1);
}

constexpr std::array<std::string_view, 8> kImageExtensions = {
	"bmp", "gif", "jpeg", "jpg", "jxr", "png", "tga", "webp",
};

constexpr std::array<std::string_view, 52> kVideoMediaExtensions = {
	"3g2",  "3gp",  "3gp2", "3gpp", "aac",  "aif",  "aiff", "amv",  "asf",  "avi",  "bik",  "divx", "dv",
	"f4v",  "flac", "flv",  "gxf",  "m1v",  "m2t",  "m2ts", "m2v",  "m4a",  "m4v",  "mka",  "mkv",  "mov",
	"mp2",  "mp3",  "mp4",  "mp4v", "mpe",  "mpeg", "mpg",  "mts",  "mxf",  "nsv",  "oga",  "ogg",  "ogm",
	"ogv",  "opus", "rm",   "rmvb", "ts",   "vob",  "wav",  "webm", "wm",   "wma",  "wmv",  "wtv",  "yuv",
};

} // namespace

ClipMediaKind ClassifyFileExtension(std::string_view filePath)
{
	const std::string ext = ToLowerAscii(ExtractExtension(filePath));
	if (ext.empty())
		return ClipMediaKind::Unknown;

	if (std::find(kImageExtensions.begin(), kImageExtensions.end(), ext) != kImageExtensions.end())
		return ClipMediaKind::Image;

	if (std::find(kVideoMediaExtensions.begin(), kVideoMediaExtensions.end(), ext) != kVideoMediaExtensions.end())
		return ClipMediaKind::Video;

	return ClipMediaKind::Unknown;
}

std::string MediaFileDialogFilter()
{
	std::string videoGlobs;
	for (size_t i = 0; i < kVideoMediaExtensions.size(); ++i) {
		if (i > 0)
			videoGlobs += ' ';
		videoGlobs += "*.";
		videoGlobs += kVideoMediaExtensions[i];
	}

	std::string imageGlobs;
	for (size_t i = 0; i < kImageExtensions.size(); ++i) {
		if (i > 0)
			imageGlobs += ' ';
		imageGlobs += "*.";
		imageGlobs += kImageExtensions[i];
	}

	return "Supported Clips (" + videoGlobs + " " + imageGlobs + ");;Video / Media Files (" + videoGlobs +
	       ");;Image Files (" + imageGlobs + ");;All Files (*.*)";
}

std::string ExtractFileName(std::string_view filePath)
{
	const size_t slashPos = filePath.find_last_of("/\\");
	if (slashPos == std::string_view::npos)
		return std::string(filePath);
	return std::string(filePath.substr(slashPos + 1));
}

std::string ExtractFileStem(std::string_view filePath)
{
	std::string name = ExtractFileName(filePath);
	const size_t dotPos = name.find_last_of('.');
	if (dotPos == std::string::npos || dotPos == 0)
		return name;
	return name.substr(0, dotPos);
}

const char *BadgeForMediaKind(ClipMediaKind kind)
{
	switch (kind) {
	case ClipMediaKind::Video:
		return "VID";
	case ClipMediaKind::Image:
		return "IMG";
	case ClipMediaKind::Unknown:
	default:
		return "SRC";
	}
}

int64_t ComputeSwitcherTimeForIndex(size_t index, bool timeSwitch, int64_t timeSwitchDurationMs,
				    int64_t timeSwitchBetweenMs)
{
	int64_t stepMs = 1000;
	if (timeSwitch && (timeSwitchDurationMs + timeSwitchBetweenMs) > 0) {
		stepMs = timeSwitchDurationMs + timeSwitchBetweenMs;
	}
	return static_cast<int64_t>(index) * stepMs;
}

std::string FormatTransitionSeconds(int durationMs)
{
	if (durationMs < 0)
		durationMs = 0;

	char buf[32];
	if (durationMs % 100 == 0) {
		std::snprintf(buf, sizeof(buf), "%.1fs", static_cast<double>(durationMs) / 1000.0);
	} else {
		std::snprintf(buf, sizeof(buf), "%.2fs", static_cast<double>(durationMs) / 1000.0);
	}
	return std::string(buf);
}

float SliderPercentToVolumeGain(int percent)
{
	const int clamped = std::clamp(percent, 0, 100);
	if (clamped == 0)
		return 0.0f;
	if (clamped == 100)
		return 1.0f;
	const float norm = static_cast<float>(clamped) / 100.0f;
	return norm * norm * norm;
}

int VolumeGainToSliderPercent(float gain)
{
	const float clamped = std::clamp(gain, 0.0f, 1.0f);
	if (clamped <= 0.0f)
		return 0;
	if (clamped >= 1.0f)
		return 100;
	return std::clamp(static_cast<int>(std::lround(std::cbrt(clamped) * 100.0f)), 0, 100);
}

void ReconcileRowSlots(DeckRowLayout &layout, const std::vector<std::string> &switcherSources, int &columnCount)
{
	std::unordered_set<std::string> validSet(switcherSources.begin(), switcherSources.end());
	std::unordered_set<std::string> assigned;

	for (auto it = layout.cells.begin(); it != layout.cells.end();) {
		if (it->first < 0 || validSet.find(it->second) == validSet.end() ||
		    assigned.find(it->second) != assigned.end()) {
			it = layout.cells.erase(it);
		} else {
			assigned.insert(it->second);
			if (it->first + 1 > columnCount)
				columnCount = it->first + 1;
			++it;
		}
	}

	int nextFreeCol = 0;
	for (const std::string &src : switcherSources) {
		if (assigned.find(src) != assigned.end())
			continue;
		while (layout.cells.find(nextFreeCol) != layout.cells.end()) {
			++nextFreeCol;
		}
		layout.cells[nextFreeCol] = src;
		assigned.insert(src);
		if (nextFreeCol + 1 > columnCount)
			columnCount = nextFreeCol + 1;
		++nextFreeCol;
	}
}

void RenameSourceInLayout(DeckLayoutState &state, const std::string &oldName, const std::string &newName)
{
	if (oldName.empty() || newName.empty() || oldName == newName)
		return;

	auto rowIt = state.rows.find(oldName);
	if (rowIt != state.rows.end()) {
		DeckRowLayout moved = std::move(rowIt->second);
		state.rows.erase(rowIt);
		state.rows[newName] = std::move(moved);
	}

	for (auto &[rowName, rowLayout] : state.rows) {
		for (auto &[col, clipName] : rowLayout.cells) {
			if (clipName == oldName) {
				clipName = newName;
			}
		}
	}
}

} // namespace vjdeck
