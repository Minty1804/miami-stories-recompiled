// Setup: what the game needs before it can be played, one step at a time - Folder, Disc, Build tools, Build, in the
// sidebar with their state. A step that turns good shows its check, holds a moment, and the next comes in. Any step can
// be looked at from the sidebar. Each is a list of rows, with its buttons along the bottom.
#include "shell.h"

#include "model/os.h"
#include "model/system.h"
#include "platform/platform.h"

#include <cmath>

namespace screens
{
    using namespace render;
    using core::mix;
    using ui::ButtonStyle;

    namespace
    {
        uint64_t g_lastFrame = 0;

        int autoStep(const App &app)
        {
            const bool built = app.doctor["build"]["built"].boolean();
            if (app.doctorDone && !app.doctorCached && folderStatus(app) == ui::Status::Warning && !shell.folderSeen && !built)
                return kStepFolder;
            if (!app.disc.ok)
                return kStepDisc;
            const ui::Status tools = toolsStatus(app);
            if (tools != ui::Status::Good && tools != ui::Status::Warning)
                return kStepTools;
            return kStepGame;
        }

        // the step's main button, at the right end of the footer; Enter presses it too
        bool mainButton(ui::ButtonRow &footer, std::string_view text, bool enabled = true)
        {
            const bool clicked = footer.right(text, ButtonStyle::Primary, enabled);
            return enabled && (clicked || enterPressed());
        }

        void warn(Rect r, float &y, Color color, std::string_view title, std::string_view text)
        {
            y += ui::notice({r.x, y, r.w, 0}, color, title, text) + px(14);
        }

        void working(Rect r, float &y, std::string_view what)
        {
            const Rect c = ui::row(r, y, what, "", px(20));
            ui::spinner(c.right() - px(9), c.cy(), px(7), theme::kDim, px(1.6f));
        }

        // false while the check of this PC is out or when it gave no answer, saying so
        bool checked(App &app, Rect r, float &y)
        {
            if (app.doctorFailed())
                warn(r, y, theme::kBad, "Couldn't check this PC", app.doctorError);
            else if (!app.doctorDone)
                working(r, y, "Checking this PC");
            else
                return true;
            return false;
        }

        // Each step is drawn twice a frame: its rows inside the page's scroll area (returns where they ended), then the
        // footer's buttons (`footer` given: no rows).

        float stepFolder(App &app, Rect r, ui::ButtonRow *footer)
        {
            if (footer)
            {
                if (mainButton(*footer, "Looks good", app.doctorDone))
                {
                    shell.folderSeen = true;
                    openPage(Page::Game, 0);
                }
                return 0;
            }
            float y = header(r, "Folder", "The game is compiled into a folder of its own. It can go on another drive with more room; a "
                                          "short local folder works best.");
            const bool locked = app.busy() || app.gameRunning;
            if (app.doctorDone && !app.doctorCached && !app.doctorFailed())
            {
                const launcher::Json &warnings = app.doctor["folder"]["warnings"];
                for (size_t i = 0; i < warnings.size(); ++i)
                    warn(r, y, theme::kWarn, "Worth fixing", warnings[i]["message"].str());
            }
            {
                // the build folder: the launcher knows it without the check
                const bool custom = app.buildCustom();
                const float w = ui::buttonWidth("Change") + px(12) + ui::buttonWidth("Open") +
                                (custom ? px(12) + ui::buttonWidth("Use the default", ButtonStyle::Ghost) : 0);
                ui::ButtonRow buttons{ui::row(r, y, "Build folder", launcher::pathText(app.build), w)};
                if (buttons.right("Change", ButtonStyle::Secondary, !locked))
                    chooseBuildDir(app.build.parent_path());
                if (buttons.right("Open##build"))
                    launcher::openFolder(app.build);
                if (custom && buttons.right("Use the default", ButtonStyle::Ghost, !locked))
                {
                    app.startBuildDirCheck(app.root / "build");
                    shell.awaitingBuildDir = true;
                }
            }
            const bool known = app.doctor.isObject();
            if (known)
            {
                const launcher::Json &f = app.doctor["folder"];
                ui::row(r, y, "Free space", gigabytes(f["free_bytes"].num()) + " on that drive; a build needs about " + gigabytes(f["need_bytes"].num()));
            }
            if (ui::button("Open##source", ui::row(r, y, "Source folder", launcher::pathText(app.root), ui::buttonWidth("Open"), px(ui::kButtonHeight))))
                launcher::openFolder(app.root);
            if (known)
            {
                const launcher::Json &m = app.doctor["memory"];
                ui::row(r, y, "PC memory", m["message"].str(), 0, 0, m["ok"].boolean() ? 0 : theme::kWarn);
            }
            checked(app, r, y);
            return y;
        }

