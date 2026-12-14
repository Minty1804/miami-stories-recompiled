// Task: a build, the installer, a disc copy, an update, a report or a restore takes the window: a large percentage whose
// digits roll, a bar, the time so far and left, the stages, and the log under them when asked for. A failure says what
// went wrong and what to do; success says so and offers what's next.
#include "shell.h"

#include "model/system.h"
#include "platform/platform.h"

#include <cmath>

namespace screens
{
    using namespace render;
    using ui::ButtonStyle;

    namespace
    {
        float g_log = 0; // how far the log is open

        std::string doneMessage(const launcher::Task &t, double elapsed)
        {
            if (t.kind == "tools")
                return t.result["message"].str().empty() ? "The build tools are installed." : t.result["message"].str();
            if (t.kind == "update")
                return t.result["restart"].boolean()
                           ? "Updated to " + t.result["version"].str() + ". Restart the launcher to use it, then update the build."
                           : "You already have the newest release (" + t.result["version"].str() + ").";
            if (t.kind == "install")
                return "The game's files are in place.";
            if (t.kind == "rip")
                return "Copied to " + t.result["iso"].str() + ".";
            if (t.kind == "report")
                return "The report is ready: a zip of the logs, no game files, no saves.";
            if (t.kind == "restore")
                return "Saves restored. The card as it was is in a backup too.";
            return "Done in " + duration(elapsed) + "." + (t.kind == "build" ? " The game is ready." : "");
        }

        // one stage: its state, its name, its time
        float stageRow(const launcher::Task &t, size_t i, Rect r, double now, bool failed)
        {
            const launcher::Task::Stage &s = t.stages[i];
            const bool last = i + 1 == t.stages.size();
            const bool running = !t.finished && last, broke = failed && last;
            const ui::Status status = running                ? ui::Status::Running
                                      : broke                ? ui::Status::Failed
                                      : t.cancelled && last ? ui::Status::Missing
                                                             : ui::Status::Good;
            const float h = px(34);
            ui::statusMark(ui::id("#stage", int(i)), r.x + px(8), r.y + h * 0.5f, px(7), status);
            ui::label(kFontBody, px(theme::kTextBody), {r.x + px(30), r.y, r.w - px(120), h},
                      running ? theme::kText : broke ? theme::kBad : theme::kDim, s.title);
            if (s.end != 0 || running)
                ui::label(kFontBody, px(theme::kTextSmall), {r.right() - px(90), r.y, px(90), h}, theme::kFaint,
                          duration(std::max(0.0, (s.end != 0 ? s.end : now) - s.start)), ui::Align::Right);
            return h;
        }

        // how far it is; returns the y under it
        float progress(const launcher::Task &t, Rect r, float y, double elapsed)
        {
            const std::string stage = t.stages.empty() ? "Starting" : t.stages.back().title;
            std::string line = duration(elapsed) + " so far";
            if (t.total > 0)
            {
                const float size = px(theme::kTextName);
                const FontMetrics m = metrics(kFontBrand, size); // Pricedown when installed: GTA's money counter
                const float base = y + m.ascent;
                const float w = ui::rollingNumber(ui::id("#pct"), kFontBrand, size, r.x - px(2), base, theme::kText,
                                                  int(100.0 * t.done / t.total));
                drawText(kFontBrand, size * 0.5f, r.x + w + px(3), base, theme::kDim, "%");
                y = base + m.descent + px(8);
                if (t.note == "compiling")
                    line += "  \xC2\xB7  " + std::to_string(t.done) + " of " + std::to_string(t.total) + " steps";
                if (t.eta >= 0)
                    line += "  \xC2\xB7  about " + duration(t.eta) + " left in this step";
                else if (t.note == "linking") // the link's progress is its time against the last link's
                    line += "  \xC2\xB7  longer than the last time";
            }
            else if (t.note == "linking") // the first optimised link: nothing to estimate it from
                line += "  \xC2\xB7  one long step: the whole game is optimised at once";
            ui::progressBar(ui::id("#bar"), {r.x, y, r.w, px(4)}, t.total > 0 ? float(t.done) / float(t.total) : -1.0f);
            y += px(4) + px(14);
            ui::label(kFontBody, px(theme::kTextRow), {r.x, y, r.w, px(22)}, theme::kText, stage);
            ui::label(kFontBody, px(theme::kTextBody), {r.x, y + px(24), r.w, px(20)}, theme::kDim, line);
            ui::wakeAt(std::floor(ui::state.wall) + 1.0); // the clocks
            return y + px(64);
        }

        // what to do about a failure. True when the task is gone
        bool failureButtons(App &app, launcher::Task &t, ui::ButtonRow row)
        {
            const bool retry = t.kind == "build" || t.kind == "tools";
            const bool again = retry && (row.left("Try again", ButtonStyle::Primary) || enterPressed());
            if (!t.errorLog.empty() && row.left("Open the log"))
                launcher::openFile(app.root / launcher::pathFrom(t.errorLog));
            const bool report = row.left("Make a report");
            const bool close = row.left("Close##failed", ButtonStyle::Ghost) || (!retry && enterPressed());
            if (!again && !report && !close)
                return false;
            const std::string kind = t.kind;
            app.dismissTask();
            if (again)
                kind == "build" ? app.startBuild() : app.startInstallTools();
            else if (report)
                app.startReport();
            return true;
        }

