// The three script hooks. Each start... starts the plugin on one of them, once.
// Who loads the .asi, and why it may have to start itself: see Hosts.cpp.
#pragma once
#include <string>

struct vise_host_api_v1;
struct shvi_api;

namespace tc {

bool startOnViceHook();
// Without ViceHook's call: registers a script there that starts the plugin after a while, unless a script hook has started
// it, or another copy of it, by then. For any thread.
enum class SelfStart { NoHookYet, Registered, TooOld };
SelfStart startOnViceHookByItself();
bool startOnVise(const vise_host_api_v1* host);
bool startOnShvi(const shvi_api* api);
void stopOnShvi();
bool runsOnViceHook();
bool runsOnVise();
bool runsOnShvi();

constexpr char kName[] = "Time Control";
constexpr char kVersion[] = "1.0.1";

// This module, and the folder TimeControl.ini goes in.
void* thisModule();
std::wstring pluginFolder();

// Two copies of the file can be in one game, and only one may run. BY_HOOK: a script hook started this one; otherwise it
// starts itself, which gives way to any other. False: another copy has the game.
bool claimGame(bool byHook);

// The width of the game's window over its height, for drawing in fractions of it.
float windowAspect();

}  // namespace tc
