// The widgets the screens are made of. Each draws itself in its rectangle and animates by itself (hover, press, focus);
// they take logical sizes through ui::px and colours from theme.h.
#pragma once

#include "render/font.h"
#include "ui/ui.h"

#include <deque>
#include <string>
#include <string_view>
#include <vector>

namespace ui
{
    enum class ButtonStyle
    {
        Primary,   // solid orange: the one thing to do next
        Secondary, // an outline
        Ghost,     // text alone
        Danger,    // a red outline
    };

    // ---- text -----------------------------------------------------------------------------------------------------
    enum class Align
    {
        Left,
        Centre,
        Right
    };
    // one line, vertically centred in r, cut with an ellipsis when too long
    void label(render::Font font, float size, Rect r, Color color, std::string_view text, Align align = Align::Left);
    // wrapped at r.w from r.y down; returns the height used
    float paragraph(render::Font font, float size, Rect r, Color color, std::string_view text, float lineHeight = 1.45f);
    float paragraphHeight(render::Font font, float size, float width, std::string_view text, float lineHeight = 1.45f);
    // spaced capitals (buttons, tags, the pages along the top), vertically centred in r. The text in any case
    void caps(float size, Rect r, Color color, std::string_view text, Align align = Align::Left);
    float capsWidth(float size, std::string_view text);

    // ---- controls -------------------------------------------------------------------------------------------------
    constexpr float kButtonHeight = 38;
    float buttonWidth(std::string_view label, ButtonStyle style = ButtonStyle::Secondary, float size = 0);
    // size: of the text (0: the usual)
    bool button(std::string_view label, Rect r, ButtonStyle style = ButtonStyle::Secondary, bool enabled = true, float size = 0);

    // buttons side by side in a rectangle, from its left or its right end
    struct ButtonRow
    {
        Rect r;
        bool first = true; // a ghost first on the left lines its text up with the rectangle

        bool left(std::string_view label, ButtonStyle style = ButtonStyle::Secondary, bool enabled = true);
        bool right(std::string_view label, ButtonStyle style = ButtonStyle::Secondary, bool enabled = true);
    };

    // a square, filled with orange when on, at the right of r; all of r takes the click
    bool checkbox(std::string_view idLabel, Rect r, bool &value, bool enabled = true);
    // the same square beside a name and a line under it: one of several
    bool choiceRow(std::string_view idLabel, Rect r, std::string_view title, std::string_view detail, bool selected,
                   bool enabled = true);
    // the choice in a box; clicking opens the list over the page
    bool dropdown(std::string_view idLabel, Rect r, const std::vector<std::string> &options, int &selected, bool enabled = true);
    bool closeDropdown(); // Escape: true when a list was open

    // ---- rows -----------------------------------------------------------------------------------------------------
    // a setting: its name, a line about it, room for a control on the right, a thin line under it. Moves y past it;
    // returns the rectangle of the control (as high as the row, or `height` centred in it)
    Rect row(Rect r, float &y, std::string_view title, std::string_view detail = {}, float controlWidth = 0, float height = 0,
             Color detailColor = 0);
    float rowHeight(float width, std::string_view detail, float controlWidth = 0);

    // ---- marks ----------------------------------------------------------------------------------------------------
    void spinner(float cx, float cy, float radius, Color color, float thickness);
    void checkMark(float cx, float cy, float size, Color color, float thickness, float progress = 1);
    void crossMark(float cx, float cy, float size, Color color, float thickness, float progress = 1);

    enum class Status
    {
        Checking,
        Good,
        Warning,
        Missing,
        Failed,
        Running,
    };
    // a small mark that changes with the state: a spinner, a check that draws itself, a cross, an empty ring
    void statusMark(Id id, float cx, float cy, float radius, Status status);

    // something wrong (red) or worth a look (yellow): a coloured edge, a title and what to do. Returns its height
    float notice(Rect r, Color color, std::string_view title, std::string_view text);

    // value 0..1 eased toward; negative: indeterminate (a sliding band)
    void progressBar(Id id, Rect r, float value);
    // a number whose digits roll like an odometer when it changes; returns its width
    float rollingNumber(Id id, render::Font font, float size, float x, float baseline, Color color, int value);

    // ---- scrolling ------------------------------------------------------------------------------------------------
    // content between begin and end is drawn at view.y - offset; end() takes the content's bottom (in content
    // coordinates, as drawn) to know how far it can scroll, and draws a scrollbar that shows while it matters
    float beginScroll(Id id, Rect view, bool followEnd = false); // followEnd: stays at the end while it is there (logs)
    void endScroll(Id id, float contentBottom);
    void scrollToEnd(Id id);
    bool scrolledToEnd(Id id);
    std::string_view shownText(std::string_view label); // the part of a label before "##"

    // a monospace log, only its visible lines drawn; follows the end while it is there
    void logView(Id id, Rect r, const std::deque<std::string> &lines);
}
