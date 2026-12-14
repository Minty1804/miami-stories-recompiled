// The look (the player's wish, 2026-12-14: the Rockstar Games Launcher's plain one): flat dark greys, white text, thin
// lines between rows, and Rockstar orange (#FFAB00) only for the thing to do and the thing selected. No gradients, no
// shadows, no pictures. Light or dark follows Windows' app mode unless the player picks one (Settings). Every colour the
// UI draws comes from here; sizes are logical units. The names say what a colour is for.
#pragma once

#include "core/math.h"

namespace theme
{
    using core::Color;
    using core::rgb;

    struct Palette
    {
        Color body;    // the page
        Color side;    // the sidebar
        Color raised;  // what lies over a page: lists, dialogs, toasts, tooltips
        Color well;    // the log's background
        Color text, dim, faint;
        Color accent;   // the thing to do, the selection
        Color onAccent; // text on it
        Color good, warn, bad;
        Color ink;   // laid over surfaces at an alpha: hover tints, lines
        Color scrim; // behind dialogs
    };

    inline constexpr Palette kDarkPalette{
        .body = rgb(0x131418),
        .side = rgb(0x1E1F23),
        .raised = rgb(0x26272C),
        .well = rgb(0x0D0E11),
        .text = rgb(0xFFFFFF),
        .dim = rgb(0xA0A1A7),
        .faint = rgb(0x77787E),
        .accent = rgb(0xFFAB00),
        .onAccent = rgb(0x000000),
        .good = rgb(0x5FD982),
        .warn = rgb(0xF5D547),
        .bad = rgb(0xFF6A5E),
        .ink = rgb(0xFFFFFF),
        .scrim = rgb(0x000000, 170),
    };

    inline constexpr Palette kLightPalette{
        .body = rgb(0xFFFFFF),
        .side = rgb(0xF1F1F2),
        .raised = rgb(0xFFFFFF),
        .well = rgb(0xF7F7F8),
        .text = rgb(0x131418),
        .dim = rgb(0x5C5D63),
        .faint = rgb(0x85868C),
        .accent = rgb(0xF09E00), // a shade darker than the dark palette's: it reads on white
        .onAccent = rgb(0x000000),
        .good = rgb(0x15964A),
        .warn = rgb(0xA87400),
        .bad = rgb(0xD6334A),
        .ink = rgb(0x131418),
        .scrim = rgb(0x131418, 110),
    };

    // the palette in use: between the two while it changes (apply)
    inline Palette current = kDarkPalette;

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
    }

    // the names the UI draws with
    inline Color &kPage = current.body;
    inline Color &kSide = current.side;
    inline Color &kRaised = current.raised;
    inline Color &kWell = current.well;
    inline Color &kText = current.text;
    inline Color &kDim = current.dim;
    inline Color &kFaint = current.faint;
    inline Color &kAccent = current.accent;
    inline Color &kOnAccent = current.onAccent;
    inline Color &kGood = current.good;
    inline Color &kWarn = current.warn;
    inline Color &kBad = current.bad;
    inline Color &kScrim = current.scrim;

    // a tint over a surface (white on dark, near-black on light)
    inline Color ink(float a) { return core::withAlpha(current.ink, a * core::alphaOf(current.ink)); }
    // the line between rows, and around controls
    inline Color divider() { return ink(0.17f); }
    inline Color border() { return ink(0.42f); }

    // type sizes
    constexpr float kTextName = 50;   // the game's name on Home, the percentage
    constexpr float kTextTitle = 25;  // a page's title
    constexpr float kTextRow = 15.5f; // a row's name
    constexpr float kTextBody = 14;   // the line under it, paragraphs
    constexpr float kTextSmall = 13;
    constexpr float kTextCaps = 12;   // buttons and tags, in capitals
    constexpr float kTextNav = 14.5f; // the pages along the top

    // the frame
    constexpr float kRadius = 2;        // the little that corners have
    constexpr float kSidebar = 236;     // the sidebar's width
    constexpr float kHeader = 92;       // the pages' row, the window's buttons above it: drags the window
    constexpr float kWindowButtons = 32;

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
