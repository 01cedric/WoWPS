#pragma once
// 4.1917 the test builds' stand-in for the generated core/version.hpp (CMake writes the real one from
// include/core/version.hpp.in into the build tree). Add -Itools/tests/stubs/version to compile a source that includes
// it outside CMake - lua_system_api.cpp, auth_screen.cpp, settings_panel.cpp. It declares every name the template
// declares; tools/tests/run_version_stub_tests.sh fails when the two drift apart.

namespace wowee {
namespace core {

inline constexpr const char* kVersion = "test";
inline constexpr const char* kBuildDate = "test";
inline constexpr const char* kVersionString = "test (built test)";

} // namespace core
} // namespace wowee
