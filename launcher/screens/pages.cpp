// Saves, Settings and Help: each page's entries are in the sidebar, the one picked is a list of rows.
#include "shell.h"

#include "model/os.h"
#include "model/system.h"
#include "platform/platform.h"

#include <cmath>

namespace screens
{
    using namespace render;
    using ui::ButtonStyle;

    namespace
    {
        // a row with one button at its end
        bool buttonRow(Rect r, float &y, std::string_view title, std::string_view detail, std::string_view button,
                       ButtonStyle style = ButtonStyle::Secondary, bool enabled = true)
        {
            const Rect c = ui::row(r, y, title, detail, ui::buttonWidth(button, style), px(ui::kButtonHeight));
            return ui::button(button, c, style, enabled);
        }

        // a row that is on or off; the whole row takes the click
        bool checkRow(Rect r, float &y, std::string_view id, std::string_view title, std::string_view detail, bool &value)
        {
            const float top = y;
            ui::row(r, y, title, detail, px(40));
            return ui::checkbox(id, {r.x, top, r.w, y - top}, value);
        }

        bool choice(Rect r, float &y, std::string_view id, std::string_view title, std::string_view detail,
                    const std::vector<std::string> &options, int &selected)
        {
            return ui::dropdown(id, ui::row(r, y, title, detail, px(230), px(40)), options, selected);
        }

        int indexOf(const char *const (&values)[3], const std::string &value)
        {
            for (int i = 0; i < 3; ++i)
                if (value == values[i])
                    return i;
            return 0;
        }

        float memoryCard(App &app, Rect r)
        {
            float y = header(r, "Memory card", "Your saves are kept apart from the game, so updates and rebuilds never touch them.");
            if (buttonRow(r, y, "Back up now", "A zip of the card, with the order the game needs.", "Back up", ButtonStyle::Primary, !app.busy()))
            {
                app.startBackup();
                shell.backupsAsked = false; // the list again afterwards
            }
            if (buttonRow(r, y, "Folder", launcher::pathText(app.savesFolder()), "Open"))
                launcher::openFolder(app.savesFolder());
            return y;
        }

        float backups(App &app, Rect r)
        {
            float y = header(r, "Backups", app.gameRunning ? "Quit the game to restore one." : "Restoring one backs up the card as it is now first.");
            if (!shell.backupsAsked && !app.busy())
            {
                shell.backupsAsked = true;
                app.startBackupList();
            }
            if (buttonRow(r, y, "Folder", launcher::pathText(app.savesFolder() / "backups"), "Open##backups"))
                launcher::openFolder(app.savesFolder() / "backups");
            if (app.busy() && (app.task->kind == "backup_list" || app.task->kind == "backup") && !app.backups.size())
            {
                const Rect c = ui::row(r, y, "Loading", "", px(20));
                ui::spinner(c.right() - px(8), c.cy(), px(7), theme::kDim, px(1.6f));
            }
            else if (!app.backups.size())
                ui::row(r, y, "None yet");
            for (size_t i = 0; i < app.backups.size(); ++i)
            {
                const launcher::Json &b = app.backups[i];
                ui::pushId(int(i));
                if (buttonRow(r, y, b["name"].str(), b["saves"].str(), "Restore", ButtonStyle::Secondary, !app.busy() && !app.gameRunning))
                {
                    shell.restoreName = b["name"].str();
                    openDialog(Dialog::Restore);
                }
                ui::popId();
            }
            return y;
        }

        float general(App &app, Rect r)
        {
            float y = header(r, "General", "The launcher's own options. The game's - graphics, controls, sound - are in the game: press F2 while playing.");
            bool changed = false;
            {
                static const char *const values[3] = {"minimize", "close", "stay"};
                int selected = indexOf(values, app.settings.afterLaunch);
                if (choice(r, y, "#after-launch", "When the game starts", selected == 0 ? "The launcher comes back when the game ends" : "What the launcher does",
                           {"Minimize the launcher", "Close the launcher", "Keep the launcher open"}, selected))
                {
                    app.settings.afterLaunch = values[selected];
                    changed = true;
                }
            }
            {
                static const char *const values[3] = {"system", "light", "dark"};
                int selected = indexOf(values, app.settings.theme);
                if (choice(r, y, "#theme", "Theme", selected == 0 ? (launcher::os::kWindows ? "Follows Windows' app mode" : "Follows the desktop's style") : "The launcher's colours",
                           {"System", "Light", "Dark"}, selected))
                {
                    app.settings.theme = values[selected];
                    changed = true;
                }
            }
            changed |= checkRow(r, y, "#reduce-motion", "Reduce motion", "Everything changes at once instead of moving", app.settings.reduceMotion);
            if (buttonRow(r, y, "Desktop shortcut", "Start the launcher from the desktop", "Add"))
            {
                std::string error;
                toast(app.shortcut(error) ? "Shortcut \"Miami Stories Recompiled\" added to the desktop" : "No shortcut: " + error,
                      error.empty() ? 0 : theme::kBad);
            }
            if (changed)
                app.saveSettings();
            return y;
        }

