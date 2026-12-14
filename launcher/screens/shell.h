// What the screens share: the window's UI state (page, mode, setup step, dialog, toasts) and the readings of
// the model they all use. Internal to screens/.
#pragma once

#include "model/tasks.h"
#include "render/draw.h"
#include "render/font.h"
#include "screens/screens.h"
#include "ui/theme.h"
#include "ui/widgets.h"

#include <functional>
#include <string>
#include <vector>

namespace screens
{
    using core::Color;
    using core::Rect;
    using launcher::App;
    using ui::px;

    enum class Mode
    {
        Setup,
        Home,
        Task,
    };

    // the pages along the top; Game is the mode's: Home, Setup or a running task
    enum class Page
    {
        Game,
        Saves,
        Settings,
        Help,
    };
    constexpr int kPageCount = 4;

    enum class Dialog
    {
        None,
        Restore,
        Quit,
        CancelTask,
        BuildDir,
    };

    // input layers (ui::beginLayer); a dropdown's list is 1
    constexpr int kLayerDialog = 3;

    enum Step
    {
        kStepFolder,
        kStepDisc,
        kStepTools,
        kStepGame,
        kStepCount
    };

    struct Toast
    {
        std::string text;
        double since = 0;
        Color color = 0;
    };

    struct Shell
    {
        App *app = nullptr;
        Options options;

        Mode mode = Mode::Home;
        bool setupOpen = false;  // the player opened Setup with everything ready

        Page page = Page::Game;
        int section[kPageCount] = {}; // the entry picked in the sidebar, page by page (Game's are its modes and steps)
        int viewKey = -1;             // what the page area shows: a change fades the new content in
        double viewSince = -10;       // animation clock

        int step = kStepDisc;
        int pinnedStep = -1;       // picked in the sidebar; -1: follow what's next
        double stepGoodSince = -1; // the shown step turned good: hold a moment before moving on
        bool folderSeen = false;   // the folder step with warnings was looked at

        Dialog dialog = Dialog::None, dialogShown = Dialog::None;
        float dialogT = 0;

        std::string restoreName, ripDrive;
        bool showDrives = false;
        bool showLog = false;
        bool backupsAsked = false;
        bool awaitingBuildDir = false;
        bool minimizedForGame = false;
        bool quitNow = false;
        bool gameErrorDismissed = false;

        std::vector<Toast> toasts;
        std::string lastToast;
        double lastToastTime = -1;

        std::function<void()> pending; // a file dialog, run between frames
    };
    extern Shell shell;

    // ---- readings of the model (screens.cpp) -----------------------------------------------------------------------
    ui::Status folderStatus(const App &app);
    ui::Status discStatus(const App &app);
    ui::Status toolsStatus(const App &app);
    ui::Status gameStatus(const App &app);
    ui::Status stepStatus(const App &app, int step);
    const char *stepName(int step);
    bool cpuUnsupported(const App &app);
    bool takesOver(const launcher::Task &t); // a task that takes the window (Task mode)
    std::string duration(double seconds);
    std::string gigabytes(double bytes);
    std::string buildSummary(const App &app); // "Standard · built 2 days ago"
    bool canPlay(const App &app);
    bool setupNeeded(const App &app); // something is missing before the game can be played
    bool reduceMotion(const App &app); // the launcher's setting (off until set)
    bool darkTheme(const App &app);    // the player's choice, else Windows' app mode

    // ---- actions shared by several screens -------------------------------------------------------------------------
    void chooseIso();                        // the file dialog
    void chooseBuildDir(const std::filesystem::path &start);
    void chooseRipTarget();
    void play(App &app);
    void restartLauncher(App &app); // after an update: the new launcher starts, this one closes
    void openPage(Page page, int section = -1); // -1: the one it was on
    void openDialog(Dialog dialog);
    void openSetup(int step);
    void toast(const std::string &text, Color color = 0);

    bool enterPressed();            // Enter for the page's main button (not while the keyboard walks the controls)

    // ---- layout helpers --------------------------------------------------------------------------------------------
    // a page's title and a line about it from r.y; returns the y under it
    float header(Rect r, std::string_view title, std::string_view description);
    // a paragraph; returns the y under it
    float note(Rect r, float y, std::string_view text, Color color = 0);
    // the part of `r` the content takes: not wider than reads well
    Rect column(Rect r);

    // ---- the parts (each in its own file) --------------------------------------------------------------------------
    constexpr float kFooter = 76; // a row of buttons along the bottom of a page
    void drawFrame(Rect window);             // frame.cpp: the window's buttons, the pages along the top, the sidebar
    void drawSetup(Rect r);
    void drawHome(Rect r);
    void drawTask(Rect r);
    void drawPage(Rect r);                   // pages.cpp: Saves, Settings, Help
    void drawDialogs(Rect window);
    void drawToasts(Rect window);
    void drawGallery(Rect r);

    // the sidebar's entries on a page that has sections
    const std::vector<const char *> &pageSections(Page page);
    const char *pageHeading(Page page);
}
