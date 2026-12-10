// See settings_menu.h.
//
// The look (the player's wish, 2026-12-09): black and Rockstar orange, laid out like a launcher's settings - the
// Rockstar Games Launcher and zro's Ignition launcher as the references (colours and arrangement only). A black sidebar
// with the fork's mark and the pages in groups (Video, Game, Controls, Extras), the page's title and a line on what it
// holds, each section a card of rows (label left, control right: switches, segmented choices, sliders, key fields),
// a fixed help panel for the selected row and the keys as key caps. Fixed heights so nothing shifts under the mouse
// (docs/SETTINGS_MENU_WIDESCREEN.md, Menu v2).
#include "ui/settings_menu.h"

#include "platform/platform.h"
#include "runtime/ps2_control.h"
#include "settings/settings.h"
#include "ui/ui_theme.h"

#include "imgui.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <initializer_list>
#include <cctype>
#include <iterator>
#include <string>
#include <vector>

namespace ui
{
    namespace
    {
        bool g_open = false;
        bool g_releaseWait = false;  // closed, but the keys / buttons that closed it are still down
        bool g_chordWasDown = false; // Back + Start
        bool g_popupWasOpen = false; // a combo's list: Escape / B close it, not the menu
        bool g_wasFocused = false;   // the menu window had focus last frame
        bool g_focusWindow = false;
        int g_page = 0, g_selectPage = -1;
        std::string g_capturing;     // the Key setting waiting for a key press
        bool g_captureArmed = false; // every key / button was let go since the capture started (the click that began it)
        bool g_mouseHold = false;    // a binding was just made: the menu ignores the mouse until everything is let go
        std::string g_confirming;    // the Action setting waiting for its second click
        double g_confirmUntil = 0.0;
        float g_scrollTo = -1.0f;    // scrollSettingsMenu, at the next frame
        std::string g_helpKey;       // the row whose help shows: the last one hovered or navigated to (kept in between)
        std::string g_navFocused;    // the row whose control had keyboard / gamepad focus last frame

        using platform::keyName;

        // Keys the menu keys may not take: the menu's own (Escape, Enter, arrows, Q / E, Backspace, Space), the
        // modifiers and the mouse. Clashes with control bindings are the group's business (settings::Spec::group).
        bool bindable(int key)
        {
            using namespace platform;
            static constexpr int kTaken[] = {KEY_ESCAPE, KEY_ENTER, KEY_KP_ENTER, KEY_BACKSPACE, KEY_SPACE, KEY_Q, KEY_E};
            if (std::find(std::begin(kTaken), std::end(kTaken), key) != std::end(kTaken) || (key >= KEY_RIGHT && key <= KEY_UP) ||
                key >= KEY_LEFT_SHIFT)
                return false;
            return std::string(keyName(key)) != "?";
        }

        // A control binding takes any key, mouse button or wheel notch with a name but Escape (which cancels). Either
        // Shift / Ctrl / Alt is stored as the left one and Keypad Enter as Enter: the bindings take both sides
        // (game/vcs_input.cpp).
        int bindingKey(int key)
        {
            using namespace platform;
            switch (key)
            {
            case KEY_RIGHT_SHIFT: return KEY_LEFT_SHIFT;
            case KEY_RIGHT_CONTROL: return KEY_LEFT_CONTROL;
            case KEY_RIGHT_ALT: return KEY_LEFT_ALT;
            case KEY_KP_ENTER: return KEY_ENTER;
            default: return key == KEY_ESCAPE || std::string(keyName(key)) == "?" ? 0 : key;
            }
        }

        const settings::Spec *findSpec(const std::string &key)
        {
            for (const settings::Spec &s : settings::all())
                if (s.key == key)
                    return &s;
            return nullptr;
        }

        // Binds `key` to `s`, keeping the keys of its group exclusive: an optional setting that had it loses it, a
        // required one (the menu keys) refuses the change. A required key is exclusive across groups too (the driving
        // keys, a group of their own, may share the on-foot keys but not the menu keys). False (with the reason in
        // g_refusal) when refused.
        std::string g_refusal;

        // Two groups clash when they share a name: a group may be a list ("foot,car": keys that work both on foot and
        // in a vehicle clash with each).
        bool sameGroup(const std::string &a, const std::string &b)
        {
            auto names = [](const std::string &g) {
                std::vector<std::string> out;
                for (size_t at = 0; at <= g.size();)
                {
                    const size_t comma = std::min(g.find(',', at), g.size());
                    out.push_back(g.substr(at, comma - at));
                    at = comma + 1;
                }
                return out;
            };
            const std::vector<std::string> nb = names(b);
            for (const std::string &n : names(a))
                if (std::find(nb.begin(), nb.end(), n) != nb.end())
                    return true;
            return false;
        }

        // As the PC games' Controls menu (DeleteMatchingActionInitiators): the controls that clash with `s` (a group they
        // share: keys that work at the same moment) lose the key, the others keep it - a key does one thing per
        // situation. The PC games say nothing; g_shared names what lost it.
        std::string g_shared;
        bool bindKey(const settings::Spec &s, int key)
        {
            std::string taken;
            if (key != 0 && !s.group.empty())
                for (const settings::Spec &o : settings::all())
                    if (&o != &s && o.type == settings::Type::Key && !o.group.empty() &&
                        (sameGroup(o.group, s.group) || !o.optional || !s.optional) && settings::value(o.key) == key)
                    {
                        if (!o.optional || !s.optional) // a menu key never takes a control's key, nor gives its own
                        {
                            g_refusal = std::string(keyName(key)) + " is already \"" + o.label + "\" (" + o.page + ").";
                            return false;
                        }
                        if (o.partner.empty() && o.hidden) // a second slot: named by its row's label
                            for (const settings::Spec &row : settings::all())
                                if (row.partner == o.key)
                                {
                                    if (&row != &s)
                                        taken += (taken.empty() ? "" : ", ") + row.label + " (" + row.section + ")";
                                    break;
                                }
                        if (!o.hidden && o.partner != s.key) // not this action's own other slot
                            taken += (taken.empty() ? "" : ", ") + o.label + " (" + o.section + ")";
                        settings::set(o.key, 0);
                    }
            g_refusal.clear();
            g_shared = taken.empty() ? "" : std::string(keyName(key)) + " taken from: " + taken + ".";
            return settings::set(s.key, key);
        }

        bool gamepadDown(platform::GamepadButton b) { return platform::gamepadConnected() && platform::gamepadButton(b); }

        bool anyInputHeld()
        {
            for (int k = 1; k < platform::KEY_COUNT; ++k)
                if (platform::keyDown(k))
                    return true;
            for (int b = 0; b < platform::GAMEPAD_BUTTON_COUNT; ++b)
                if (gamepadDown(static_cast<platform::GamepadButton>(b)))
                    return true;
            return platform::mouseDown(platform::MOUSE_LEFT) || platform::mouseDown(platform::MOUSE_RIGHT);
        }

        void open()
        {
            settings::refresh();
            g_open = true;
            g_focusWindow = true;
            g_capturing.clear();
            g_confirming.clear();
            g_refusal.clear();
            g_shared.clear();
            g_helpKey.clear();
            g_navFocused.clear();
            ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad;
        }

        void close()
        {
            g_open = false;
            g_releaseWait = true; // the game would otherwise see Escape / B / Start held
            g_capturing.clear();
            ImGui::GetIO().ConfigFlags &= ~(ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad);
        }

        bool restartPending(const settings::Spec &s) { return s.apply == settings::Apply::Restart && settings::changedSinceStart(s.key); }

        // What the help area shows for a setting.
        std::string helpText(const settings::Spec &s)
        {
            std::string text = s.help;
            if (s.apply == settings::Apply::Restart)
                text += " Applies the next time the game starts.";
            if (settings::overridden(s.key))
                text += " Locked: the environment variable " + s.env + " sets it for this run (tools/run.py sets some for "
                        "test runs); start the game without it to change it here.";
            else if (s.locked && s.locked())
                text += " " + s.lockedNote;
            if (s.type == settings::Type::Key && s.optional)
                text += " Click, then press a key or mouse button or turn the wheel (Esc: cancel). Right-click: clear.";
            return text;
        }

