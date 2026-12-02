#pragma once
// A title's achievements, kept on this machine: there is no Xbox LIVE to keep
// them (docs/achievements.md).
//
// The title says it has earned one by XUserWriteAchievements, which reaches
// XAM as the XGI app's message 0x000B0008 (kernel/xam.cpp), never as an import
// of its own. Each is recorded once, with when, in the game folder's
// achievements/<TitleID>.toml (achievement_store.h), written whole before the
// title hears back; and shown: a popup over the game (toast.h), drawn here on
// the desktop and by the app on Android (android::Achievement).
//
// At each start the title's achievements, their texts in every language it
// has and their pictures are written beside it (names.toml, <id>.png) from its
// own executable's SPA, so the app's Achievements screen and PortZone can list
// them without running the game.
#include <cstdint>
#include <filesystem>

namespace achievements
{
    // With the title's image loaded and the kernel started (kernel::Spa).
    void Start(const std::filesystem::path& gameRoot);

    // The title says the player at controller `user` has earned `id`.
    void Earned(uint32_t user, uint32_t id);
}
