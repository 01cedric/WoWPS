#pragma once
#include <chrono>
#include <string_view>

namespace wowee::audio {
enum class UiAlert { None, Level, Achievement };

inline UiAlert classifyAlert(std::string_view path) {
    const auto pos = path.find_last_of("/\\");
    if (pos != path.npos) path.remove_prefix(pos + 1);
    char name[96];
    unsigned n = 0;
    for (char c : path) {
        if (n == sizeof(name)) break;
        if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
        if (c >= 'a' && c <= 'z') name[n++] = c;
    }
    const std::string_view key(name,n);
    if (key.find("levelup") != key.npos) return UiAlert::Level;
    if (key.find("achievement") != key.npos) return UiAlert::Achievement;
    return UiAlert::None;
}

inline auto& lastUiAlert(UiAlert kind) {
    static thread_local std::chrono::steady_clock::time_point level, achievement;
    return kind == UiAlert::Level ? level : achievement;
}

// Both FrameXML and local gameplay can announce a single reward.
template<class Play>
bool playUiSample(std::string_view path, float volume, Play play) {
    const auto kind = classifyAlert(path);
    if (kind == UiAlert::None) return play(volume);
    const auto now = std::chrono::steady_clock::now();
    auto& last = lastUiAlert(kind);
    if (last.time_since_epoch().count() && now - last < std::chrono::milliseconds(400)) return true;
    if (!play(volume * (kind == UiAlert::Level ? 0.35f : 0.30f))) return false;
    last = now;
    return true;
}
}