        // Formats an integer setting's value using Spec::format ("%d", "%d%%", "Priority %d", ...).
        std::string formatInt(const std::string &fmt, int v)
        {
            if (fmt.empty())
                return std::to_string(v);
            std::string out;
            out.reserve(fmt.size() + 12);
            for (size_t i = 0; i < fmt.size(); ++i)
            {
                if (fmt[i] == '%' && i + 1 < fmt.size())
                {
                    if (fmt[i + 1] == '%')
                    {
                        out.push_back('%');
                        ++i;
                        continue;
                    }
                    if (fmt[i + 1] == 'd' || fmt[i + 1] == 'i')
                    {
                        out += std::to_string(v);
                        ++i;
                        continue;
                    }
                }
                out.push_back(fmt[i]);
            }
            return out;
        }

        // A page's sections: the layout's order (settings::setLayout, main.cpp), then registration order.
        std::vector<std::string> sections(const std::string &page) { return settings::sections(page); }

        // ---- Pages: their names in the menu, their groups in the page list, a line on what each holds ------------------
        // (the menu's own words: the registry's page names - in vcs.ini nowhere, in the tools and docs as Page > Section -
        // stay as they are)
        struct PageInfo
        {
            const char *page, *label, *group, *blurb;
        };
        constexpr PageInfo kPages[] = {
            {"Display", "Display", "VIDEO", "Presets, window, aspect ratio, HUD, cutscenes and frame rate."},
            {"Graphics", "Graphics", "VIDEO", "Resolution, anti-aliasing, effects, fog, texture packs and the renderer."},
            {"World", "World Detail", "VIDEO", "Draw distance, traffic and people, details and streaming memory."},
            {"Game", "Gameplay", "GAME", "Combat, the weapon wheel, map and saving, button prompts and subtitles."},
            {"Audio", "Audio", "GAME", "Volume levels and speakers."},
            {"Keyboard", "Keyboard & Mouse", "CONTROLS", "Keys for every situation, the mouse, the menus and shortcuts."},
            {"Gamepad", "Gamepad", "CONTROLS", "Buttons for every situation, sticks, triggers and vibration."},
            {"Mods", "Mods", "EXTRAS", "The mod loader and the mods it found."},
            {"Advanced", "Advanced", "EXTRAS", "Diagnostics and resetting everything."},
        };

        const PageInfo *pageInfo(const std::string &page)
        {
            for (const PageInfo &p : kPages)
                if (page == p.page)
                    return &p;
            return nullptr;
        }
        std::string pageLabel(const std::string &page) { const PageInfo *p = pageInfo(page); return p ? p->label : page; }
        const char *pageGroup(const std::string &page) { const PageInfo *p = pageInfo(page); return p ? p->group : "MORE"; }

        // "Fighting (fists or melee, Target held)": the heading "FIGHTING", the caption "Fists or melee, Target held"
        void splitSection(const std::string &section, std::string &title, std::string &caption)
        {
            const size_t open = section.find(" (");
            title = open == std::string::npos ? section : section.substr(0, open);
            caption.clear();
            if (open != std::string::npos && section.back() == ')')
            {
                caption = section.substr(open + 2, section.size() - open - 3);
                if (!caption.empty())
                    caption[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(caption[0])));
            }
            for (char &c : title)
                c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        }

        // ---- Controls: black and Rockstar orange ------------------------------------------------------------------------
        // Every control draws itself into its item's rectangle; keyboard / gamepad focus is ImGui's nav cursor (orange).

        // A switch: right-aligned with "On" / "Off" beside it when fullWidth > 0, inline when 0.
        bool toggleSwitch(const char *id, bool &on, float fullWidth, float s)
        {
            using namespace palette;
            const float frameH = ImGui::GetFrameHeight();
            const float w = 40.0f * s, h = 22.0f * s;
            const float stateSize = 13.0f * s;
            ImFont *semi = fontSemibold();
            const float gap = 12.0f * s;
            const float hitW = fullWidth > 0.0f ? fullWidth : w;

            const bool clicked = ImGui::InvisibleButton(id, ImVec2(hitW, frameH));
            if (clicked)
                on = !on;
            const bool hovered = ImGui::IsItemHovered();
            const ImVec2 rMin = ImGui::GetItemRectMin(), rMax = ImGui::GetItemRectMax();
            const float cy = (rMin.y + rMax.y) * 0.5f;
            const float x0 = fullWidth > 0.0f ? rMax.x - w : rMin.x;
            const ImVec2 p0(x0, cy - h * 0.5f), p1(x0 + w, cy + h * 0.5f);
            ImDrawList *dl = ImGui::GetWindowDrawList();
            const float alpha = ImGui::GetStyle().Alpha;

            dl->AddRectFilled(p0, p1, u32(on ? (hovered ? kAccentHi : kAccent) : (hovered ? kTrackHi : kTrack), alpha), h * 0.5f);
            const float kr = h * 0.5f - 3.0f * s;
            const float kx = on ? p1.x - 3.0f * s - kr : p0.x + 3.0f * s + kr;
            dl->AddCircleFilled(ImVec2(kx, cy), kr, u32(on ? kKnob : kKnobOff, alpha), 20);
            if (fullWidth > 0.0f)
            {
                const char *state = on ? "On" : "Off";
                const ImVec2 ts = semi->CalcTextSizeA(stateSize, FLT_MAX, 0.0f, state);
                dl->AddText(semi, stateSize, ImVec2(p0.x - gap - ts.x, cy - ts.y * 0.5f),
                            u32(on ? kText : kTextMuted, alpha), state);
            }
            return clicked;
        }

        // A slider: < track > and the value on the right. ImGui's SliderInt underneath (drag, Left / Right when focused).
        bool slider(const char *id, int &val, int minVal, int maxVal, const std::string &fmt, float width, float s,
                    bool &overItem, bool &focusedOut)
        {
            using namespace palette;
            ImFont *semi = fontSemibold();
            const float frameH = ImGui::GetFrameHeight();
            const float valSize = 13.5f * s;
            const std::string maxSample = formatInt(fmt, std::abs(minVal) > std::abs(maxVal) ? minVal : maxVal);
            const float valW = std::max(46.0f * s, semi->CalcTextSizeA(valSize, FLT_MAX, 0.0f, maxSample.c_str()).x + 10.0f * s);
            const float chevW = 22.0f * s;
            const float trackHitW = std::max(48.0f * s, width - valW - chevW * 2.0f);
            const ImVec2 origin = ImGui::GetCursorScreenPos();
            const float cy = origin.y + frameH * 0.5f;
            const float alpha = ImGui::GetStyle().Alpha;
            ImDrawList *dl = ImGui::GetWindowDrawList();
            bool changed = false;
            const int step = std::max(1, (maxVal - minVal) >= 100 ? 5 : 1);

            ImGui::PushID(id);
            ImGui::SetCursorScreenPos(origin);
            ImGui::PushItemFlag(ImGuiItemFlags_NoNav, true);
            const bool decClick = ImGui::InvisibleButton("##dec", ImVec2(chevW, frameH));
            const bool decHover = ImGui::IsItemHovered();
            ImGui::PopItemFlag();
            overItem = overItem || ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled);
            if (decClick && val > minVal)
            {
                val = std::max(minVal, val - step);
                changed = true;
            }
            drawChevron(dl, ImVec2(origin.x + chevW * 0.5f, cy), false, s * 0.7f, u32(decHover ? kText : kTextMuted, alpha));