        void discFooter(App &app, ui::ButtonRow &footer)
        {
            if (app.discChecked && app.disc.ok)
            {
                if (mainButton(footer, "Continue"))
                    openPage(Page::Game, 0);
                if (footer.right("Choose another"))
                    chooseIso();
            }
            else if (mainButton(footer, "Choose your .iso"))
                chooseIso();
            if (footer.left("Search again", ButtonStyle::Ghost))
            {
                app.scanForDisc();
                if (!app.disc.ok)
                    toast("No Miami Stories .iso in Downloads, Desktop, Documents or this folder.", theme::kWarn);
            }
            // tools/rip_disc.py is Windows only (for now)
            if (launcher::os::kWindows && footer.left("Copy from a DVD drive", ButtonStyle::Ghost, !app.busy()))
            {
                app.drives = launcher::Json();
                app.startRipList();
                shell.showDrives = true;
            }
        }

        // the disc image, and where one can be dropped: the outline turns orange while a file is dragged over the window
        void dropZone(App &app, Rect zone)
        {
            const bool ok = app.discChecked && app.disc.ok;
            const ui::Interaction in = ui::interact(ui::id("#dropzone"), zone, true);
            ui::Widget &w = *in.w;
            ui::animate(w.t, platform::input.dragOver ? 1.0f : 0.0f, 18);
            rect(zone, theme::ink(0.03f + 0.03f * w.hover + 0.03f * w.t), px(theme::kRadius));
            outline(zone, mix(theme::border(), theme::kAccent, std::max(w.t, w.focus)), w.t > 0.5f ? px(2) : ui::hairline(), px(theme::kRadius));
            const Rect text = zone.inset(px(24), 0);
            auto lines = [&](std::string_view title, std::string_view detail, Color color, float titleW) {
                const float h = ui::paragraphHeight(kFontBody, px(theme::kTextBody), text.w, detail, 1.4f);
                const float y = zone.cy() - (px(26) + h) * 0.5f;
                ui::label(kFontSemibold, px(theme::kTextRow), {text.x, y, titleW, px(22)}, theme::kText, title);
                ui::paragraph(kFontBody, px(theme::kTextBody), {text.x, y + px(26), text.w, 0}, color, detail, 1.4f);
                return y;
            };
            if (w.t > 0.5f)
                ui::label(kFontSemibold, px(theme::kTextRow), text, theme::kText, "Drop it to use it", ui::Align::Centre);
            else if (app.discChecked)
            {
                const std::string &code = app.disc.code;
                const char *tag = ok ? "Verified" : code == "not_found" ? "Not found" : code == "not_iso" ? "Not an iso" : "Not supported";
                const float size = px(theme::kTextCaps), tagW = ui::capsWidth(size, tag);
                const std::string detail = launcher::pathText(app.iso.parent_path()) + "\n" + app.disc.message +
                                           (ok && app.discFound ? " (found automatically)" : "");
                const float y = lines(launcher::pathText(app.iso.filename()), detail, ok ? theme::kDim : theme::kBad, text.w - tagW - px(16));
                ui::caps(size, {text.x, y, text.w, px(22)}, ok ? theme::kGood : theme::kBad, tag, ui::Align::Right);
            }
            else
                lines("Drop your .iso onto this window",
                      launcher::os::kWindows ? "Or choose it, or copy it from a disc in a DVD drive." : "Or choose it.", theme::kDim, text.w);
            if (in.clicked)
                chooseIso();
        }

