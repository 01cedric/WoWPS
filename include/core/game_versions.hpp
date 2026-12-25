#pragma once
#include <string>
#include <string_view>
#include <cstddef>

namespace wowee::core {

struct GameVersionInfo {
    const char* id;       // folder name below data/
    const char* title;    // shown on the case
    bool implemented;     // the ONE table that says what is playable
};

inline constexpr GameVersionInfo kGameVersions[] = {
    {"vanilla", "Vanilla", false},
    {"classic", "Classic", false},
    {"tbc", "The Burning Crusade", false},
    {"tbc_anniversary", "TBC Anniversary", false},
    {"wotlk", "Wrath of the Lich King", true},
    {"forever", "WoW Forever", false},
    {"retail", "Retail", false},
};
inline constexpr size_t kGameVersionCount = sizeof(kGameVersions) / sizeof(kGameVersions[0]);

// Storage detection is independent of the compatibility / playability flag.
enum class ClientStorage : unsigned char { Checking, Missing, Unknown, MPQ, CASC, Mixed };
ClientStorage probeClientStorage(const std::string& directory);
// A version string is only a diagnostic hint. Never select an expansion from it.
enum class BuildState : unsigned char { Missing, Invalid, Inactive, Different, Matches, NotListed, Previous, VersionOnly, WrongFlavor, InvalidFlavor, Conflicting };
struct ClientProbe {
    ClientStorage storage = ClientStorage::Checking;
    BuildState build = BuildState::Missing;
};
const char* clientProduct(std::string_view id);
const char* expectedClientBuild(std::string_view id);
ClientProbe probeClient(std::string_view id, const std::string& dataDir);
const char* clientProbeStatus(std::string_view id, ClientProbe probe);
bool isImplemented(std::string_view id);
/// Chosen version (default "wotlk"); set by the selection screen.
const std::string& chosenGameVersion();
void setChosenGameVersion(std::string_view id);
/// User game files folder of a version: "/data/wow_ps/gamefiles/<id>/Data" on PS4 builds.
std::string gameFilesDir(std::string_view id);
/// Classic and Forever can share gamefiles/shared/Data if their own directory is absent.
std::string clientDataDir(std::string_view id);
std::string dataRootFor(std::string_view id, const std::string& existingRoot);

}  // namespace wowee::core