            ImGui::SetCursorScreenPos(ImVec2(origin.x + chevW, origin.y));
            for (ImGuiCol c : {ImGuiCol_FrameBg, ImGuiCol_FrameBgHovered, ImGuiCol_FrameBgActive, ImGuiCol_SliderGrab,
                               ImGuiCol_SliderGrabActive, ImGuiCol_Border})
                ImGui::PushStyleColor(c, ImVec4(0, 0, 0, 0));
            ImGui::SetNextItemWidth(trackHitW);
            if (ImGui::SliderInt("##track", &val, minVal, maxVal, "", ImGuiSliderFlags_AlwaysClamp | ImGuiSliderFlags_NoInput))
                changed = true;
            ImGui::PopStyleColor(6);
            const bool hovered = ImGui::IsItemHovered();
            const bool active = ImGui::IsItemActive();
            overItem = overItem || ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled);
            focusedOut = focusedOut || ImGui::IsItemFocused();

            const ImVec2 rMin = ImGui::GetItemRectMin(), rMax = ImGui::GetItemRectMax();
            const float pad = 9.0f * s, trackH = 4.0f * s;
            const float tx0 = rMin.x + pad, tx1 = std::max(tx0 + trackH, rMax.x - pad);
            const float t = std::clamp(static_cast<float>(val - minVal) / static_cast<float>(std::max(1, maxVal - minVal)), 0.0f, 1.0f);
            const float knobX = tx0 + (tx1 - tx0) * t;
            dl->AddRectFilled(ImVec2(tx0, cy - trackH * 0.5f), ImVec2(tx1, cy + trackH * 0.5f), u32(hovered ? kTrackHi : kTrack, alpha),
                              trackH * 0.5f);
            if (t > 0.002f)
                dl->AddRectFilled(ImVec2(tx0, cy - trackH * 0.5f), ImVec2(std::max(tx0 + trackH, knobX), cy + trackH * 0.5f),
                                  u32(active ? kAccentLo : kAccent, alpha), trackH * 0.5f);
            const float kr = (hovered || active) ? 8.0f * s : 7.0f * s;
            dl->AddCircleFilled(ImVec2(knobX, cy), kr, u32(kKnob, alpha), 24);
            if (active)
                dl->AddCircle(ImVec2(knobX, cy), kr + 2.5f * s, u32(kAccent, 0.55f * alpha), 24, 2.0f * s);

            ImGui::SetCursorScreenPos(ImVec2(origin.x + chevW + trackHitW, origin.y));
            ImGui::PushItemFlag(ImGuiItemFlags_NoNav, true);
            const bool incClick = ImGui::InvisibleButton("##inc", ImVec2(chevW, frameH));
            const bool incHover = ImGui::IsItemHovered();
            ImGui::PopItemFlag();
            overItem = overItem || ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled);
            if (incClick && val < maxVal)
            {
                val = std::min(maxVal, val + step);
                changed = true;
            }
            drawChevron(dl, ImVec2(origin.x + chevW + trackHitW + chevW * 0.5f, cy), true, s * 0.7f,
                        u32(incHover ? kText : kTextMuted, alpha));
            ImGui::PopID();

            const std::string valText = formatInt(fmt, val);
            const ImVec2 ts = semi->CalcTextSizeA(valSize, FLT_MAX, 0.0f, valText.c_str());
            dl->AddText(semi, valSize, ImVec2(origin.x + width - ts.x, cy - ts.y * 0.5f), u32(kText, alpha), valText.c_str());
            return changed;
        }

        // A choice: segments side by side when they fit (Ignition's segmented control: the chosen one filled orange),
        // else a < Value > selector. Either way one focusable item: Left / Right step, Enter / A the next.
        bool choice(const settings::Spec &s, int v, float width, float scale, bool &overItem, bool &focusedOut)
        {
            using namespace palette;
            const int n = static_cast<int>(s.choices.size());
            if (n <= 0)
                return false;
            int idx = 0;
            for (int i = 0; i < n; ++i)
                if (s.choices[static_cast<size_t>(i)].value == v)
                    idx = i;

            ImFont *semi = fontSemibold();
            const float fontSize = 13.0f * scale;
            const float frameH = ImGui::GetFrameHeight();
            const float segW = width / static_cast<float>(n);
            bool segmented = n <= 4;
            for (int i = 0; segmented && i < n; ++i)
                segmented = semi->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, s.choices[static_cast<size_t>(i)].label.c_str()).x +
                                14.0f * scale <= segW;

            const ImVec2 origin = ImGui::GetCursorScreenPos();
            const ImVec2 p1(origin.x + width, origin.y + frameH);
            const float alpha = ImGui::GetStyle().Alpha;
            const float round = 6.0f * scale;
            ImDrawList *dl = ImGui::GetWindowDrawList();
            const ImVec2 mouse = ImGui::GetMousePos();
            int nextIdx = idx;

            if (segmented)
            {
                const bool clicked = ImGui::InvisibleButton("##seg", ImVec2(width, frameH));
                const bool hovered = ImGui::IsItemHovered();
                const bool focused = ImGui::IsItemFocused();
                overItem = overItem || ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled);
                focusedOut = focusedOut || focused;
                const int under = hovered ? std::clamp(static_cast<int>((mouse.x - origin.x) / segW), 0, n - 1) : -1;
                if (clicked)
                    nextIdx = ImGui::IsMouseReleased(ImGuiMouseButton_Left) && under >= 0 ? under : (idx + 1) % n;
                if (focused && (ImGui::IsKeyPressed(ImGuiKey_LeftArrow, true) || ImGui::IsKeyPressed(ImGuiKey_GamepadDpadLeft, true)))
                    nextIdx = std::max(0, idx - 1);
                if (focused && (ImGui::IsKeyPressed(ImGuiKey_RightArrow, true) || ImGui::IsKeyPressed(ImGuiKey_GamepadDpadRight, true)))
                    nextIdx = std::min(n - 1, idx + 1);

                dl->AddRectFilled(origin, p1, u32(kField, alpha), round);
                dl->AddRect(origin, p1, u32(hovered ? kBorderHi : kBorder, alpha), round, 0, 1.0f);
                for (int i = 0; i < n; ++i)
                {
                    const float x0 = origin.x + segW * static_cast<float>(i);
                    const ImVec2 a(x0 + 3.0f * scale, origin.y + 3.0f * scale), b(x0 + segW - 3.0f * scale, p1.y - 3.0f * scale);
                    const bool sel = i == idx;
                    if (sel)
                        dl->AddRectFilled(a, b, u32(i == under ? kAccentHi : kAccent, alpha), round - 2.0f * scale);
                    else if (i == under)
                        dl->AddRectFilled(a, b, u32(kFieldHi, alpha), round - 2.0f * scale);
                    const std::string &label = s.choices[static_cast<size_t>(i)].label;
                    const ImVec2 ts = semi->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, label.c_str());
                    dl->AddText(semi, fontSize, ImVec2(x0 + (segW - ts.x) * 0.5f, origin.y + (frameH - ts.y) * 0.5f),
                                u32(sel ? kOnAccent : (i == under ? kText : kTextMuted), alpha), label.c_str());
                }
            }
            else
            {
                const float chevW = 30.0f * scale;
                const float valW = std::max(40.0f * scale, width - chevW * 2.0f);
                ImGui::PushItemFlag(ImGuiItemFlags_NoNav, true);
                const bool prevClick = ImGui::InvisibleButton("##prev", ImVec2(chevW, frameH));
                const bool prevHover = ImGui::IsItemHovered();
                ImGui::PopItemFlag();
                overItem = overItem || ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled);
                ImGui::SetCursorScreenPos(ImVec2(origin.x + chevW, origin.y));
                const bool valClick = ImGui::InvisibleButton("##val", ImVec2(valW, frameH));
                const bool valHover = ImGui::IsItemHovered();
                const bool focused = ImGui::IsItemFocused();
                overItem = overItem || ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled);
                focusedOut = focusedOut || focused;
                ImGui::SetCursorScreenPos(ImVec2(origin.x + chevW + valW, origin.y));
                ImGui::PushItemFlag(ImGuiItemFlags_NoNav, true);
                const bool nextClick = ImGui::InvisibleButton("##next", ImVec2(chevW, frameH));
                const bool nextHover = ImGui::IsItemHovered();
                ImGui::PopItemFlag();
                overItem = overItem || ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled);

                const bool keyLeft = focused && (ImGui::IsKeyPressed(ImGuiKey_LeftArrow, true) ||
                                                 ImGui::IsKeyPressed(ImGuiKey_GamepadDpadLeft, true));
                const bool keyRight = focused && (ImGui::IsKeyPressed(ImGuiKey_RightArrow, true) ||
                                                  ImGui::IsKeyPressed(ImGuiKey_GamepadDpadRight, true));
                if (prevClick || keyLeft)
                    nextIdx = (idx + n - 1) % n;
                else if (nextClick || valClick || keyRight)
                    nextIdx = (idx + 1) % n;

                const bool any = prevHover || valHover || nextHover;
                dl->AddRectFilled(origin, p1, u32(any ? kFieldHi : kField, alpha), round);
                dl->AddRect(origin, p1, u32(any ? kBorderHi : kBorder, alpha), round, 0, 1.0f);
                drawChevron(dl, ImVec2(origin.x + chevW * 0.5f, origin.y + frameH * 0.5f), false, scale * 0.7f,
                            u32(prevHover ? kAccent : kTextMuted, alpha));
                drawChevron(dl, ImVec2(origin.x + chevW + valW + chevW * 0.5f, origin.y + frameH * 0.5f), true, scale * 0.7f,
                            u32(nextHover ? kAccent : kTextMuted, alpha));
                const std::string &label = s.choices[static_cast<size_t>(idx)].label;
                const ImVec2 ts = semi->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, label.c_str());
                dl->PushClipRect(ImVec2(origin.x + chevW, origin.y), ImVec2(origin.x + chevW + valW, p1.y), true);
                dl->AddText(semi, fontSize, ImVec2(origin.x + chevW + (valW - ts.x) * 0.5f, origin.y + (frameH - ts.y) * 0.5f),
                            u32(kText, alpha), label.c_str());
                dl->PopClipRect();
            }

            if (nextIdx != idx)
            {
                settings::set(s.key, s.choices[static_cast<size_t>(nextIdx)].value);
                return true;
            }
            return false;
        }

        // A field-like button (keys, actions): the style colours for one.
        int pushFieldStyle(uint32_t bg, uint32_t bgHover, uint32_t border, uint32_t text)
        {
            using namespace palette;
            ImGui::PushStyleColor(ImGuiCol_Button, rgba(bg));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, rgba(bgHover));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, rgba(kSurfaceSel));
            ImGui::PushStyleColor(ImGuiCol_Border, rgba(border));
            ImGui::PushStyleColor(ImGuiCol_Text, rgba(text));
            return 5;
        }

        // One key button: its key's name, or "Press a key..." while it waits for one. `note` runs right after the button.
        template <typename Note> void keySlot(const settings::Spec &s, float width, float scale, Note note)
        {
            using namespace palette;
            const int v = settings::value(s.key);
            const bool capturing = g_capturing == s.key;
            ImGui::PushFont(fontSemibold(), 13.0f * scale);
            if (capturing)
            {
                const int pushed = pushFieldStyle(kFieldHi, kFieldHi, kAccent, kAccent);
                ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.5f * scale);
                ImGui::Button(s.optional ? "Press a key or button... (Esc)###k" : "Press a key... (Esc: cancel)###k",
                              ImVec2(width, 0));
                ImGui::PopStyleVar();
                ImGui::PopStyleColor(pushed);
                ImGui::PopFont();
                note();
                if (!g_captureArmed)
                {
                    g_captureArmed = !anyInputHeld(); // the click / Enter that started it is let go first
                    return;
                }
                const bool clickedAway = !s.optional && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !ImGui::IsItemHovered();
                if (platform::keyPressed(platform::KEY_ESCAPE) || clickedAway || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false))
                {
                    g_capturing.clear();
                    return;
                }
                for (int k = 1; k < platform::KEY_COUNT; ++k)
                {
                    if (!platform::keyPressed(k))
                        continue;
                    const int key = s.optional ? bindingKey(k) : (bindable(k) ? k : 0);
                    if (key == 0)
                        continue;
                    bindKey(s, key);
                    g_capturing.clear();
                    g_mouseHold = s.optional;
                    break;
                }
                return;
            }
            const char *name = v == 0 ? "-" : keyName(v);
            const int pushed = pushFieldStyle(kField, kFieldHi, kBorder, v == 0 ? kTextMuted : kText);
            ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
            const bool pressed = ImGui::Button((std::string(name) + "###k").c_str(), ImVec2(width, 0));
            ImGui::PopStyleVar();
            ImGui::PopStyleColor(pushed);
            ImGui::PopFont();
            note();
            if (pressed)
            {
                g_capturing = s.key;
                g_captureArmed = false;
                g_refusal.clear();
                g_shared.clear();
            }
            if (s.optional && ImGui::IsItemHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Right))
                settings::set(s.key, 0);
        }

        // The rows' measures: fixed, so a page's layout never changes under the mouse (Menu v2).
        float rowHeight(float scale) { return ImGui::GetFrameHeight() + 17.0f * scale; }

        // One row of a section's card: the label on the left, the control on the right.
        void row(const settings::Spec &s, bool last, float left, float right, float ctrlX, float ctrlW, float scale,
                 std::string &focusedNow)
        {
            using namespace palette;
            const ImGuiStyle &style = ImGui::GetStyle();
            const bool byEnv = settings::overridden(s.key);
            const bool bySetting = !byEnv && s.locked && s.locked(); // another setting decides it for now
            const bool locked = byEnv || bySetting;
            const int v = bySetting ? s.lockedValue : settings::value(s.key);

            const float frameH = ImGui::GetFrameHeight();
            const float rowH = rowHeight(scale);
            const float padY = (rowH - frameH) * 0.5f;
            const float rowTop = ImGui::GetCursorScreenPos().y;
            const float rowBot = rowTop + rowH;

            ImDrawList *dl = ImGui::GetWindowDrawList();
            const ImVec2 mouse = ImGui::GetMousePos();
            const bool hoveredRow = ImGui::IsWindowHovered() && mouse.x >= left && mouse.x <= right && mouse.y >= rowTop &&
                                    mouse.y < rowBot;
            const bool selectedRow = g_helpKey == s.key;
            const bool activeRow = selectedRow || hoveredRow;

            if (selectedRow || hoveredRow)
                dl->AddRectFilled(ImVec2(left + 1.0f, rowTop), ImVec2(right - 1.0f, rowBot), u32(selectedRow ? kSurfaceSel : kSurfaceHi));
            if (selectedRow)
                dl->AddRectFilled(ImVec2(left + 1.0f, rowTop + 8.0f * scale), ImVec2(left + 1.0f + 3.0f * scale, rowBot - 8.0f * scale),
                                  u32(kAccent), 1.5f * scale);
            if (!last)
                dl->AddLine(ImVec2(left + 18.0f * scale, rowBot - 0.5f), ImVec2(right - 18.0f * scale, rowBot - 0.5f), u32(kDivider));

            // a mod's row: its switch on the left, its slider (the partner) as the control
            const settings::Spec *partner = s.partner.empty() ? nullptr : findSpec(s.partner);
            const bool isModRow = s.type == settings::Type::Toggle && partner && partner->type == settings::Type::Integer;

            float labelX = left + 20.0f * scale;
            bool overItem = false;
            bool itemFocused = false;
            auto noteItem = [&] {
                overItem = overItem || ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled);
                if (ImGui::IsItemFocused())
                    itemFocused = true;
            };

            ImGui::PushID(s.key.c_str());
            if (isModRow)
            {
                ImGui::BeginDisabled(locked);
                ImGui::SetCursorScreenPos(ImVec2(left + 18.0f * scale, rowTop + padY));
                bool on = v != 0;
                if (toggleSwitch("##v", on, 0.0f, scale))
                    settings::set(s.key, on ? 1 : 0);
                noteItem();
                ImGui::EndDisabled();
                labelX = left + 18.0f * scale + 40.0f * scale + 14.0f * scale;
            }

            // the label, clipped so a long one never runs into the control
            {
                ImFont *semi = fontSemibold();
                const float size = 14.5f * scale;
                const std::string text = byEnv ? s.label + "  (" + s.env + ")" : s.label;
                const ImVec2 ts = semi->CalcTextSizeA(size, FLT_MAX, 0.0f, text.c_str());
                const float ty = rowTop + (rowH - ts.y) * 0.5f;
                dl->PushClipRect(ImVec2(labelX - 2.0f * scale, rowTop), ImVec2(ctrlX - 10.0f * scale, rowBot), true);
                dl->AddText(semi, size, ImVec2(labelX, ty), u32(locked ? kTextFaint : (activeRow ? kText : kTextBody)), text.c_str());
                if (restartPending(s)) // applies at the next start: an orange dot after the label
                    dl->AddCircleFilled(ImVec2(labelX + ts.x + 9.0f * scale, rowTop + rowH * 0.5f), 3.2f * scale, u32(kAccent), 12);
                dl->PopClipRect();
            }

            ImGui::SetCursorScreenPos(ImVec2(ctrlX, rowTop + padY));
            ImGui::BeginDisabled(locked);
            switch (s.type)
            {
            case settings::Type::Toggle:
            {
                if (isModRow)
                {
                    ImGui::BeginDisabled(v == 0 || settings::overridden(partner->key));
                    int edited = settings::value(partner->key);
                    if (slider("##partner", edited, partner->min, partner->max, partner->format, ctrlW, scale, overItem, itemFocused))
                        settings::set(partner->key, edited);
                    ImGui::EndDisabled();
                }
                else
                {
                    bool on = v != 0;
                    if (toggleSwitch("##v", on, ctrlW, scale))
                        settings::set(s.key, on ? 1 : 0);
                    noteItem();
                }
                break;
            }
            case settings::Type::Choice:
                choice(s, v, ctrlW, scale, overItem, itemFocused);
                break;
            case settings::Type::Integer:
            {
                int edited = v;
                if (slider("##v", edited, s.min, s.max, s.format, ctrlW, scale, overItem, itemFocused))
                    settings::set(s.key, edited);
                break;
            }
            case settings::Type::Key:
            {
                // a mirror row binds the setting it shows (so its group's keys stay exclusive as on its own page)
                const settings::Spec *mirrored = s.mirror.empty() ? nullptr : findSpec(s.mirror);
                const settings::Spec &keyed = mirrored ? *mirrored : s;
                const settings::Spec *second = keyed.partner.empty() ? nullptr : findSpec(keyed.partner);
                const float gap = style.ItemSpacing.x;
                const float width = second ? (ctrlW - gap) * 0.5f : ctrlW;
                keySlot(keyed, width, scale, noteItem);
                if (second)
                {
                    ImGui::SameLine(0.0f, gap);
                    ImGui::PushID(1);
                    keySlot(*second, ctrlW - width - gap, scale, noteItem);
                    ImGui::PopID();
                }
                break;
            }
            case settings::Type::Action:
            {
                const bool confirming = g_confirming == s.key && ImGui::GetTime() < g_confirmUntil;
                const std::string text = confirming ? "Click again to confirm" : (s.button.empty() ? s.label : s.button);
                ImGui::PushFont(fontSemibold(), 13.0f * scale);
                const int pushed = confirming ? pushFieldStyle(0x2A1311u, 0x3A1714u, kDanger, kDangerText)
                                              : pushFieldStyle(kSurfaceHi, kSurfaceSel, kBorderHi, kText);
                ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
                const bool pressed = ImGui::Button((text + "###v").c_str(), ImVec2(ctrlW, 0));
                ImGui::PopStyleVar();
                ImGui::PopStyleColor(pushed);
                ImGui::PopFont();
                noteItem();
                if (pressed)
                {
                    if (s.confirm && !confirming)
                    {
                        g_confirming = s.key;
                        g_confirmUntil = ImGui::GetTime() + 3.0;
                    }
                    else
                    {
                        g_confirming.clear();
                        if (s.onChange)
                            s.onChange(0);
                    }
                }
                break;
            }
            }
            ImGui::EndDisabled();
            ImGui::PopID();

            if (itemFocused)
                focusedNow = s.key;
            ImGui::SetCursorScreenPos(ImVec2(left, rowBot));

            const ImGuiIO &io = ImGui::GetIO();
            if (hoveredRow && (io.MouseDelta.x != 0.0f || io.MouseDelta.y != 0.0f || ImGui::IsMouseClicked(ImGuiMouseButton_Left) ||
                               g_helpKey.empty()))
                g_helpKey = s.key;
            if (hoveredRow && !overItem && !locked && s.type == settings::Type::Toggle && !g_popupWasOpen &&
                ImGui::IsMouseClicked(ImGuiMouseButton_Left))
                settings::set(s.key, v != 0 ? 0 : 1);
        }

        // One tile of a section of buttons alone (the presets): its label on it, the help when pointed at or focused.
        void actionTile(const settings::Spec &s, ImVec2 pos, ImVec2 size, float scale, std::string &focusedNow)
        {
            using namespace palette;
            const bool locked = settings::overridden(s.key) || (s.locked && s.locked());
            const bool confirming = g_confirming == s.key && ImGui::GetTime() < g_confirmUntil;
            const bool sel = g_helpKey == s.key;
            ImGui::SetCursorScreenPos(pos);
            ImGui::PushID(s.key.c_str());
            ImGui::BeginDisabled(locked);
            ImGui::PushFont(fontSemibold(), 13.5f * scale);
            const int pushed = confirming ? pushFieldStyle(0x2A1311u, 0x3A1714u, kDanger, kDangerText)
                                          : pushFieldStyle(kField, kFieldHi, sel ? kAccent : kBorder, sel ? kText : kTextBody);
            ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, sel ? 1.5f * scale : 1.0f);
            const bool pressed = ImGui::Button(((confirming ? std::string("Click again to confirm") : s.label) + "###t").c_str(), size);
            ImGui::PopStyleVar();
            ImGui::PopStyleColor(pushed);
            ImGui::PopFont();
            const bool hovered = ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled);
            const bool focused = ImGui::IsItemFocused();
            ImGui::EndDisabled();
            ImGui::PopID();
            if (pressed)
            {
                if (s.confirm && !confirming)
                {
                    g_confirming = s.key;
                    g_confirmUntil = ImGui::GetTime() + 3.0;
                }
                else
                {
                    g_confirming.clear();
                    if (s.onChange)
                        s.onChange(0);
                }
            }
            if (focused)
                focusedNow = s.key;
            const ImGuiIO &io = ImGui::GetIO();
            if (hovered && (io.MouseDelta.x != 0.0f || io.MouseDelta.y != 0.0f || ImGui::IsMouseClicked(ImGuiMouseButton_Left) ||
                            g_helpKey.empty()))
                g_helpKey = s.key;
        }

        // A key cap ("Esc", "Q") and what it does, from the right edge leftwards; returns the new right edge.
        float keyHint(ImDrawList *dl, float right, float cy, float s, std::initializer_list<const char *> caps, const char *what)
        {
            using namespace palette;
            ImFont *semi = fontSemibold();
            const float capSize = 11.5f * s, textSize = 12.5f * s;
            const ImVec2 wts = semi->CalcTextSizeA(textSize, FLT_MAX, 0.0f, what);
            float x = right - wts.x;
            dl->AddText(semi, textSize, ImVec2(x, cy - wts.y * 0.5f), u32(kTextMuted), what);
            x -= 8.0f * s;
            for (auto it = std::rbegin(caps); it != std::rend(caps); ++it)
            {
                const ImVec2 cts = semi->CalcTextSizeA(capSize, FLT_MAX, 0.0f, *it);
                const float w = std::max(cts.x + 12.0f * s, 22.0f * s), h = 20.0f * s;
                const ImVec2 p0(x - w, cy - h * 0.5f), p1(x, cy + h * 0.5f);
                dl->AddRectFilled(p0, p1, u32(kSurfaceHi), 4.0f * s);
                dl->AddRect(p0, p1, u32(kBorderHi), 4.0f * s, 0, 1.0f);
                dl->AddText(semi, capSize, ImVec2(p0.x + (w - cts.x) * 0.5f, cy - cts.y * 0.5f), u32(kText), *it);
                x -= w + 4.0f * s;
            }
            return x - 18.0f * s;
        }
    }

    bool settingsMenuOpen() { return g_open; }

    void openSettingsMenu(const std::string &page)
    {
        const std::vector<std::string> pages = settings::pages();
        for (size_t i = 0; i < pages.size(); ++i)
            if (pages[i] == page)
                g_selectPage = static_cast<int>(i);
        if (!g_open)
            open();
    }

    void scrollSettingsMenu(float fraction) { g_scrollTo = std::clamp(fraction, 0.0f, 1.0f); }

    void closeSettingsMenu()
    {
        if (g_open)
            close();
    }
    bool settingsMenuBlocksInput() { return g_open || g_releaseWait; }
    bool settingsMenuWaitingForKey() { return g_open && !g_capturing.empty(); }

    void drawSettingsMenu()
    {
        if (ps2control::hiddenMode() && !g_open) // a hidden run opens it only through openSettingsMenu
        {
            g_releaseWait = false; // no physical input to wait for
            return;
        }

        const bool chord = gamepadDown(platform::GAMEPAD_BACK) && gamepadDown(platform::GAMEPAD_START);
        const bool chordPressed = chord && !g_chordWasDown;
        g_chordWasDown = chord;
        const int key = settings::value("controls.menu_key");
        const bool menuKey = g_capturing.empty() && (platform::keyPressed(key) || ps2control::keyPressed(key));
        if (menuKey || chordPressed)
            g_open ? close() : open();
        else if (g_open && g_capturing.empty() && !g_popupWasOpen &&
                 (ImGui::IsKeyPressed(ImGuiKey_Escape, false) || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false)))
            close();

        if (g_releaseWait && !anyInputHeld())
            g_releaseWait = false;
        if (g_mouseHold && !anyInputHeld())
            g_mouseHold = false;
        const settings::Spec *capturing = g_capturing.empty() ? nullptr : findSpec(g_capturing);
        ImGuiIO &io = ImGui::GetIO();
        if (g_open && ((capturing && capturing->optional) || g_mouseHold))
            io.ConfigFlags |= ImGuiConfigFlags_NoMouse;
        else
            io.ConfigFlags &= ~ImGuiConfigFlags_NoMouse;
        if (!g_open)
            return;

        const std::vector<std::string> pages = settings::pages();
        const int n = static_cast<int>(pages.size());
        if (n == 0)
            return;
        g_page = std::clamp(g_page, 0, n - 1);

        using namespace palette;
        const ImGuiViewport *vp = ImGui::GetMainViewport();
        const float s = std::clamp((vp->Size.y / 720.0f) * 0.85f, 0.72f, 3.4f);
        const float bodySize = 14.0f * s;

        // the game behind, dimmed (as a game's own pause / settings screens do)
        ImGui::GetBackgroundDrawList()->AddRectFilled(vp->Pos, ImVec2(vp->Pos.x + vp->Size.x, vp->Pos.y + vp->Size.y), u32(kScrim, 0.62f));

        ImGui::PushFont(fontRegular(), bodySize);
        ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0, 0, 0, 0)); // painted below (the sidebar and the body)
        ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0, 0, 0, 0));
        ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0, 0, 0, 0));
        ImGui::PushStyleColor(ImGuiCol_ScrollbarBg, ImVec4(0, 0, 0, 0));
        ImGui::PushStyleColor(ImGuiCol_ScrollbarGrab, rgba(kTrack));
        ImGui::PushStyleColor(ImGuiCol_ScrollbarGrabHovered, rgba(kTrackHi));
        ImGui::PushStyleColor(ImGuiCol_ScrollbarGrabActive, rgba(kAccent));
        ImGui::PushStyleColor(ImGuiCol_NavCursor, rgba(kAccent));
        ImGui::PushStyleColor(ImGuiCol_Text, rgba(kText));

        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 10.0f * s);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 6.0f * s);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(10.0f * s, 6.0f * s));
        ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarRounding, 3.0f * s);
        ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, 6.0f * s);
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8.0f * s, 5.0f * s));

        const ImVec2 winSize(std::min(vp->Size.x * 0.94f, 1080.0f * s), std::min(vp->Size.y * 0.90f, 650.0f * s));
        ImGui::SetNextWindowPos(ImVec2(vp->Pos.x + vp->Size.x * 0.5f, vp->Pos.y + vp->Size.y * 0.5f), ImGuiCond_Always,
                                ImVec2(0.5f, 0.5f));
        ImGui::SetNextWindowSize(winSize, ImGuiCond_Always);

        if (g_focusWindow || (!g_wasFocused && !g_popupWasOpen))
        {
            ImGui::SetNextWindowFocus();
            g_focusWindow = false;
        }
        const ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize |
                                       ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings |
                                       ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse;
        if (ImGui::Begin("Settings", nullptr, flags))
        {
            // LB / RB (or Q / E with the keyboard) switch pages
            if (n > 1 && g_capturing.empty() && !g_popupWasOpen)
            {
                if (ImGui::IsKeyPressed(ImGuiKey_GamepadL1, false) || ImGui::IsKeyPressed(ImGuiKey_Q, false))
                    g_selectPage = (g_page + n - 1) % n;
                if (ImGui::IsKeyPressed(ImGuiKey_GamepadR1, false) || ImGui::IsKeyPressed(ImGuiKey_E, false))
                    g_selectPage = (g_page + 1) % n;
            }
            if (g_selectPage >= 0 && g_selectPage < n)
            {
                if (g_selectPage != g_page)
                    g_helpKey.clear();
                g_page = g_selectPage;
            }
            g_selectPage = -1;

            const ImVec2 wPos = ImGui::GetWindowPos();
            const ImVec2 wSize = ImGui::GetWindowSize();
            const ImVec2 wEnd(wPos.x + wSize.x, wPos.y + wSize.y);
            ImDrawList *wdl = ImGui::GetWindowDrawList();
            ImFont *semi = fontSemibold();
            ImFont *reg = fontRegular();
            const float round = 10.0f * s;

            // ---- The frame: a black sidebar beside a near-black body ---------------------------------------------------
            const float sideW = std::clamp(228.0f * s, 170.0f * s, wSize.x * 0.27f);
            wdl->AddRectFilled(wPos, wEnd, u32(kWindow, 0.985f), round);
            wdl->AddRectFilled(wPos, ImVec2(wPos.x + sideW, wEnd.y), u32(kSidebar), round, ImDrawFlags_RoundCornersLeft);
            wdl->AddLine(ImVec2(wPos.x + sideW, wPos.y), ImVec2(wPos.x + sideW, wEnd.y), u32(kDivider), 1.0f);
            wdl->AddRect(wPos, wEnd, u32(kBorder), round, 0, 1.0f);

            // ---- The sidebar: the fork's mark and name, the pages in their groups, Reset page --------------------------
            const float sidePad = 14.0f * s;
            {
                // the mark: an orange tile with the initials (the fork's own; no one's logo)
                const float mark = 30.0f * s;
                const ImVec2 m0(wPos.x + sidePad + 4.0f * s, wPos.y + 22.0f * s);
                wdl->AddRectFilled(m0, ImVec2(m0.x + mark, m0.y + mark), u32(kAccent), 7.0f * s);
                const ImVec2 its = semi->CalcTextSizeA(13.5f * s, FLT_MAX, 0.0f, "MS");
                wdl->AddText(semi, 13.5f * s, ImVec2(m0.x + (mark - its.x) * 0.5f, m0.y + (mark - its.y) * 0.5f), u32(kOnAccent), "MS");
                const float tx = m0.x + mark + 11.0f * s;
                drawTracked(wdl, semi, 13.0f * s, ImVec2(tx, m0.y + 0.5f * s), u32(kText), "MIAMI STORIES", 1.1f * s);
                drawTracked(wdl, semi, 9.5f * s, ImVec2(tx, m0.y + 17.5f * s), u32(kAccent), "RECOMPILED", 2.2f * s);
            }

            const float listTop = wPos.y + 76.0f * s;
            const float resetH = 34.0f * s;
            const float listH = std::max(60.0f * s, wEnd.y - listTop - resetH - sidePad * 2.0f);
            // the pages fit the list without scrolling: shorter items in a low window
            int groups = 0;
            for (int i = 0; i < n; ++i)
                groups += i == 0 || std::string(pageGroup(pages[static_cast<size_t>(i)])) != pageGroup(pages[static_cast<size_t>(i - 1)]);
            const float groupsH = static_cast<float>(groups) * 24.0f * s + static_cast<float>(std::max(0, groups - 1)) * 12.0f * s;
            const float itemH = std::clamp((listH - groupsH) / static_cast<float>(n) - 2.0f * s, 24.0f * s, 34.0f * s);
            const float navFontSize = 14.0f * s;

            ImGui::SetCursorScreenPos(ImVec2(wPos.x, listTop));
            ImGui::PushItemFlag(ImGuiItemFlags_NoNav, true);
            if (ImGui::BeginChild("pages", ImVec2(sideW - 1.0f, listH), ImGuiChildFlags_None,
                                  ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoScrollbar))
            {
                ImDrawList *sdl = ImGui::GetWindowDrawList();
                const float availW = ImGui::GetContentRegionAvail().x;
                const float navX = ImGui::GetCursorScreenPos().x;
                float navY = ImGui::GetCursorScreenPos().y;
                std::string group;
                for (int i = 0; i < n; ++i)
                {
                    const std::string &page = pages[static_cast<size_t>(i)];
                    if (group != pageGroup(page))
                    {
                        group = pageGroup(page);
                        navY += i == 0 ? 0.0f : 12.0f * s;
                        drawTracked(sdl, semi, 10.5f * s, ImVec2(navX + sidePad + 8.0f * s, navY + 4.0f * s), u32(kTextMuted),
                                    group.c_str(), 1.6f * s);
                        navY += 24.0f * s;
                    }
                    const bool sel = i == g_page;
                    const ImVec2 p0(navX + sidePad, navY), p1(navX + availW - sidePad, navY + itemH);
                    ImGui::SetCursorScreenPos(p0);
                    ImGui::PushID(i);
                    const bool clicked = ImGui::InvisibleButton("##page", ImVec2(p1.x - p0.x, itemH));
                    const bool hov = ImGui::IsItemHovered();
                    ImGui::PopID();
                    if (clicked && !sel)
                    {
                        g_page = i;
                        g_helpKey.clear();
                    }
                    if (sel || hov)
                        sdl->AddRectFilled(p0, p1, u32(sel ? kSurfaceSel : kSurfaceHi), 6.0f * s);
                    if (sel)
                        sdl->AddRectFilled(ImVec2(p0.x, p0.y + 8.0f * s), ImVec2(p0.x + 3.0f * s, p1.y - 8.0f * s), u32(kAccent),
                                           1.5f * s);
                    const float cy = (p0.y + p1.y) * 0.5f;
                    drawPageIcon(sdl, page, ImVec2(p0.x + 21.0f * s, cy), 15.0f * s, u32(sel ? kAccent : (hov ? kText : kTextMuted)));
                    const std::string label = pageLabel(page);
                    const ImVec2 pts = semi->CalcTextSizeA(navFontSize, FLT_MAX, 0.0f, label.c_str());
                    sdl->AddText(sel ? semi : reg, navFontSize, ImVec2(p0.x + 40.0f * s, cy - pts.y * 0.5f),
                                 u32(sel || hov ? kText : 0xACACB0u), label.c_str());
                    navY += itemH + 2.0f * s;
                }
                ImGui::SetCursorScreenPos(ImVec2(navX, navY));
                ImGui::Dummy(ImVec2(0.0f, 0.0f));
            }
            ImGui::EndChild();
            ImGui::PopItemFlag();

            // Reset page: a quiet button at the foot of the sidebar
            const std::string &shownPage = pages[static_cast<size_t>(g_page)];
            {
                const ImVec2 resetPos(wPos.x + sidePad, wEnd.y - sidePad - resetH);
                ImGui::SetCursorScreenPos(resetPos);
                ImGui::PushFont(semi, 12.5f * s);
                const int pushed = pushFieldStyle(kSidebar, kSurfaceHi, kBorder, kTextBody);
                ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
                ImGui::PushItemFlag(ImGuiItemFlags_NoNav, true);
                if (ImGui::Button("Reset page to defaults", ImVec2(sideW - sidePad * 2.0f, resetH)))
                    for (const settings::Spec &sp : settings::all())
                        if (sp.page == shownPage && sp.type != settings::Type::Action && sp.mirror.empty())
                            settings::set(sp.key, sp.defaultValue);
                ImGui::PopItemFlag();
                ImGui::PopStyleVar();
                ImGui::PopStyleColor(pushed);
                ImGui::PopFont();
            }

            // ---- The body: the page's title, its sections as cards, the help panel and the keys ------------------------
            const float padX = 30.0f * s;
            const float bodyX = wPos.x + sideW + padX;
            const float bodyW = wSize.x - sideW - padX * 2.0f;

            // header: the page's name and what it holds; the close button
            const float headerH = 84.0f * s;
            {
                const std::string title = pageLabel(shownPage);
                const float titleSize = 26.0f * s;
                wdl->AddText(semi, titleSize, ImVec2(bodyX, wPos.y + 22.0f * s), u32(kText), title.c_str());
                const PageInfo *info = pageInfo(shownPage);
                if (info)
                    wdl->AddText(reg, 13.0f * s, ImVec2(bodyX + 1.0f * s, wPos.y + 22.0f * s + titleSize + 4.0f * s), u32(kTextMuted),
                                 info->blurb);
                const float closeSz = 32.0f * s;
                const ImVec2 closePos(wEnd.x - 16.0f * s - closeSz, wPos.y + 16.0f * s);
                ImGui::SetCursorScreenPos(closePos);
                ImGui::PushItemFlag(ImGuiItemFlags_NoNav, true);
                if (ImGui::InvisibleButton("##close", ImVec2(closeSz, closeSz)))
                    close();
                ImGui::PopItemFlag();
                const bool closeHover = ImGui::IsItemHovered();
                if (closeHover)
                    wdl->AddRectFilled(closePos, ImVec2(closePos.x + closeSz, closePos.y + closeSz), u32(kSurfaceSel), 6.0f * s);
                const ImVec2 cc(closePos.x + closeSz * 0.5f, closePos.y + closeSz * 0.5f);
                const float xr = 5.5f * s;
                const ImU32 xCol = u32(closeHover ? kText : kTextMuted);
                wdl->AddLine(ImVec2(cc.x - xr, cc.y - xr), ImVec2(cc.x + xr, cc.y + xr), xCol, std::max(1.4f, 1.6f * s));
                wdl->AddLine(ImVec2(cc.x + xr, cc.y - xr), ImVec2(cc.x - xr, cc.y + xr), xCol, std::max(1.4f, 1.6f * s));
                wdl->AddLine(ImVec2(bodyX, wPos.y + headerH), ImVec2(bodyX + bodyW, wPos.y + headerH), u32(kDivider), 1.0f);
            }

            // the help panel's height: the longest help text of any setting at this width (3 lines at most), so nothing
            // moves with the selection or the page (Menu v2)
            const float helpPadX = 18.0f * s, helpPadY = 12.0f * s;
            const float helpTitleSize = 13.5f * s, helpFontSize = 13.0f * s;
            const float helpWrap = std::max(100.0f * s, bodyW - helpPadX * 2.0f);
            const float helpLine = helpFontSize * 1.32f;
            float helpTextH = helpLine * 2.0f;
            for (const settings::Spec &sp : settings::all())
                helpTextH = std::max(helpTextH, reg->CalcTextSizeA(helpFontSize, FLT_MAX, helpWrap, helpText(sp).c_str()).y);
            helpTextH = std::min(helpTextH, helpLine * 3.0f);
            const float helpH = helpPadY + helpTitleSize + 6.0f * s + helpTextH + helpPadY;
            const float hintsH = 40.0f * s;
            const float rowsTop = wPos.y + headerH + 14.0f * s;
            const float rowsH = std::max(80.0f * s, wEnd.y - rowsTop - 12.0f * s - helpH - hintsH);

            std::string focusedNow;
            ImGui::SetCursorScreenPos(ImVec2(bodyX - 6.0f * s, rowsTop));
            ImGui::PushID(shownPage.c_str());
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(6.0f * s, 0.0f));
            if (ImGui::BeginChild("rows", ImVec2(bodyW + 12.0f * s, rowsH), ImGuiChildFlags_NavFlattened | ImGuiChildFlags_AlwaysUseWindowPadding))
            {
                if (g_scrollTo >= 0.0f && ImGui::GetScrollMaxY() > 0.0f)
                {
                    ImGui::SetScrollY(g_scrollTo * ImGui::GetScrollMaxY());
                    g_scrollTo = -1.0f;
                }
                const float availW = ImGui::GetContentRegionAvail().x;
                const float rowH = rowHeight(s);
                ImDrawList *cdl = ImGui::GetWindowDrawList();
                bool first = true;
                for (const std::string &section : sections(shownPage))
                {
                    std::vector<const settings::Spec *> rows;
                    for (const settings::Spec &sp : settings::all())
                        if (sp.page == shownPage && sp.section == section && !sp.hidden && (!sp.shown || sp.shown()))
                            rows.push_back(&sp);
                    if (rows.empty())
                        continue;
                    ImVec2 at = ImGui::GetCursorScreenPos();
                    const float left = at.x, right = left + availW;
                    const float ctrlW = std::min(300.0f * s, availW * 0.46f);
                    const float ctrlX = right - 18.0f * s - ctrlW;
                    if (!first)
                        at.y += 10.0f * s;
                    first = false;
                    if (!section.empty())
                    {
                        std::string title, caption;
                        splitSection(section, title, caption);
                        const float w = drawTracked(cdl, semi, 11.0f * s, ImVec2(left + 2.0f * s, at.y + 6.0f * s), u32(kTextMuted),
                                                    title.c_str(), 1.5f * s);
                        if (!caption.empty())
                            cdl->AddText(reg, 12.0f * s, ImVec2(left + 2.0f * s + w + 10.0f * s, at.y + 5.5f * s), u32(kTextFaint),
                                         caption.c_str());
                        // the keyboard's two key columns, named over them (as a PC game's controls screen)
                        if (shownPage == "Keyboard" &&
                            std::any_of(rows.begin(), rows.end(), [](const settings::Spec *r) {
                                return r->type == settings::Type::Key && !r->partner.empty();
                            }))
                        {
                            const float colW = (ctrlW - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
                            const char *heads[2] = {"PRIMARY", "SECONDARY"};
                            for (int c = 0; c < 2; ++c)
                            {
                                const float hw = trackedWidth(semi, 10.0f * s, heads[c], 1.4f * s);
                                const float cx = ctrlX + (c == 0 ? 0.0f : colW + ImGui::GetStyle().ItemSpacing.x) + colW * 0.5f;
                                drawTracked(cdl, semi, 10.0f * s, ImVec2(cx - hw * 0.5f, at.y + 7.0f * s), u32(kTextFaint), heads[c],
                                            1.4f * s);
                            }
                        }
                        at.y += 28.0f * s;
                    }
                    const bool tiles = rows.size() >= 3 && std::all_of(rows.begin(), rows.end(), [](const settings::Spec *r) {
                                           return r->type == settings::Type::Action;
                                       });
                    if (tiles)
                    {
                        // a section of buttons alone (the presets): a grid of tiles, as Ignition's preset row
                        const float pad = 12.0f * s, gap = 8.0f * s, tileH = ImGui::GetFrameHeight() + 14.0f * s;
                        const int count = static_cast<int>(rows.size());
                        const int cols = std::clamp(static_cast<int>((availW - pad * 2.0f + gap) / (150.0f * s + gap)), 2, 4);
                        const int lines = (count + cols - 1) / cols;
                        const float cardH = pad * 2.0f + tileH * static_cast<float>(lines) + gap * static_cast<float>(lines - 1);
                        const float tileW = (availW - pad * 2.0f - gap * static_cast<float>(cols - 1)) / static_cast<float>(cols);
                        cdl->AddRectFilled(ImVec2(left, at.y), ImVec2(right, at.y + cardH), u32(kSurface), 8.0f * s);
                        cdl->AddRect(ImVec2(left, at.y), ImVec2(right, at.y + cardH), u32(kBorder), 8.0f * s, 0, 1.0f);
                        for (int i = 0; i < count; ++i)
                            actionTile(*rows[static_cast<size_t>(i)],
                                       ImVec2(left + pad + static_cast<float>(i % cols) * (tileW + gap),
                                              at.y + pad + static_cast<float>(i / cols) * (tileH + gap)),
                                       ImVec2(tileW, tileH), s, focusedNow);
                        ImGui::SetCursorScreenPos(ImVec2(left, at.y + cardH + 8.0f * s));
                        ImGui::Dummy(ImVec2(0.0f, 0.0f));
                        continue;
                    }
                    const float cardH = rowH * static_cast<float>(rows.size());
                    cdl->AddRectFilled(ImVec2(left, at.y), ImVec2(right, at.y + cardH), u32(kSurface), 8.0f * s);
                    cdl->AddRect(ImVec2(left, at.y), ImVec2(right, at.y + cardH), u32(kBorder), 8.0f * s, 0, 1.0f);
                    cdl->PushClipRect(ImVec2(left, at.y), ImVec2(right, at.y + cardH), true);
                    ImGui::SetCursorScreenPos(ImVec2(left, at.y));
                    for (size_t r = 0; r < rows.size(); ++r)
                        row(*rows[r], r + 1 == rows.size(), left, right, ctrlX, ctrlW, s, focusedNow);
                    cdl->PopClipRect();
                    ImGui::SetCursorScreenPos(ImVec2(left, at.y + cardH + 8.0f * s));
                    ImGui::Dummy(ImVec2(0.0f, 0.0f));
                }
            }
            ImGui::EndChild();
            ImGui::PopStyleVar();
            ImGui::PopID();

            if (!focusedNow.empty() && focusedNow != g_navFocused)
                g_helpKey = focusedNow;
            g_navFocused = focusedNow;

            // the help panel: the selected setting's name and what it does
            const settings::Spec *helpSpec = nullptr;
            bool anyRestart = false;
            for (const settings::Spec &sp : settings::all())
            {
                if (sp.page == shownPage && sp.key == g_helpKey)
                    helpSpec = &sp;
                anyRestart = anyRestart || restartPending(sp);
            }
            const float helpY = rowsTop + rowsH + 12.0f * s;
            wdl->AddRectFilled(ImVec2(bodyX, helpY), ImVec2(bodyX + bodyW, helpY + helpH), u32(kSurface), 8.0f * s);
            wdl->AddRect(ImVec2(bodyX, helpY), ImVec2(bodyX + bodyW, helpY + helpH), u32(kBorder), 8.0f * s, 0, 1.0f);
            const bool refused = !g_refusal.empty();
            const std::string cardTitle = refused ? "Key already in use" : (helpSpec ? helpSpec->label : pageLabel(shownPage));
            wdl->AddText(semi, helpTitleSize, ImVec2(bodyX + helpPadX, helpY + helpPadY), u32(refused ? kBad : kText), cardTitle.c_str());
            if (anyRestart)
            {
                const char *badge = "RESTART REQUIRED";
                const float bs = 10.0f * s;
                const float bw = trackedWidth(semi, bs, badge, 1.2f * s) + 16.0f * s, bh = 20.0f * s;
                const ImVec2 b0(bodyX + bodyW - helpPadX - bw, helpY + helpPadY - 3.0f * s);
                wdl->AddRect(b0, ImVec2(b0.x + bw, b0.y + bh), u32(kAccent), bh * 0.5f, 0, 1.0f);
                const ImVec2 bts = semi->CalcTextSizeA(bs, FLT_MAX, 0.0f, badge);
                drawTracked(wdl, semi, bs, ImVec2(b0.x + 8.0f * s, b0.y + (bh - bts.y) * 0.5f), u32(kAccent), badge, 1.2f * s);
            }
            ImGui::SetCursorScreenPos(ImVec2(bodyX + helpPadX, helpY + helpPadY + helpTitleSize + 6.0f * s));
            if (ImGui::BeginChild("help", ImVec2(bodyW - helpPadX * 2.0f, helpTextH), ImGuiChildFlags_None,
                                  ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoScrollbar))
            {
                ImGui::PushTextWrapPos(0.0f);
                if (refused)
                {
                    ImGui::PushFont(semi, helpFontSize);
                    ImGui::PushStyleColor(ImGuiCol_Text, rgba(kBad));
                    ImGui::Text("Not changed: %s", g_refusal.c_str());
                    ImGui::PopStyleColor();
                    ImGui::PopFont();
                }
                else if (!g_shared.empty())
                {
                    ImGui::PushFont(reg, helpFontSize);
                    ImGui::PushStyleColor(ImGuiCol_Text, rgba(kAccent));
                    ImGui::TextUnformatted(g_shared.c_str());
                    ImGui::PopStyleColor();
                    ImGui::PopFont();
                }
                else
                {
                    const std::string text = helpSpec ? helpText(*helpSpec) : "Point at or select a setting to see what it does.";
                    float size = helpFontSize;
                    while (size > helpFontSize * 0.6f &&
                           reg->CalcTextSizeA(size, FLT_MAX, ImGui::GetContentRegionAvail().x, text.c_str()).y > helpTextH)
                        size -= helpFontSize * 0.05f;
                    ImGui::PushFont(reg, size);
                    ImGui::PushStyleColor(ImGuiCol_Text, rgba(helpSpec ? kTextBody : kTextMuted));
                    ImGui::TextUnformatted(text.c_str());
                    ImGui::PopStyleColor();
                    ImGui::PopFont();
                }
                ImGui::PopTextWrapPos();
            }
            ImGui::EndChild();

            // the keys, as key caps (the gamepad's when one is connected)
            const float hintsY = helpY + helpH + hintsH * 0.5f;
            float hx = bodyX + bodyW;
            if (platform::gamepadConnected())
            {
                hx = keyHint(wdl, hx, hintsY, s, {"LB", "RB"}, "Page");
                hx = keyHint(wdl, hx, hintsY, s, {"A"}, "Change");
                hx = keyHint(wdl, hx, hintsY, s, {"B"}, "Close");
            }
            else
            {
                const std::string menuKeyName = keyName(settings::value("controls.menu_key"));
                hx = keyHint(wdl, hx, hintsY, s, {"Q", "E"}, "Page");
                hx = keyHint(wdl, hx, hintsY, s, {"Enter"}, "Change");
                hx = keyHint(wdl, hx, hintsY, s, {"Esc", menuKeyName.c_str()}, "Close");
            }
            if (anyRestart)
            {
                wdl->AddCircleFilled(ImVec2(bodyX + 4.0f * s, hintsY), 3.2f * s, u32(kAccent), 12);
                const ImVec2 rts = reg->CalcTextSizeA(12.5f * s, FLT_MAX, 0.0f, "Applies the next time the game starts");
                wdl->AddText(reg, 12.5f * s, ImVec2(bodyX + 14.0f * s, hintsY - rts.y * 0.5f), u32(kTextMuted),
                             "Applies the next time the game starts");
            }
        }
        g_wasFocused = ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows);
        ImGui::End();
        ImGui::PopStyleVar(8);
        ImGui::PopStyleColor(9);
        ImGui::PopFont();
        g_popupWasOpen = ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel);
    }
}
