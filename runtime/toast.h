#pragma once
// The popup that says an achievement was unlocked (achievements.h): a small
// picture the presenter lays over the top of the game's picture
// (gpu/vulkan/toast_draw.h), faded in, held about four seconds and faded out,
// one at a time in the order they came. Drawn into the window's image, it is
// part of the game's picture: it takes no touch and no click, and sits under
// the Android app's on-screen controls rather than over them.
//
// The picture is made by whoever can draw its texts: the desktop build with
// the system's own fonts (toast_compose.cpp); the Android app with Android's
// text drawing, which has the letters and the right-to-left shaping its 13
// languages need and no font baked into this runtime has
// (AchievementToast.kt, which hands the picture over through
// NativeBridge.nativeShowToast).
#include <chrono>
#include <cstdint>
#include <string>
#include <vector>

namespace toast
{
    // BGRA, straight alpha, rows top to bottom.
    struct Picture
    {
        std::vector<uint8_t> pixels;
        uint32_t width = 0, height = 0;
    };

    constexpr std::chrono::milliseconds kFadeIn{ 250 }, kHold{ 4000 }, kFadeOut{ 500 };

    // Shown after any before it; from any thread. An empty picture is dropped.
    void Show(Picture picture);

    struct Shown
    {
        const Picture* picture = nullptr;   // null: none is up
        uint64_t serial = 0;                // which popup this is: a new one is a new picture
        float opacity = 0;                  // 0 to 1, the fade
    };
    // For the presenter, at each present, on its thread alone: what is up
    // now. The picture stays as it is until the next call.
    Shown Now(std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now());

    // The window's height, which the presenter keeps up to date, and the
    // height a popup is made at for it (a twelfth of it, within limits).
    void SetWindowHeight(uint32_t height);
    uint32_t WindowHeight();
    uint32_t HeightFor(uint32_t windowHeight);

    // The desktop's popup (toast_compose.cpp): a dark box with the
    // achievement's picture at its left (a PNG; none when empty), `header`
    // above and `line` below it, in UTF-8, `height` pixels tall. Empty in a
    // build that draws no text (Android's: the app makes its own).
    Picture Compose(const std::string& header, const std::string& line, const std::vector<uint8_t>& png,
                    uint32_t height);
}
