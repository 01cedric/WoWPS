#pragma once
// PS4 loads MPQ archives directly. Metadata is synchronized on the main
// thread. The extractor remains available for explicit offline conversions.

#include <functional>
#include <string>

namespace wowee {
namespace platform {
namespace ps4 {

/// Archives are present under dataRoot()/Data and the extracted tree the
/// client expects (dataRoot()/expansions/<expansion>/manifest.json) is
/// missing or older than the archives. Logs the decision.
bool needsExtraction();

/// Run the extraction in the calling thread. report(stage, progress 0..1)
/// is called from the extractor's worker threads (serialised). Also copies
/// the package's bundled expansion metadata (/app0/Data) beside the output.
/// Returns false when there was nothing to extract or the run failed; the
/// tree that exists afterwards is whatever the run managed.
bool runExtraction(std::function<void(const std::string& stage, float progress)> report);

/// The startup step: if needsExtraction(), run it on a worker thread with
/// the system progress dialog on screen and the system event queue pumped,
/// then return. Fail-safe: any failure is logged and the caller continues
/// with what is on disk. Returns true only when an extraction ran and
/// finished successfully. onProgress is called on the MAIN thread every
/// poll; the application can keep presenting its own loading screen even if
/// the system dialog is unavailable. Call after initSystem and UI setup.
/// Mirror the package's expansion metadata into the data root and log the
/// archive set the client will stream from. No extraction (B4 test 7).
void prepareAssetMetadata();

/// Move the legacy /data/wow_ps/Data to /data/wow_ps/gamefiles/wotlk/Data (rename only, never
/// copies or deletes). Falls back to the legacy path for this run if the rename fails.
/// Call before prepareAssetMetadata().
void migrateLegacyGameFiles();

bool extractAtStartup(std::function<void(const std::string& stage, float progress)> onProgress = {});

} // namespace ps4
} // namespace platform
} // namespace wowee
