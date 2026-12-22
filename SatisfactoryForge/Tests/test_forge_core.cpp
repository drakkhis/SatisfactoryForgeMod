#include "ForgeCore.h"

#include <cassert>
#include <cmath>
#include <iostream>

int main()
{
	// MIME types (critical for ES modules & HiGHS WASM)
	assert(ForgeCore::GuessMimeType("index.html") == "text/html; charset=utf-8");
	assert(ForgeCore::GuessMimeType("assets/index-abc.js") == "application/javascript; charset=utf-8");
	assert(ForgeCore::GuessMimeType("assets/highs-xyz.wasm") == "application/wasm");
	assert(ForgeCore::GuessMimeType("icon.PNG") == "image/png");
	assert(ForgeCore::GuessMimeType("style.css") == "text/css; charset=utf-8");

	// Path traversal protection
	assert(ForgeCore::IsSafeRelativeAssetPath("index.html"));
	assert(ForgeCore::IsSafeRelativeAssetPath("assets/highs-123.wasm"));
	assert(!ForgeCore::IsSafeRelativeAssetPath(""));
	assert(!ForgeCore::IsSafeRelativeAssetPath("/etc/passwd"));
	assert(!ForgeCore::IsSafeRelativeAssetPath("../secret.json"));
	assert(!ForgeCore::IsSafeRelativeAssetPath("assets/../../secret.json"));
	assert(!ForgeCore::IsSafeRelativeAssetPath("assets\\evil.js"));
	assert(!ForgeCore::IsSafeRelativeAssetPath("C:/Windows/win.ini"));

	// Session filename sanitization
	assert(ForgeCore::SanitizeSessionFilename("My Factory #1 (UHM)!") == "My_Factory_1_UHM");
	assert(ForgeCore::SanitizeSessionFilename("../../../bad") == "bad");
	assert(ForgeCore::SanitizeSessionFilename("   ") == "___");
	assert(ForgeCore::SanitizeSessionFilename("!!!") == "default_session");

	// Satisfactory belt/pipe/fluid unit conversions
	assert(std::abs(ForgeCore::ComputeBeltRatePerMin(120.0) - 60.0) < 1e-6);
	assert(std::abs(ForgeCore::ComputeBeltRatePerMin(2400.0) - 1200.0) < 1e-6);
	assert(std::abs(ForgeCore::ComputePipeRatePerMin(5.0) - 300.0) < 1e-6);
	assert(std::abs(ForgeCore::ComputePipeRatePerMin(10.0) - 600.0) < 1e-6);
	assert(std::abs(ForgeCore::ConvertIngredientAmount(2000, true) - 2.0) < 1e-6);
	assert(std::abs(ForgeCore::ConvertIngredientAmount(4, false) - 4.0) < 1e-6);

	// Logistics role inference
	assert(ForgeCore::InferLogisticsRole("Build_ResourceSink_C", "AWESOME Sink") == "sink_awesome");
	assert(ForgeCore::InferLogisticsRole("Build_ConveyorAttachmentSplitter_C", "Conveyor Splitter") == "splitter");
	assert(ForgeCore::InferLogisticsRole("Build_ConveyorAttachmentSplitterSmart_C", "Smart Splitter") == "priority_splitter");
	assert(ForgeCore::InferLogisticsRole("Build_ConveyorAttachmentMerger_C", "Conveyor Merger") == "merger");
	assert(ForgeCore::InferLogisticsRole("Build_PriorityMerger_C", "Priority Merger") == "priority_merger");
	assert(ForgeCore::InferLogisticsRole("Build_StorageContainerMk1_C", "Storage Container") == "sink_storage");
	assert(ForgeCore::InferLogisticsRole("Build_ConstructorMk1_C", "Constructor") == "");

	std::cout << "[PASS] All ForgeCore C++20 unit tests passed." << std::endl;
	return 0;
}