        float stepDisc(App &app, Rect r, ui::ButtonRow *footer)
        {
            if (footer)
            {
                discFooter(app, *footer);
                return 0;
            }
            float y = header(r, "Disc", "Your own copy of Miami Stories for the PS2 (USA, SLUS-21590) as a disc image. The game is "
                                        "recompiled from it and reads its files from it while you play.");
            y += px(6);
            dropZone(app, {r.x, y, r.w, px(120)});
            y += px(120) + px(20);
            if (!shell.showDrives)
                return y;

            ui::row(r, y, "Copy from a DVD drive",
                    "Put the disc in a DVD drive of this PC. It is copied to an .iso (about 3.9 GB, a few minutes) and used from then on.");
            if (app.busy() && app.task->kind == "rip_list")
                working(r, y, "Looking for drives");
            else if (!app.drives.size())
                ui::row(r, y, "No DVD drive found on this PC");
            else
                for (size_t i = 0; i < app.drives.size(); ++i)
                {
                    const launcher::Json &d = app.drives[i];
                    const std::string drive = d["drive"].str();
                    const std::string detail = d["ok"].boolean() ? d["message"].str() + "  (" + d["boot"].str() + ")" : d["message"].str();
                    if (ui::choiceRow("drive" + drive, {r.x, y, r.w, px(60)}, drive, detail, shell.ripDrive == drive, d["ok"].boolean()))
                        shell.ripDrive = drive;
                    y += px(60);
                }
            y += px(16);
            ui::ButtonRow buttons{{r.x, y, r.w, px(ui::kButtonHeight)}};
            if (buttons.left("Copy to an .iso", ButtonStyle::Secondary, !shell.ripDrive.empty() && !app.busy()))
                chooseRipTarget();
            if (buttons.left("Look again", ButtonStyle::Ghost, !app.busy()))
                app.startRipList();
            if (buttons.left("Close##drives", ButtonStyle::Ghost))
                shell.showDrives = false;
            return y + px(ui::kButtonHeight);
        }

        // one checked thing: its name, what was found, its state
        void checkRow(Rect r, float &y, std::string_view idLabel, ui::Status status, std::string_view name, std::string_view value)
        {
            const bool bad = status == ui::Status::Failed;
            const Rect c = ui::row(r, y, name, value, px(24), 0, bad ? theme::kBad : 0);
            ui::statusMark(ui::id(idLabel), c.right() - px(9), c.cy(), px(8), status);
        }

