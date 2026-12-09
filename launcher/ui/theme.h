// The look (the player's wish, 2026-12-09: as the game's F2 menu - the Rockstar Games Launcher's black and Rockstar
// orange): Rockstar orange (#FFAB00, the logo's yellow-orange) for the thing to do, with black on it, on black (dark)
// or on white and warm greys (light); green for done, yellow and red for attention, and nothing else. Which of the two
// follows Windows' app mode unless the player picks one (Settings). Every colour the UI draws comes from here; sizes
// are logical units. The names say what a colour is for (the game's menus do the same, src/ui/ui_theme.h).
#pragma once

#include "core/math.h"

namespace theme
{
    using core::Color;
    using core::rgb;

    struct Palette
    {
        // surfaces, back to front
        Color night;      // behind everything
        Color base;       // sheets, drawers
        Color surface;    // cards
        Color surfaceHi;  // hovered cards, controls
        Color surfaceTop; // what sits on controls
        // text
        Color text, dim, faint;
        // signal colours
        Color accent;   // the primary: the thing to do, the selection
        Color accentHi; // its gradients' lighter end
        Color onAccent; // text and marks on the accent
        Color good, warn, bad;
        // what is laid over surfaces at an alpha: hover tints, hairlines, dividers (its own alpha scales them)
        Color ink;
        Color shadow; // its alpha scales every shadow
        Color scrim;  // behind dialogs and sheets
        // particular fills
        Color errorFill, doneFill;                     // a failure's card, a finished task's card
        Color dangerFill, dangerFillHi, dangerText;    // the danger button
        Color logFill;                                 // the log's well
        Color well, wellBottom, wellGlow, wellGlowBottom; // the disc drop zone, idle and with a file over it
        Color sky, sea;                                // the backdrop's top and its sea
        Color horizon;                                 // the sky's glow at the horizon
        Color skyline, cloud, lights;                  // silhouettes (towers), cloud streaks, lit windows
        Color contrail;                                // jet trails, lit by the low sun
    };

    inline constexpr Palette kDarkPalette{
        .night = rgb(0x000000),
        .base = rgb(0x0C0C0D),
        .surface = rgb(0x151517),
        .surfaceHi = rgb(0x1D1D20),
        .surfaceTop = rgb(0x2A2A2E),
        .text = rgb(0xFFFFFF),
        .dim = rgb(0xA9AAB0),
        .faint = rgb(0x6C6D73),
        .accent = rgb(0xFFAB00),
        .accentHi = rgb(0xFFC23F),
        .onAccent = rgb(0x000000),
        .good = rgb(0x5FD982),
        .warn = rgb(0xF5D547),
        .bad = rgb(0xFF6A5E),
        .ink = rgb(0xFFFFFF),
        .shadow = rgb(0x000000),
        .scrim = rgb(0x000000, 190),
        .errorFill = rgb(0x251312),
        .doneFill = rgb(0x112016),
        .dangerFill = rgb(0x3A1A17),
        .dangerFillHi = rgb(0x4A201C),
        .dangerText = rgb(0xFFB8AF),
        .logFill = rgb(0x08080A),
        .well = rgb(0x121214),
        .wellBottom = rgb(0x0D0D0F),
        .wellGlow = rgb(0x2A1E05),
        .wellGlowBottom = rgb(0x1F1604),
        .sky = rgb(0x110B03),
        .sea = rgb(0x0B0803),
        .horizon = rgb(0x3D2406),
        .skyline = rgb(0x070604),
        .cloud = rgb(0x1E1507),
        .lights = rgb(0xFFD58A),
        .contrail = rgb(0xFFDCA8),
    };

    inline constexpr Palette kLightPalette{
        .night = rgb(0xF6F5F2),
        .base = rgb(0xFFFFFF),
        .surface = rgb(0xFFFFFF),
        .surfaceHi = rgb(0xF4F1EA),
        .surfaceTop = rgb(0xEAE4D8),
        .text = rgb(0x141414),
        .dim = rgb(0x5E5D59),
        .faint = rgb(0x9A9893),
        .accent = rgb(0xE59400), // a shade darker than the dark palette's: it reads on white
        .accentHi = rgb(0xFFAB00),
        .onAccent = rgb(0x000000),
        .good = rgb(0x15964A),
        .warn = rgb(0xA87400),
        .bad = rgb(0xD6334A),
        .ink = rgb(0x2A1E0A, 200),
        .shadow = rgb(0x5A3A00, 70),
        .scrim = rgb(0xF6F5F2, 160), // light: the content behind washes out
        .errorFill = rgb(0xFFF0F0),
        .doneFill = rgb(0xEDF8F1),
        .dangerFill = rgb(0xFFE4E2),
        .dangerFillHi = rgb(0xFFD5D1),
        .dangerText = rgb(0xB0243A),
        .logFill = rgb(0xFBFAF7),
        .well = rgb(0xFFFFFF),
        .wellBottom = rgb(0xFBF8F1),
        .wellGlow = rgb(0xFFF2D6),
        .wellGlowBottom = rgb(0xFFE6B5),
        .sky = rgb(0xFFE6B8),
        .sea = rgb(0xFFF1D9),
        .horizon = rgb(0xFFC766),
        .skyline = rgb(0xB8740F),
        .cloud = rgb(0xFFFBF2),
        .lights = rgb(0xFFF5DC),
        .contrail = rgb(0xFFFFFF),
    };

