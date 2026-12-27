#pragma once
#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <functional>
#include <istream>
#include <limits>
#include <ostream>
#include <queue>
#include <string>
#include <utility>
#include <vector>

namespace city {
struct Settings {
    int quality = 0;      // low by default on older graphics cards
    int fps = 30;
    bool fullscreen = false;
    int windowPreset = 1; // 800x600 / 960x540 / 1280x720
    bool fpsCounter = false;
    int mouseSensitivity = 100;
    int audioVolume = 75;
    int radioVolume = 60;
    bool radioEnabled = true;
};
inline Settings readSettings(std::istream& input) {
    Settings s;
    std::string line;
    while (std::getline(input, line)) {
        const auto sep = line.find('=');
        if (sep == std::string::npos) continue;
        const auto key = line.substr(0, sep);
        auto value = line.substr(sep + 1);
        if (!value.empty() && value.back() == '\r') value.pop_back();
        int n = 0;
        const auto result = std::from_chars(value.data(), value.data() + value.size(), n);
        if (result.ec != std::errc{} || result.ptr != value.data() + value.size()) continue;
        if (key == "quality" && n >= 0 && n <= 2) s.quality = n;
        else if (key == "fps" && (n == 30 || n == 60 || n == 120)) s.fps = n;
        else if (key == "window_preset" && n >= 0 && n <= 2) s.windowPreset = n;
        else if (key == "fullscreen" && (n == 0 || n == 1)) s.fullscreen = n != 0;
        else if (key == "fps_counter" && (n == 0 || n == 1)) s.fpsCounter = n != 0;
        else if (key == "mouse_sensitivity" && n >= 50 && n <= 200) s.mouseSensitivity = n;
        else if (key == "audio_volume" && n >= 0 && n <= 100) s.audioVolume = n;
        else if (key == "radio_volume" && n >= 0 && n <= 100) s.radioVolume = n;
        else if (key == "radio_enabled" && (n == 0 || n == 1)) s.radioEnabled = n != 0;
    }
    return s;
}
inline void writeSettings(std::ostream& out, const Settings& s) {
    out << "quality=" << s.quality << "\nfps=" << s.fps
        << "\nwindow_preset=" << s.windowPreset << "\nfullscreen=" << int(s.fullscreen) << "\nfps_counter=" << int(s.fpsCounter)
        << "\nmouse_sensitivity=" << s.mouseSensitivity << "\naudio_volume=" << s.audioVolume << "\nradio_volume=" << s.radioVolume << "\nradio_enabled=" << int(s.radioEnabled) << '\n';
}
inline std::pair<int,int> windowDimensions(int preset) {
    switch(preset) {
        case 0:return {800,600};
        case 2:return {1280,720};
        default:return {960,540};
    }
}
inline void lowSpec(Settings& s) {
    s.quality=0; s.fps=30; s.fullscreen=false; s.windowPreset=1; s.fpsCounter=true;
}
// The rendering profile NEVER changes traffic, collisions, route graph or simulation state.
inline float detailScale(int quality) { return quality<=0?.42f:quality==1?.82f:1.f; }
struct RoadLink { int to; float length; };
using Graph = std::vector<std::vector<RoadLink>>;
struct Route {
    std::vector<int> nodes;
    float length = 0;
};
inline Route shortestRoute(const Graph& graph, int start, int end) {
    const int count = static_cast<int>(graph.size());
    if (start < 0 || end < 0 || start >= count || end >= count) return {};
    std::vector<float> dist(count, std::numeric_limits<float>::infinity());
    std::vector<int> prev(count, -1);
    using QueueItem = std::pair<float, int>;
    std::priority_queue<QueueItem, std::vector<QueueItem>, std::greater<QueueItem>> queue;
    dist[start] = 0; queue.push({0, start});
    while (!queue.empty()) {
        auto [cost, u] = queue.top(); queue.pop();
        if (cost != dist[u]) continue;
        if (u == end) break;
        for (auto link : graph[u]) {
            if (link.to < 0 || link.to >= count || !std::isfinite(link.length) || link.length < 0) continue;
            const float next = cost + link.length;
            if (next < dist[link.to]) {
                dist[link.to] = next; prev[link.to] = u;
                queue.push({next, link.to});
            }
        }
    }
    if (!std::isfinite(dist[end])) return {};
    Route route;
    route.length = dist[end];
    for (int u = end; u != -1; u = prev[u]) route.nodes.push_back(u);
    std::reverse(route.nodes.begin(), route.nodes.end());
    return route;
}
struct MapRect { float x, y, w, h; };
inline MapRect fitMap(float screenW, float screenH, float mapW, float mapH) {
    const float scale = std::max(0.01f, std::min((screenW - 48.f)/mapW, (screenH - 134.f)/mapH));
    const float w = mapW * scale, h = mapH * scale;
    return {(screenW-w)/2.f, (screenH-h)/2.f, w, h};
}
inline bool mapContains(MapRect r, float x, float y) {
    return x >= r.x && x <= r.x+r.w && y >= r.y && y <= r.y+r.h;
}
// Do not overwrite any previously saved picture or video after a restart.
template<class Exists>
std::string nextCaptureName(int& counter, const char* kind, const char* extension, Exists exists) {
    for (int attempts = 0; attempts < 100000 && counter < 999999; ++attempts) {
        char file[96];
        std::snprintf(file, sizeof(file), "GTA_Lipetsk_%s_%03d.%s", kind, ++counter, extension);
        if (!exists(file)) return file;
    }
    return {};
}
inline int courierReward(float routeLength) {
    if (!std::isfinite(routeLength)) return 0;
    return 250 + static_cast<int>(std::clamp(routeLength, 0.f, 1000.f)*0.65f);
}
} // namespace city
