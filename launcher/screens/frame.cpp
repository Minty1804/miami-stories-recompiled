// What stays around every page: the window's buttons (the window has no Windows frame), the pages along the top, and the
// sidebar - the name and version, then the page's entries, the one shown marked by an orange bar at the window's edge.
// It tells the platform where the caption is, so dragging, double-click, snapping and the system menu stay Windows' own.
// macOS: its own traffic lights stay (top left), so none are drawn here.
#include "shell.h"

#include "platform/platform.h"

#include <cmath>

namespace screens
{
    using namespace render;
    using core::mix;
    using core::withAlpha;
    using core::rgb;

    namespace
    {
        bool windowButton(std::string_view idLabel, char32_t icon, Rect r, bool close)
        {
            const ui::Interaction in = ui::interact(ui::id(idLabel), r, false);
            const float hover = in.w->hover;
            rect(r, close ? withAlpha(rgb(0xC42B1C), hover * (1.0f - 0.25f * in.w->press)) : theme::ink(0.07f * hover + 0.05f * in.w->press));
            const Color c = mix(theme::kDim, close ? rgb(0xFFFFFF) : theme::kText, hover);
            drawIcon(kFontIcons, px(10), r.cx(), r.cy(), platform::window.focused ? c : theme::kFaint, icon);
            return in.clicked;
        }

        // an orange dot: something waits on that page
        void dot(float x, float cy) { circle(x, cy, px(3), theme::kAccent); }

        void pages(Rect row, std::vector<Rect> &hits)
        {
            App &app = *shell.app;
            struct Entry
            {
                const char *text;
                Page page;
                bool waits;
            };
            const bool update = app.updateInfo["newer"].boolean() || !app.updatedTo.empty();
            const bool running = app.task && takesOver(*app.task);
            const Entry entries[] = {{"Game", Page::Game, running && shell.page != Page::Game},
                                     {"Saves", Page::Saves, false},
                                     {"Settings", Page::Settings, update && shell.page != Page::Settings},
                                     {"Help", Page::Help, false}};
            const float size = px(theme::kTextNav), gap = px(44);
            float x = row.right();
            for (const Entry &e : entries)
                x -= ui::capsWidth(size, e.text) + (e.page == Page::Help ? 0 : gap);
            for (const Entry &e : entries)
            {
                const float w = ui::capsWidth(size, e.text);
                const Rect hit{x - px(12), row.y, w + px(24), row.h};
                hits.push_back(hit);
                const ui::Interaction in = ui::interact(ui::id(e.text), hit, true);
                const bool active = shell.page == e.page;
                ui::caps(size, {x, row.y, w, row.h}, active ? theme::kText : mix(theme::kFaint, theme::kText, in.w->hover), e.text);
                if (e.waits)
                    dot(x + w + px(9), row.cy() - px(6));
                if (in.w->focus > 0.01f)
                    outline(hit, withAlpha(theme::kAccent, in.w->focus), px(2), px(theme::kRadius));
                if (in.clicked)
                    openPage(e.page);
                x += w + gap;
            }
        }

        struct Item
        {
            std::string text;
            bool selected = false, enabled = true, waits = false;
            int step = -1; // its state at the right end
        };

        // a heading and its entries; returns the one clicked, or -1
        int group(Rect bar, float &y, std::string_view heading, const std::vector<Item> &items)
        {
            const float x = bar.x + px(34), w = bar.w - px(34) - px(20);
            ui::label(kFontSemibold, px(14), {x, y, w, px(24)}, theme::kText, heading);
            y += px(34);
            int clicked = -1;
            for (size_t i = 0; i < items.size(); ++i)
            {
                const Item &item = items[i];
                const Rect r{bar.x, y, bar.w, px(32)};
                const ui::Interaction in = ui::interact(ui::id(item.text), r, true, item.enabled);
                if (in.clicked)
                    clicked = int(i);
                if (item.selected)
                    rect({bar.x, r.y + px(2), px(3), r.h - px(4)}, theme::kAccent);
                const Color c = item.selected ? theme::kText : !item.enabled ? withAlpha(theme::kFaint, 0.55f) : mix(theme::kDim, theme::kText, in.w->hover);
                const float textW = std::min(measure(kFontSemibold, px(12.5f), item.text), w - px(26));
                ui::label(kFontSemibold, px(12.5f), {x, r.y, w - px(26), r.h}, c, item.text);
                if (item.step >= 0)
                    ui::statusMark(ui::id("#mark", item.step), bar.right() - px(28), r.cy(), px(6.5f), stepStatus(*shell.app, item.step));
                if (item.waits)
                    dot(x + textW + px(10), r.cy());
                if (in.w->focus > 0.01f)
                    outline(r.inset(px(8), 0), withAlpha(theme::kAccent, in.w->focus), px(2), px(theme::kRadius));
                y += r.h;
            }
            y += px(26);
            return clicked;
        }

