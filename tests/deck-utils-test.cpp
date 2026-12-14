#include "deck-utils.hpp"

#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

namespace {

int g_failures = 0;

void Expect(bool cond, const char *expr, int line)
{
	if (!cond) {
		std::cerr << "FAIL line " << line << ": " << expr << "\n";
		++g_failures;
	}
}

#define EXPECT(expr) Expect((expr), #expr, __LINE__)

void TestFileClassification()
{
	EXPECT(vjdeck::ClassifyFileExtension("C:\\VJ\\Loops\\tunnel.MP4") == vjdeck::ClipMediaKind::Video);
	EXPECT(vjdeck::ClassifyFileExtension("/home/user/clips/glitch.mov") == vjdeck::ClipMediaKind::Video);
	EXPECT(vjdeck::ClassifyFileExtension("/clips/fx.webm") == vjdeck::ClipMediaKind::Video);
	EXPECT(vjdeck::ClassifyFileExtension("D:\\Assets\\Logo.PNG") == vjdeck::ClipMediaKind::Image);
	EXPECT(vjdeck::ClassifyFileExtension("overlay.webp") == vjdeck::ClipMediaKind::Image);
	EXPECT(vjdeck::ClassifyFileExtension("C:\\folder.with.dots\\noext") == vjdeck::ClipMediaKind::Unknown);
	EXPECT(vjdeck::ClassifyFileExtension("notes.txt") == vjdeck::ClipMediaKind::Unknown);

	EXPECT(vjdeck::ExtractFileName("C:\\VJ\\Loops\\tunnel.MP4") == "tunnel.MP4");
	EXPECT(vjdeck::ExtractFileName("/home/user/clips/glitch.mov") == "glitch.mov");
	EXPECT(vjdeck::ExtractFileStem("C:\\VJ\\Logo.PNG") == "Logo");

	const std::string filter = vjdeck::MediaFileDialogFilter();
	EXPECT(filter.find("*.mp4") != std::string::npos);
	EXPECT(filter.find("*.mov") != std::string::npos);
	EXPECT(filter.find("*.png") != std::string::npos);
	EXPECT(filter.find("*.webp") != std::string::npos);
	EXPECT(filter.find("All Files (*.*)") != std::string::npos);
}

void TestTimeAndFormatting()
{
	EXPECT(vjdeck::ComputeSwitcherTimeForIndex(0, false, 5000, 0) == 0);
	EXPECT(vjdeck::ComputeSwitcherTimeForIndex(3, false, 5000, 0) == 3000);
	EXPECT(vjdeck::ComputeSwitcherTimeForIndex(2, true, 4000, 500) == 9000);

	EXPECT(vjdeck::FormatTransitionSeconds(0) == "0.0s");
	EXPECT(vjdeck::FormatTransitionSeconds(600) == "0.6s");
	EXPECT(vjdeck::FormatTransitionSeconds(1000) == "1.0s");
	EXPECT(vjdeck::FormatTransitionSeconds(1250) == "1.25s");
}

void TestVolumeCurve()
{
	EXPECT(vjdeck::SliderPercentToVolumeGain(-10) == 0.0f);
	EXPECT(vjdeck::SliderPercentToVolumeGain(0) == 0.0f);
	EXPECT(vjdeck::SliderPercentToVolumeGain(100) == 1.0f);
	EXPECT(vjdeck::SliderPercentToVolumeGain(150) == 1.0f);

	// 50% cubic taper = 0.125 (~ -18 dB)
	const float midGain = vjdeck::SliderPercentToVolumeGain(50);
	EXPECT(midGain > 0.124f && midGain < 0.126f);

	// Round-trip accuracy across the full 0..100 slider range
	for (int pct = 0; pct <= 100; ++pct) {
		const float g = vjdeck::SliderPercentToVolumeGain(pct);
		EXPECT(vjdeck::VolumeGainToSliderPercent(g) == pct);
	}
	EXPECT(vjdeck::VolumeGainToSliderPercent(-0.5f) == 0);
	EXPECT(vjdeck::VolumeGainToSliderPercent(2.0f) == 100);
}

void TestSparseGridReconcileAndRename()
{
	vjdeck::DeckLayoutState state;
	state.columnCount = 8;

	// Sparse slots: Col 0 and Col 3 populated, Col 2 has stale entry
	auto &row = state.rows["Layer 1"];
	row.cells[0] = "clip_a.mp4";
	row.cells[2] = "deleted_clip.mp4";
	row.cells[3] = "clip_b.mp4";

	std::vector<std::string> switcherSources = {"clip_a.mp4", "clip_b.mp4", "new_clip.mov"};
	vjdeck::ReconcileRowSlots(row, switcherSources, state.columnCount);

	EXPECT(row.cells.size() == 3);
	EXPECT(row.cells[0] == "clip_a.mp4");
	EXPECT(row.cells[1] == "new_clip.mov"); // Placed in first free column (1)
	EXPECT(row.cells.find(2) == row.cells.end());
	EXPECT(row.cells[3] == "clip_b.mp4"); // Kept pinned at sparse column 3
	EXPECT(state.columnCount == 8);

	// Rename both a clip and the switcher row itself
	vjdeck::RenameSourceInLayout(state, "clip_b.mp4", "clip_b_renamed.mp4");
	EXPECT(state.rows["Layer 1"].cells[3] == "clip_b_renamed.mp4");

	vjdeck::RenameSourceInLayout(state, "Layer 1", "BG Layer");
	EXPECT(state.rows.find("Layer 1") == state.rows.end());
	EXPECT(state.rows["BG Layer"].cells[3] == "clip_b_renamed.mp4");
}

} // namespace

int main()
{
	TestFileClassification();
	TestTimeAndFormatting();
	TestVolumeCurve();
	TestSparseGridReconcileAndRename();

	if (g_failures > 0) {
		std::cerr << g_failures << " test(s) failed.\n";
		return EXIT_FAILURE;
	}
	std::cout << "All obs-vj-deck core tests passed.\n";
	return EXIT_SUCCESS;
}