        float updates(App &app, Rect r)
        {
            float y = header(r, "Updates", app.canUpdate() ? "" : "This folder is a git clone: update it with git pull, then build again.");
            if (!app.updatedTo.empty())
            {
                // updated, the restart put off ("Later"): this window is still the old launcher
                if (buttonRow(r, y, "Version " + app.updatedTo + " is installed", "Restart the launcher to use it, then update the build", "Restart",
                              ButtonStyle::Primary))
                    restartLauncher(app);
            }
            else if (app.updateInfo["newer"].boolean())
            {
                const float w1 = ui::buttonWidth("Update now"), w2 = ui::buttonWidth("What's new", ButtonStyle::Ghost);
                ui::ButtonRow buttons{ui::row(r, y, "Version " + app.updateInfo["latest"].str() + " is available", "You have " + app.sourceVersion, w1 + w2 + px(12))};
                if (buttons.right("Update now", ButtonStyle::Primary, !app.busy() && !app.gameRunning))
                    app.startUpdate();
                if (buttons.right("What's new", ButtonStyle::Ghost))
                    launcher::openUrl(app.updateInfo["url"].str());
            }
            if (!app.canUpdate())
            {
                ui::row(r, y, "This version", app.sourceVersion);
                return y;
            }
            const bool checking = app.busy() && app.task->kind == "update_check";
            if (buttonRow(r, y, "This version", app.sourceVersion, checking ? "Checking##updates" : "Check now##updates", ButtonStyle::Secondary, !app.busy()))
                app.startUpdateCheck(false);
            if (checkRow(r, y, "#check-updates", "Check for a new release at start", "One request to GitHub; nothing about you or your PC is sent",
                         app.settings.checkUpdates))
                app.saveSettings();
            return y;
        }

        float troubleshooting(App &app, Rect r)
        {
            float y = header(r, "Troubleshooting", "When something goes wrong, the logs say why.");
            if (buttonRow(r, y, "Report a problem", "A zip of the logs and what this PC has, to attach to a bug report. No game files, no saves.", "Make a report",
                          ButtonStyle::Primary, !app.busy()))
                app.startReport();
            struct File
            {
                const char *title;
                std::filesystem::path path;
            };
            const File files[] = {{"The game's last log", app.build / "run" / "launcher_game.log"},
                                  {"Build log", app.build / "build.log"},
                                  {"README", app.root / "README.md"}};
            for (const File &f : files)
            {
                std::error_code ec;
                const bool there = std::filesystem::is_regular_file(f.path, ec);
                ui::pushId(f.title);
                if (buttonRow(r, y, f.title, there ? launcher::pathText(f.path) : "Not there yet", "Open", ButtonStyle::Secondary, there))
                    launcher::openFile(f.path);
                ui::popId();
            }
            return y;
        }

        float keyboard(Rect r)
        {
            float y = header(r, "Keyboard", "");
            static const char *const keys[][2] = {{"Enter", "The orange button"},
                                                  {"Esc", "Back to the game's page; close a dialog"},
                                                  {"F1", "Help"},
                                                  {"Ctrl+L", "The log of what is running"},
                                                  {"Tab", "Move between controls"}};
            for (const auto &k : keys)
                ui::label(kFontSemibold, px(theme::kTextBody), ui::row(r, y, k[1], "", px(90)), theme::kDim, k[0], ui::Align::Right);
            return y;
        }

        float about(App &app, Rect r)
        {
            float y = header(r, "About", "");
            ui::row(r, y, "Version", app.sourceVersion);
            if (buttonRow(r, y, "Folder", launcher::pathText(app.root), "Open"))
                launcher::openFolder(app.root);
            ui::row(r, y, "Python", app.pythonText);
            return note(r, y + px(22),
                        "Unofficial. Grand Theft Auto is property of Rockstar Games / Take-Two Interactive; this port contains no game code or data.",
                        theme::kFaint);
        }
    }

    void drawPage(Rect r)
    {
        App &app = *shell.app;
        const Rect content = column(r).offset(0, px(22));
        const int section = shell.section[int(shell.page)];
        const ui::Id scroll = ui::id("#page", int(shell.page) * 10 + section);
        ui::pushId(int(shell.page) * 10 + section);
        ui::beginScroll(scroll, r);
        float bottom = r.y;
        switch (shell.page)
        {
        case Page::Saves: bottom = section == 0 ? memoryCard(app, content) : backups(app, content); break;
        case Page::Settings: bottom = section == 0 ? general(app, content) : updates(app, content); break;
        case Page::Help: bottom = section == 0 ? troubleshooting(app, content) : section == 1 ? keyboard(content) : about(app, content); break;
        case Page::Game: break;
        }
        ui::endScroll(scroll, bottom + px(32));
        ui::popId();
    }
}
