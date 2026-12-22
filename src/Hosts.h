// The three script hooks. Each start... starts the plugin on one of them, once.
#pragma once
#include <string>

struct vise_host_api_v1;
struct shvi_api;

namespace tc {

bool startOnViceHook();
bool startOnVise(const vise_host_api_v1* host);
bool startOnShvi(const shvi_api* api);
void stopOnShvi();
bool runsOnViceHook();
bool runsOnVise();
bool runsOnShvi();

constexpr char kName[] = "Time Control";
constexpr char kVersion[] = "1.0.0";

// This module, and the folder TimeControl.ini goes in.
void* thisModule();
std::wstring pluginFolder();

// The width of the game's window over its height, for drawing in fractions of it.
float windowAspect();

}  // namespace tc
