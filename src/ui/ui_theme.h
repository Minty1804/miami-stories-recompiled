// Shared visual theme for the in-game menus (F2 settings, F5 trainer, the weapon / radio wheel): black and Rockstar
// orange, a launcher's look (the player's wish, 2026-12-09: the Rockstar Games Launcher and zro's Ignition launcher as
// the references - colours only, no logo or artwork of theirs), Inter / system UI typography in Regular + SemiBold
// weights, and vector icons.
#pragma once

#include "imgui.h"

#include <cstdint>
#include <string>

namespace ui
{
    namespace palette
    {
        // Named by what they are for, not by their colour.
        constexpr uint32_t kScrim = 0x000000u;      // over the game picture behind the settings window
        constexpr uint32_t kWindow = 0x0C0C0Du;     // the window's body
        constexpr uint32_t kSidebar = 0x000000u;    // the page list
        constexpr uint32_t kSurface = 0x151517u;    // cards (a section's rows, the help panel, the trainer's rows)
        constexpr uint32_t kSurfaceHi = 0x1D1D20u;  // a hovered row / button
        constexpr uint32_t kSurfaceSel = 0x252528u; // the selected row / page
        constexpr uint32_t kField = 0x0E0E10u;      // input fields: keys, choices
        constexpr uint32_t kFieldHi = 0x1B1B1Eu;    // a hovered field
        constexpr uint32_t kBorder = 0x2A2A2Eu;     // card and field borders
        constexpr uint32_t kBorderHi = 0x46464Cu;   // a hovered field's border, key caps
        constexpr uint32_t kDivider = 0x202023u;    // hairlines between rows

        constexpr uint32_t kText = 0xFFFFFFu;       // headings, labels
        constexpr uint32_t kTextBody = 0xC9C9CEu;   // values, help text
        constexpr uint32_t kTextMuted = 0x8B8C92u;  // captions, idle pages, hints
        constexpr uint32_t kTextFaint = 0x5C5D63u;  // disabled

        constexpr uint32_t kAccent = 0xFFAB00u;     // Rockstar orange (the logo's yellow-orange, Pantone 137 C)
        constexpr uint32_t kAccentHi = 0xFFC03Fu;   // hovered
        constexpr uint32_t kAccentLo = 0xD98F00u;   // pressed
        constexpr uint32_t kOnAccent = 0x000000u;   // text and marks on the accent

        constexpr uint32_t kTrack = 0x38393Eu;      // a slider's empty track, a switch that is off
        constexpr uint32_t kTrackHi = 0x4A4B51u;    // hovered
        constexpr uint32_t kKnob = 0xFFFFFFu;       // a switch's / slider's knob
        constexpr uint32_t kKnobOff = 0xA9AAB0u;    // a switch's knob when off

        constexpr uint32_t kGood = 0x5FD982u;       // the trainer's ON
        constexpr uint32_t kBad = 0xFF6A5Eu;        // the trainer's OFF, a refused key
        constexpr uint32_t kDanger = 0xC8322Du;     // a destructive button waiting for its second click
        constexpr uint32_t kDangerText = 0xFF8A7Fu;

        inline ImVec4 rgba(uint32_t hex, float a = 1.0f)
        {
            return ImVec4(((hex >> 16) & 0xFFu) / 255.0f, ((hex >> 8) & 0xFFu) / 255.0f, (hex & 0xFFu) / 255.0f, a);
        }

        inline ImU32 u32(uint32_t hex, float a = 1.0f)
        {
            const int alpha = a <= 0.0f ? 0 : (a >= 1.0f ? 255 : static_cast<int>(a * 255.0f + 0.5f));
            return IM_COL32((hex >> 16) & 0xFFu, (hex >> 8) & 0xFFu, hex & 0xFFu, alpha);
        }
    }

    // Loads Inter (or the system UI font fallback) in Regular and SemiBold weights. Call once after
    // ImGui::CreateContext() and before the first ImGui::NewFrame().
    void initTheme();

    // Regular (400) and SemiBold (600) fonts; fall back to ImGui's default font if no TTF was found.
    ImFont *fontRegular();
    ImFont *fontSemibold();

    // A thin chevron (< or >).
    void drawChevron(ImDrawList *dl, ImVec2 center, bool rightDir, float scale, ImU32 col);

    // Text with extra space between its letters (captions in capitals); returns its width.
    float drawTracked(ImDrawList *dl, ImFont *font, float size, ImVec2 at, ImU32 col, const char *text, float tracking);
    float trackedWidth(ImFont *font, float size, const char *text, float tracking);

    // Vector icon for a settings page (Display, Graphics, World, Game, Audio, Keyboard, Gamepad, Mods, Advanced, ...).
    void drawPageIcon(ImDrawList *dl, const std::string &page, ImVec2 center, float size, ImU32 col);
}