    // the palette in use: between the two while it changes (apply)
    inline Palette current = kDarkPalette;
    inline float darkness = 1; // 1 dark, 0 light

    // every colour, blended: 0 is light, 1 is dark
    inline void apply(float dark)
    {
        static_assert(sizeof(Palette) % sizeof(Color) == 0);
        constexpr int n = int(sizeof(Palette) / sizeof(Color));
        const Color *a = reinterpret_cast<const Color *>(&kLightPalette);
        const Color *b = reinterpret_cast<const Color *>(&kDarkPalette);
        Color *out = reinterpret_cast<Color *>(&current);
        for (int i = 0; i < n; ++i)
            out[i] = core::mix(a[i], b[i], dark);
        darkness = dark;
    }

    // the names the UI draws with
    inline Color &kNight = current.night;
    inline Color &kBase = current.base;
    inline Color &kSurface = current.surface;
    inline Color &kSurfaceHi = current.surfaceHi;
    inline Color &kSurfaceTop = current.surfaceTop;
    inline Color &kText = current.text;
    inline Color &kDim = current.dim;
    inline Color &kFaint = current.faint;
    inline Color &kAccent = current.accent;
    inline Color &kAccentHi = current.accentHi;
    inline Color &kOnAccent = current.onAccent;
    inline Color &kGood = current.good;
    inline Color &kWarn = current.warn;
    inline Color &kBad = current.bad;
    inline Color &kScrim = current.scrim;
    inline Color &kErrorFill = current.errorFill;
    inline Color &kDoneFill = current.doneFill;
    inline Color &kDangerFill = current.dangerFill;
    inline Color &kDangerFillHi = current.dangerFillHi;
    inline Color &kDangerText = current.dangerText;
    inline Color &kLogFill = current.logFill;
    inline Color &kWell = current.well;
    inline Color &kWellBottom = current.wellBottom;
    inline Color &kWellGlow = current.wellGlow;
    inline Color &kWellGlowBottom = current.wellGlowBottom;
    inline Color &kSky = current.sky;
    inline Color &kSea = current.sea;
    inline Color &kHorizon = current.horizon;
    inline Color &kSkyline = current.skyline;
    inline Color &kCloud = current.cloud;
    inline Color &kLights = current.lights;
    inline Color &kContrail = current.contrail;

    // a tint over a surface (white on dark, a deep warm brown on light)
    inline Color ink(float a) { return core::withAlpha(current.ink, a * core::alphaOf(current.ink)); }
    // a shadow's colour at strength a (light mode's are softer and warmer)
    inline Color shade(float a) { return core::withAlpha(current.shadow, a * core::alphaOf(current.shadow)); }

    // type sizes
    constexpr float kWordmark = 46;
    constexpr float kTitle = 30;
    constexpr float kHeading = 19;
    constexpr float kBody = 14.5f;
    constexpr float kSmall = 13;
    constexpr float kEyebrow = 11.5f;

    // shape
    constexpr float kRadius = 12;      // cards
    constexpr float kRadiusSmall = 8;  // buttons, controls
    constexpr float kTitleBar = 44;

    // the icons render/icons.cpp draws (their Segoe Fluent Icons code points, kept as identifiers)
    namespace icon
    {
        constexpr char32_t kPlay = 0xE768;
        constexpr char32_t kSettings = 0xE713;
        constexpr char32_t kHelp = 0xE897;
        constexpr char32_t kSave = 0xE74E;
        constexpr char32_t kFolder = 0xED25;   // an open folder
        constexpr char32_t kOpenFile = 0xE8E5; // a page with an arrow: choosing a file
        constexpr char32_t kDisc = 0xE958;
        constexpr char32_t kDownload = 0xE896;
        constexpr char32_t kRefresh = 0xE72C;
        constexpr char32_t kMinimize = 0xE921;
        constexpr char32_t kMaximize = 0xE922;
        constexpr char32_t kRestore = 0xE923;
        constexpr char32_t kClose = 0xE8BB;
        constexpr char32_t kCheck = 0xE73E;
        constexpr char32_t kCancel = 0xE711;
        constexpr char32_t kWarning = 0xE7BA;
        constexpr char32_t kInfo = 0xE946;
        constexpr char32_t kBack = 0xE72B;
        constexpr char32_t kChevronRight = 0xE76C;
        constexpr char32_t kChevronDown = 0xE70D;
        constexpr char32_t kDocument = 0xE8A5;
        constexpr char32_t kRepair = 0xE90F;
        constexpr char32_t kCode = 0xE943;
        constexpr char32_t kChip = 0xE950;
        constexpr char32_t kClock = 0xE823;
        constexpr char32_t kSync = 0xE895;
        constexpr char32_t kLink = 0xE71B;
        constexpr char32_t kUndo = 0xE7A7;
        constexpr char32_t kBug = 0xEBE8;
        constexpr char32_t kDrive = 0xEDA2;
        constexpr char32_t kOpen = 0xE8A7; // open in new window
        constexpr char32_t kList = 0xEA37;
        constexpr char32_t kGame = 0xE7FC;
        constexpr char32_t kStop = 0xE71A;
    }
}