        void sidebar(Rect bar)
        {
            App &app = *shell.app;
            rect(bar, theme::kSide);
#if defined(__APPLE__)
            float y = bar.y + px(48); // under the traffic lights
#else
            float y = bar.y + px(30);
#endif
            const float x = bar.x + px(34), w = bar.w - px(48);
            ui::label(kFontSemibold, px(theme::kTextRow), {x, y, w, px(20)}, theme::kText, "Miami Stories");
            ui::label(kFontBody, px(12), {x, y + px(20), w, px(18)}, theme::kFaint, "Recompiled " + app.sourceVersion);

            y = bar.y + px(120);
            if (shell.page != Page::Game)
            {
                const auto &names = pageSections(shell.page);
                int &section = shell.section[int(shell.page)];
                std::vector<Item> items;
                for (size_t i = 0; i < names.size(); ++i)
                {
                    const bool updates = shell.page == Page::Settings && i == 1 && (app.updateInfo["newer"].boolean() || !app.updatedTo.empty());
                    items.push_back({names[i], section == int(i), true, updates});
                }
                if (const int i = group(bar, y, pageHeading(shell.page), items); i >= 0)
                    openPage(shell.page, i);
                return;
            }
            if (shell.mode == Mode::Task && app.task)
            {
                group(bar, y, app.task->finished ? "Finished" : "In progress", {{app.task->title, true}});
                return;
            }
            if (group(bar, y, "Game", {{"Play", shell.mode == Mode::Home, !setupNeeded(app)}}) >= 0)
                openPage(Page::Game, 0);
            std::vector<Item> steps;
            for (int i = 0; i < kStepCount; ++i)
                steps.push_back({stepName(i), shell.mode == Mode::Setup && shell.step == i, true, false, i});
            if (const int i = group(bar, y, "Setup", steps); i >= 0)
            {
                openSetup(i);
                if (i == kStepFolder)
                    shell.folderSeen = true;
            }
        }
    }

    const std::vector<const char *> &pageSections(Page page)
    {
        static const std::vector<const char *> none, saves = {"Memory card", "Backups"}, settings = {"General", "Updates"},
                                               help = {"Troubleshooting", "Keyboard", "About"};
        return page == Page::Saves ? saves : page == Page::Settings ? settings : page == Page::Help ? help : none;
    }

    const char *pageHeading(Page page)
    {
        return page == Page::Saves ? "Saves" : page == Page::Settings ? "Launcher settings" : page == Page::Help ? "Help" : "Game";
    }

    void drawFrame(Rect window)
    {
        App &app = *shell.app;
        Rect body = window;
        sidebar(core::cutLeft(body, px(theme::kSidebar)));

        std::vector<Rect> hits;
        Rect top = body;
        top.h = px(theme::kWindowButtons);
        Rect maxR{};
#if !defined(__APPLE__)
        const float bw = px(46);
        const Rect closeR = core::cutRight(top, bw);
        maxR = core::cutRight(top, bw);
        const Rect minR = core::cutRight(top, bw);
        hits.push_back(closeR);
        hits.push_back(minR);
        if (windowButton("#close", theme::icon::kClose, closeR, true))
            requestQuit(app);
        if (windowButton("#max", platform::window.maximized ? theme::icon::kRestore : theme::icon::kMaximize, maxR, false))
            platform::toggleMaximize();
        if (windowButton("#min", theme::icon::kMinimize, minR, false))
            platform::minimize();
#else
        (void)app;
#endif
        pages({body.x, body.y + px(38), body.w - px(48), px(34)}, hits);

        platform::Chrome chrome;
        chrome.caption = {window.x, window.y, window.w, px(theme::kHeader)};
        chrome.maximizeButton = maxR;
        chrome.buttons = hits;
        platform::setChrome(chrome);
    }
}
