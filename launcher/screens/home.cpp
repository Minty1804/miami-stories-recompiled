// Home: everything is ready. The name, one button for the next thing to do (Play, Check again), and below it what is
// worth knowing - the build, the saves, a new version - each with its action.
#include "shell.h"

#include "model/system.h"
#include "platform/platform.h"

#include <cmath>

namespace screens
{
    using namespace render;
    using core::withAlpha;
    using ui::ButtonStyle;

    namespace
    {
        constexpr float kPlayText = 15;

        // in place of the button: that the game runs and the time played. Still: the launcher draws once a second while
        // the game plays, never continuously (the game wants the GPU)
        void playing(App &app, Rect r)
        {
            outline(r, theme::border(), ui::hairline(), r.h * 0.5f);
            circle(r.x + px(26), r.cy(), px(4), theme::kAccent);
            ui::label(kFontSemibold, px(theme::kTextRow), {r.x + px(42), r.y, r.w - px(50), r.h}, theme::kText,
                      "Playing  \xC2\xB7  " + duration(ui::state.wall - app.gameStart));
            ui::wakeAt(std::floor(ui::state.wall) + 1.0);
        }
    }

    void drawHome(Rect body)
    {
        App &app = *shell.app;
        const Rect r = column(body);
        const ui::Id scroll = ui::id("#home");
        ui::beginScroll(scroll, body);
        float y = r.y + px(26);
        {
            // in Pricedown when the player has it (kFontBrand), else in the display font
            const float size = px(theme::kTextName);
            const FontMetrics m = metrics(kFontBrand, size);
            drawText(kFontBrand, size, r.x - px(2), y + m.ascent, theme::kText, "Miami Stories");
            y += m.ascent + m.descent;
        }
        ui::label(kFontBody, px(theme::kTextRow), {r.x, y, r.w, px(24)}, theme::kDim, "The PS2 classic, native on this PC.");
        y += px(50);

        // the one thing to do next
        // --demo stale: the build out of date, as after a change to the source (screenshots)
        const bool staleDemo = shell.options.demo == "stale" && app.doctorDone && !app.doctorCached;
        const std::string next = staleDemo ? "build" : app.next();
        const float size = px(kPlayText);
        auto big = [&](std::string_view label, bool enabled = true) {
            const Rect b{r.x, y, std::max(px(190), ui::buttonWidth(label, ButtonStyle::Primary, size)), px(50)};
            const bool clicked = ui::button(label, b, ButtonStyle::Primary, enabled, size);
            return enabled && (clicked || enterPressed());
        };
        if (app.gameRunning)
            playing(app, {r.x, y, px(230), px(50)});
        else if (!app.doctorDone || app.doctorCached)
        {
            // the last answer is on screen; this run's check is still out: nothing to press yet
            big("Play", false);
            ui::spinner(r.x + px(190) + px(26), y + px(25), px(7), theme::kDim, px(1.6f));
        }
        else if (app.doctorFailed())
        {
            if (big(app.doctorRunning ? "Checking" : "Check again", !app.doctorRunning))
                app.refresh();
        }
        else if (next == "build" || next == "play")
        {
            // an update of the build is offered below, never forced: the game that is built still runs
            if (big("Play"))
                play(app);
        }
        else if (big("Continue setup"))
            openSetup(-1);
        y += px(50) + px(28);

        // the game ended with an error, or the check failed: why
        if (app.gameEnded && app.gameExit != 0 && !shell.gameErrorDismissed && !app.gameRunning)
        {
            y += ui::notice({r.x, y, r.w, 0}, theme::kBad, "The game stopped", app.gameExitText()) + px(8);
            ui::ButtonRow buttons{{r.x, y, r.w, px(ui::kButtonHeight)}};
            if (buttons.left("Open the log"))
                launcher::openFile(app.gameLog);
            if (buttons.left("Dismiss", ButtonStyle::Ghost))
                shell.gameErrorDismissed = true;
            y += px(ui::kButtonHeight) + px(20);
        }
        else if (app.doctorFailed())
            y += ui::notice({r.x, y, r.w, 0}, theme::kBad, "The check of this PC gave no answer", app.doctorError) + px(20);

        rect({r.x, y, r.w, ui::hairline()}, theme::divider());
        auto line = [&](std::string_view title, const std::string &detail, std::string_view button, ButtonStyle style, bool enabled, Color color = 0) {
            const Rect c = ui::row(r, y, title, detail, ui::buttonWidth(button, style), px(ui::kButtonHeight), color);
            return ui::button(button, c, style, enabled);
        };
        if (!app.doctorFailed())
        {
            const std::string built = buildSummary(app);
            if (next == "build" && app.doctorDone && !app.doctorCached)
            {
                const launcher::Json &reasons = app.doctor["build"]["reasons"];
                const std::string why = staleDemo ? "the source changed since the last build" : reasons.size() ? reasons[0].str() : "it is out of date";
                if (line("Build", "An update is ready: " + why, "Update the build", ButtonStyle::Secondary, !app.busy() && !app.gameRunning, theme::kAccent))
                    app.startBuild();
            }
            else
                ui::row(r, y, "Build", built.empty() ? "Checking" : built);
        }
        if (line("Saves", app.backups.size() ? "Last backup " + app.backups[0]["name"].str() : "Your memory card, kept apart from the game", "Back up",
                 ButtonStyle::Secondary, !app.busy()))
        {
            app.startBackup();
            shell.backupsAsked = false;
        }
        if (!app.updatedTo.empty())
        {
            if (line("Version " + app.sourceVersion, app.updatedTo + " is installed: restart to finish", "Restart", ButtonStyle::Secondary, true, theme::kAccent))
                restartLauncher(app);
        }
        else if (app.updateInfo["newer"].boolean())
        {
            if (line("Version " + app.sourceVersion, app.updateInfo["latest"].str() + " is available", "See the update", ButtonStyle::Secondary, true, theme::kAccent))
                openPage(Page::Settings, 1);
        }
        ui::endScroll(scroll, y + px(32));
    }
}