        float stepTools(App &app, Rect r, ui::ButtonRow *footer)
        {
            const launcher::Json &d = app.doctor;
            const launcher::Json &c = d["compiler"], &cpu = d["cpu"], &dl = d["downloads"];
            const bool cached = app.doctorCached;
            const std::string code = c["code"].str();
            const bool ready = app.doctorDone && !app.doctorFailed();
            const bool needCompiler = ready && !c["ok"].boolean() && !cached;
            if (footer)
            {
                if (needCompiler)
                {
                    const char *label = launcher::os::kMac        ? "Install the Command Line Tools"
                                        : !launcher::os::kWindows ? "Install packages"
                                        : code == "no_clang"      ? "Add the Clang tools"
                                        : code == "old_clang"     ? "Update Visual Studio"
                                                                  : "Install build tools";
                    if (mainButton(*footer, label, !app.busy()))
                        app.startInstallTools();
                }
                else if (mainButton(*footer, "Continue", ready && !cpuUnsupported(app) && !cached))
                    openPage(Page::Game, 0);
                if (footer->left(app.doctorRunning ? "Checking" : "Check again", ButtonStyle::Ghost, !app.doctorRunning))
                    app.refresh();
                // the same command in a terminal: where there is no password prompt for pkexec to show
                if (needCompiler && !launcher::os::kWindows && !launcher::os::kMac &&
                    footer->left("Install in a terminal", ButtonStyle::Ghost, !app.busy()))
                    launcher::openTerminal(c["command"].str());
                return 0;
            }
            float y = header(r, "Build tools",
                             launcher::os::kWindows && c["toolchain"].str() == "msvc"
                                 ? "The game is compiled on your PC with Microsoft's free C++ tools and clang (about 6 GB). Nothing of "
                                   "the game is downloaded - only the compiler."
                             : launcher::os::kWindows
                                 ? "The game is compiled on your PC with clang (llvm-mingw), which the first build downloads by "
                                   "itself. Nothing of the game is downloaded - only the compiler."
                             : launcher::os::kMac
                                 ? "The game is compiled on your Mac with Apple's clang, from the free Command Line Tools. Nothing "
                                   "of the game is downloaded - only the open-source libraries it builds with."
                                 : "The game is compiled on your PC with clang and your distribution's packages. Nothing of the "
                                   "game is downloaded - only the compiler and libraries.");
            if (!checked(app, r, y))
                return y;
            if (cpuUnsupported(app) && !cached)
                warn(r, y, theme::kBad, launcher::errorHelp("cpu_unsupported").title,
                     cpu["message"].str() + ". " + launcher::errorHelp("cpu_unsupported").fix);
            if (needCompiler)
                warn(r, y, theme::kWarn, launcher::errorHelp(code).title,
                     c["message"].str() +
                         (launcher::os::kWindows ? ". The launcher can run Microsoft's installer with the right options ticked; Windows "
                                                   "asks for permission first, and the installer shows its own progress."
                          : launcher::os::kMac   ? ". macOS opens Apple's installer for them (about 1 GB); when it has finished, choose "
                                                   "Check again."
                                                 : ". The launcher installs them with your distribution's package manager and asks for "
                                                   "your password first. The command: " + c["command"].str()));
            auto status = [&](bool good, bool bad) {
                return good ? ui::Status::Good : cached ? ui::Status::Checking : bad ? ui::Status::Failed : ui::Status::Warning;
            };
            if (cpu.isObject())
                checkRow(r, y, "#cpu", status(cpu["ok"].boolean(), true), "Processor", cpu["message"].str());
            checkRow(r, y, "#compiler", app.busy() && app.task->kind == "tools" ? ui::Status::Running : status(c["ok"].boolean(), true),
                     "Compiler", c["ok"].boolean() ? c["message"].str() : "Missing");
            checkRow(r, y, "#libraries", status(dl["ok"].boolean(), true), "Libraries",
                     dl["bundled"].boolean() ? "Bundled with this release" : dl["message"].str());
            if (!dl["ok"].boolean() && !cached && launcher::os::kWindows && // Linux: git is one of the packages
                ui::button("Get Git", ui::row(r, y, "Git", "It fetches the libraries", ui::buttonWidth("Get Git"), px(ui::kButtonHeight))))
                launcher::openUrl("https://git-scm.com/download/win");
            checkRow(r, y, "#python", ui::Status::Good, "Python",
                     d["python"]["version"].str() + (d["python"]["bundled"].boolean() ? "  (bundled)" : "  (" + app.pythonText + ")"));
            checkRow(r, y, "#memory", status(d["memory"]["ok"].boolean(), false), "Memory", d["memory"]["message"].str());
            return y;
        }

        const char *optNote(const std::string &opt)
        {
            if (opt == "none")
                return "Builds faster; the game runs a little slower.";
            if (opt == "pgo")
                return "Adds about 30 minutes: the game is played once, hidden, to tune the build.";
            return "Optimised (ThinLTO). What most players want.";
        }