        // what comes after it. True when the task is gone
        bool doneButtons(App &app, launcher::Task &t, ui::ButtonRow row)
        {
            auto primary = [&](std::string_view text) { return row.left(text, ButtonStyle::Primary) || enterPressed(); };
            const std::string kind = t.kind;
            if (!t.cancelled && kind == "build" && canPlay(app))
            {
                if (primary("Play##done"))
                {
                    play(app);
                    return true;
                }
                if (!row.left("Close##done", ButtonStyle::Ghost))
                    return false;
            }
            else if (!t.cancelled && kind == "update" && t.result["restart"].boolean())
            {
                // the new release is in place, this launcher is the old one: it starts the new one and closes
                if (primary("Restart##done"))
                {
                    restartLauncher(app);
                    return true;
                }
                if (!row.left("Later##done", ButtonStyle::Ghost))
                    return false;
            }
            else
            {
                const bool ok = primary("OK##done");
                if (kind == "report" && !t.cancelled && row.left("Show the report"))
                    launcher::revealFile(launcher::pathFrom(t.result["path"].str()));
                if (t.cancelled && (kind == "build" || kind == "tools") && row.left("Start again"))
                {
                    app.dismissTask();
                    kind == "build" ? app.startBuild() : app.startInstallTools();
                    return true;
                }
                if (!ok)
                    return false;
            }
            app.dismissTask();
            return true;
        }
    }

    void drawTask(Rect body)
    {
        App &app = *shell.app;
        if (!app.task)
            return;
        launcher::Task &t = *app.task;
        const double now = ui::state.wall;
        const bool failed = t.finished && !t.ok() && !t.cancelled;
        const double elapsed = (t.finished ? t.endTime : now) - t.startTime;

        // the log takes the bottom of the page when it is open (by itself after a failure)
        const bool logOpen = shell.showLog || failed;
        ui::animate(g_log, logOpen ? 1.0f : 0.0f, 16);
        const Rect log = core::cutBottom(body, std::round(std::min(body.h * 0.4f, px(280)) * g_log));
        const Rect footer = failed ? Rect{} : core::cutBottom(body, px(kFooter));

        const Rect r = column(body);
        float y = header({r.x, r.y + px(22), r.w, 0}, t.title,
                         failed ? "It didn't work." : t.cancelled && t.finished ? "Stopped. Starting again continues where it stopped." : "");
        const Rect buttons{r.x, 0, r.w, px(ui::kButtonHeight)};
        if (!t.finished)
            y = progress(t, r, y, elapsed);
        else if (failed)
        {
            const launcher::ErrorHelp &help = launcher::errorHelp(t.errorCode);
            y += ui::notice({r.x, y, r.w, 0}, theme::kBad, help.title, (t.errorMessage.empty() ? "" : t.errorMessage + "\n") + help.fix) + px(16);
            if (failureButtons(app, t, {buttons.offset(0, y)}))
                return;
            y += buttons.h + px(24);
        }
        else
        {
            if (!t.cancelled)
                y = note(r, y, doneMessage(t, elapsed), theme::kText) + px(18);
            if (doneButtons(app, t, {buttons.offset(0, y)}))
                return;
            y += buttons.h + px(24);
        }

        // the stages, scrolling if there are many
        const float bottom = body.bottom() - px(8);
        if (!t.stages.empty() && bottom > y + px(34))
        {
            rect({r.x, y, r.w, ui::hairline()}, theme::divider());
            y += px(8);
            const Rect view{r.x, y, r.w, bottom - y};
            const ui::Id scroll = ui::id("#stages");
            ui::beginScroll(scroll, view, !t.finished);
            float sy = view.y;
            for (size_t i = 0; i < t.stages.size(); ++i)
                sy += stageRow(t, i, {view.x, sy, view.w, 0}, now, failed);
            ui::endScroll(scroll, sy);
        }

        if (footer.h > 0)
        {
            rect({footer.x, footer.y, footer.w, ui::hairline()}, theme::divider());
            ui::ButtonRow row{{r.x, footer.y, r.w, footer.h}};
            if (row.left(logOpen ? "Hide the log" : "Show the log", ButtonStyle::Ghost))
                shell.showLog = !shell.showLog;
            if (!t.finished && t.kind != "install") // a few seconds, redone at the next start: nothing to cancel
                if (row.right(t.cancelled ? "Stopping" : "Cancel", ButtonStyle::Secondary, !t.cancelled))
                    openDialog(Dialog::CancelTask);
        }
        if (log.h > px(40))
            ui::logView(ui::id("#log"), log, t.log);
    }
}
