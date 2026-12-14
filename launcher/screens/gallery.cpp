// --screen gallery: every widget in its states on one page, for screenshots and for looking at a change to one.
#include "shell.h"

#include <deque>

namespace screens
{
    using namespace render;
    using ui::ButtonStyle;

    void drawGallery(Rect body)
    {
        const Rect r = column(body);
        float y = r.y + px(10);
        {
            const ButtonStyle styles[] = {ButtonStyle::Primary, ButtonStyle::Secondary, ButtonStyle::Ghost, ButtonStyle::Danger};
            const char *names[] = {"Primary", "Secondary", "Ghost", "Danger"};
            ui::ButtonRow row{{r.x, y, r.w, px(ui::kButtonHeight)}};
            for (int i = 0; i < 4; ++i)
                row.left(names[i], styles[i]);
            row.left("Disabled", ButtonStyle::Primary, false);
            y += px(52);
        }
        static bool on = true, off = false;
        static int selected = 0, choice = 0;
        ui::checkbox("#g-on", ui::row(r, y, "A row with a checkbox", "And a line about it", px(40)), on);
        ui::checkbox("#g-off", ui::row(r, y, "Off, with no line", "", px(40)), off);
        ui::dropdown("#g-list", ui::row(r, y, "A dropdown", "Its list lies over the page", px(230), px(40)),
                     {"Standard", "Quick to build", "Fastest game"}, selected);
        for (int i = 0; i < 2; ++i, y += px(52))
            if (ui::choiceRow(i ? "#g-c1" : "#g-c0", {r.x, y, r.w, px(52)}, i ? "Another" : "One of several",
                              i ? "" : "With a line under it", choice == i))
                choice = i;
        y += px(10);
        const ui::Status statuses[] = {ui::Status::Checking, ui::Status::Running, ui::Status::Good,
                                       ui::Status::Warning, ui::Status::Missing, ui::Status::Failed};
        const char *labels[] = {"Checking", "Running", "Good", "Warning", "Missing", "Failed"};
        for (int i = 0; i < 6; ++i)
        {
            const float x = r.x + float(i) * px(104);
            ui::statusMark(ui::id("#g-mark", i), x + px(8), y + px(10), px(8), statuses[i]);
            ui::label(kFontBody, px(theme::kTextSmall), {x + px(24), y, px(80), px(20)}, theme::kDim, labels[i]);
        }
        y += px(36);
        ui::progressBar(ui::id("#g-bar"), {r.x, y, r.w * 0.45f, px(4)}, 0.62f);
        ui::progressBar(ui::id("#g-bar2"), {r.x + r.w * 0.55f, y, r.w * 0.45f, px(4)}, -1);
        y += px(20);
        y += ui::notice({r.x, y, r.w, 0}, theme::kWarn, "Worth a look", "What it is, and what to do about it.") + px(12);
        static std::deque<std::string> log;
        if (log.empty())
            for (int i = 0; i < 80; ++i)
                log.push_back("[build] [" + std::to_string(i * 40) + "/3400] Building CXX object generated/ps2_recomp_" + std::to_string(i) + ".cpp.obj");
        ui::logView(ui::id("#g-log"), {r.x, y, r.w, std::max(px(60), body.bottom() - y - px(16))}, log);
    }
}