        float stepGame(App &app, Rect r, ui::ButtonRow *footer)
        {
            const launcher::Json &b = app.doctor["build"];
            const bool built = b["built"].boolean(), current = b["current"].boolean();
            if (footer)
            {
                const bool can = !app.busy() && app.disc.ok && app.doctorDone && !app.doctorCached && !app.doctorFailed();
                // built and current: building again is there, but not the thing to do
                if (current ? footer->right("Build again", ButtonStyle::Secondary, can)
                            : mainButton(*footer, built ? "Update the build" : "Build the game", can))
                    app.startBuild();
                if (footer->left(app.doctorRunning ? "Checking" : "Check again", ButtonStyle::Ghost, !app.doctorRunning))
                    app.refresh();
                return 0;
            }
            float y = header(r, "Build", std::string("Recompiled from your disc and compiled into ") + launcher::os::kGameExe + ", on this PC.");
            if (!checked(app, r, y))
                return y;
            if (current)
                checkRow(r, y, "#built", ui::Status::Good, "Up to date", buildSummary(app));
            else if (built)
            {
                std::string why;
                for (size_t i = 0; i < b["reasons"].size(); ++i)
                    why += b["reasons"][i].str() + "\n";
                checkRow(r, y, "#built", gameStatus(app), "Needs an update", why + "Updating takes minutes: only what changed is compiled again.");
            }
            else
                checkRow(r, y, "#built", gameStatus(app), "Not built yet",
                         "The first build takes 10 to 60 minutes depending on the PC, once. The PC stays usable meanwhile, and if it "
                         "stops, building again continues where it stopped.");

            static const char *opts[] = {"lto", "none", "pgo"};
            std::string opt = app.settings.opt;
            if (opt.empty())
            {
                const std::string had = b["info"]["opt"].str();
                opt = had.rfind("none", 0) == 0 ? "none" : had.rfind("pgo", 0) == 0 ? "pgo" : "lto";
            }
            int selected = opt == "none" ? 1 : opt == "pgo" ? 2 : 0;
            if (ui::dropdown("#opt", ui::row(r, y, "Build type", optNote(opts[selected]), px(210), px(40)),
                             {"Standard", "Quick to build", "Fastest game"}, selected, !app.busy()))
            {
                app.settings.opt = opts[selected];
                app.saveSettings();
            }
            return y;
        }
    }

    void drawSetup(Rect body)
    {
        App &app = *shell.app;
        const bool firstFrame = g_lastFrame + 1 < ui::state.frame;
        g_lastFrame = ui::state.frame;

        // which step: the one picked in the sidebar, else the first that isn't done (after a moment on one just done)
        int target = shell.pinnedStep >= 0 ? shell.pinnedStep : autoStep(app);
        if (!firstFrame && target != shell.step && shell.pinnedStep < 0 && stepStatus(app, shell.step) == ui::Status::Good)
        {
            if (shell.stepGoodSince < 0)
                shell.stepGoodSince = ui::state.time;
            if (ui::state.time - shell.stepGoodSince < 0.9)
            {
                target = shell.step;
                ui::keepAnimating();
            }
        }
        else
            shell.stepGoodSince = -1;
        if (target != shell.step)
        {
            shell.step = target;
            shell.stepGoodSince = -1;
            shell.showDrives = false;
            ui::keepAnimating(); // the sidebar follows next frame
        }

        using StepFn = float (*)(App &, Rect, ui::ButtonRow *);
        static const StepFn steps[kStepCount] = {stepFolder, stepDisc, stepTools, stepGame};
        const StepFn fn = steps[shell.step];
        const Rect footer = core::cutBottom(body, px(kFooter));
        rect({footer.x, footer.y, footer.w, ui::hairline()}, theme::divider());

        const Rect content = column(body).offset(0, px(22));
        const ui::Id scroll = ui::id("#setup", shell.step);
        ui::pushId(shell.step);
        ui::beginScroll(scroll, body);
        const float bottom = fn(app, content, nullptr);
        ui::endScroll(scroll, bottom + px(24));
        ui::ButtonRow buttons{{content.x, footer.y, content.w, footer.h}};
        fn(app, {}, &buttons);
        ui::popId();
    }
}
