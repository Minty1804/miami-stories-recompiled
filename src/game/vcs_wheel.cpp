// See vcs_wheel.h and docs/game-internals.md 12k.
#include "game/vcs_wheel.h"

#include "game/vcs_trainer.h"
#include "runtime/gs/gs_hw.h"
#include "runtime/ps2_disc_image.h"
#include "platform/platform.h"
#include "ps2_runtime.h"
#include "runtime/ps2_control.h"
#include "settings/settings.h"
#include "ui/ui_theme.h"

#include "imgui.h"
#include "imgui_internal.h" // ImGui::RegisterUserTexture: the icons go through the renderer's own texture creation

#include <algorithm>
#include <array>
#include <cctype>
#include <cfloat>
#include <chrono>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <vector>

namespace vcs::wheel
{
    namespace
    {
        constexpr uint32_t kRamMask = PS2_RAM_MASK;
        constexpr uint32_t kPlayerPed = 0x004E4910u;
        constexpr uint32_t kPedVehicle = 0x480u;
        constexpr uint32_t kPedWeapons = 0x578u; // 10 slots of 0x1C: type, state, ammo in clip, ammo total (vcs_trainer)
        constexpr uint32_t kWeaponSlotSize = 0x1Cu;
        constexpr uint32_t kPedSlot = 0x789u;    // the slot in hand (s8)
        constexpr uint32_t kVehicleRadio = 0x2BAu; // the vehicle's station (u8): 0..8, 9 off (vcs_input.cpp)
        constexpr uint32_t kTimeScale = 0x004CD168u; // CTimer::ms_fTimeScale
        constexpr int kSlots = 10;
        constexpr float kSlowScale = 0.25f;
        constexpr float kReach = 150.0f, kDeadzone = 40.0f; // the mouse's pointer: counts from the centre
        // a key shared with an action (Tab, Pick up weapon): held this long it opens the wheel, let go sooner it is the
        // action's, pressed for kTapMs (and at least kTapReads pad reads, so the game sees it at any frame rate)
        constexpr int kHoldMs = 200, kTapMs = 100, kTapReads = 2;

        enum class Mode : int
        {
            Weapons,
            Radio
        };

        struct Snapshot
        {
            bool open = false;
            Mode mode = Mode::Weapons;
            int current = -1;
            std::array<int, kSlots> type{};  // weapons: the slot's weapon type (-1 empty); radio: the station
            std::array<int, kSlots> ammo{};  // weapons: total ammo (-1: none counted - fists, melee)
        };

        std::mutex g_mutex; // g_shot (game thread writes, the host draws)
        Snapshot g_shot;
        std::atomic<bool> g_menus{false}; // a menu is up (host frame): the key is not the wheel's
        std::atomic<int> g_key{0};
        std::atomic<int> g_selected{-1};
        std::atomic<int> g_radioPick{-1};
        std::atomic<bool> g_slowMotion{true};
        std::atomic<uint64_t> g_opened{0}, g_picks{0};
        std::atomic<int> g_switchMode{2}; // controls.weapon_switch: 0 Original, 1 Wheel, 2 Both
        float g_desat = 0.0f;             // host: the picture's desaturation, eased toward kDesaturate while open
        constexpr float kDesaturate = 0.8f, kDesatSpeed = 6.0f; // as GTA V's wheel: most of the colour gone, in ~0.2 s

        // game thread
        bool g_open = false;
        Mode g_mode = Mode::Weapons;
        float g_vx = 0.0f, g_vy = 0.0f;
        float g_savedScale = 1.0f;
        bool g_scaled = false;
        uint32_t g_vehicle = 0;
        // the key's press: tap or hold (game thread)
        bool g_wasHeld = false;
        bool g_pending = false; // a shared key's press, not yet a tap or the wheel's
        bool g_owned = false;   // this press is the wheel's (held past kHoldMs, or opened it): withheld until let go
        std::chrono::steady_clock::time_point g_pressAt{}, g_tapUntil{};
        int g_tapReads = 0;
        KeyUse g_use = KeyUse::Pass;

        uint32_t rd32(const uint8_t *ram, uint32_t a)
        {
            uint32_t v;
            std::memcpy(&v, ram + (a & kRamMask), 4);
            return v;
        }
        float rdf(const uint8_t *ram, uint32_t a)
        {
            float v;
            std::memcpy(&v, ram + (a & kRamMask), 4);
            return v;
        }
        void wrf(uint8_t *ram, uint32_t a, float v) { std::memcpy(ram + (a & kRamMask), &v, 4); }

        void snapshot(const uint8_t *ram, uint32_t ped, Snapshot &s)
        {
            s.mode = g_mode;
            if (g_mode == Mode::Radio)
            {
                for (int k = 0; k < kSlots; ++k)
                {
                    s.type[k] = k;
                    s.ammo[k] = -1;
                }
                const uint8_t st = ram[(g_vehicle + kVehicleRadio) & kRamMask];
                s.current = st < kSlots ? st : -1;
                return;
            }
            for (int k = 0; k < kSlots; ++k)
            {
                const uint32_t slot = ped + kPedWeapons + k * kWeaponSlotSize;
                const uint32_t type = rd32(ram, slot), total = rd32(ram, slot + 12);
                // slot 0 is the fists; another slot without a weapon (type 0) is empty
                const bool has = k == 0 || (type != 0 && type < 64);
                s.type[k] = has ? static_cast<int>(type) : -1;
                s.ammo[k] = has && type >= 12 ? static_cast<int>(total) : -1;
            }
            s.current = static_cast<int8_t>(ram[(ped + kPedSlot) & kRamMask]);
        }

        int sectorOf(float x, float y)
        {
            // 0 at the top, clockwise (the screen's y grows downwards)
            const float a = std::atan2(x, -y);
            const float step = 6.28318531f / kSlots;
            int k = static_cast<int>(std::floor((a + step * 0.5f) / step));
            return ((k % kSlots) + kSlots) % kSlots;
        }

        void restoreScale(uint8_t *ram)
        {
            if (!g_scaled)
                return;
            // a script's own change while the wheel was open is kept
            if (std::fabs(rdf(ram, kTimeScale) - g_savedScale * kSlowScale) < 1e-4f)
                wrf(ram, kTimeScale, g_savedScale);
            g_scaled = false;
        }

        // ---- the game's icons (the player's wish, 2026-12-09) ------------------------------------------------------
        // Weapons: the HUD's icon, the texture named like the weapon's texture dictionary in that dictionary (model info
        // +0x1E: the dictionary's slot in the TXD store; docs/MODS.md "The HUD icon stays VCS's"); the fists: "fist" in
        // "hud". Stations: "radio_1" .. "radio_9" in "frontend1", the pause menu's audio page's (CUSTOM_ITEM_RADIO_ICONS).
        // A dictionary in memory is read there; one that is not (frontend1 in play, the weapons not loaded) from its
        // GTA3PS2.IMG entry on the disc - the same layout, its pointers file offsets (docs/game-internals.md 7, 12k).
        constexpr uint32_t kTxdPool = 0x489ECCu, kTxdItem = 0x1Cu, kStreamingOwner = 0x489FF8u, kModelInfos = 0x486518u;

        struct Icon
        {
            int w = 0, h = 0;
            std::vector<uint8_t> rgba; // empty: not found (the wheel writes the name)
        };

        // a texture dictionary as bytes to walk: guest RAM (absolute pointers) or a disc entry (offsets from its start)
        struct DictView
        {
            const uint8_t *ram = nullptr;
            std::vector<uint8_t> file;
            bool ok(uint32_t a, uint32_t n) const { return ram ? true : uint64_t(a) + n <= file.size(); }
            const uint8_t *at(uint32_t a) const { return ram ? ram + (a & kRamMask) : file.data() + a; }
            uint32_t u32(uint32_t a) const
            {
                uint32_t v = 0;
                if (ok(a, 4))
                    std::memcpy(&v, at(a), 4);
                return v;
            }
        };

        bool openDict(const uint8_t *ram, int slot, DictView &view)
        {
            const uint32_t pool = rd32(ram, kTxdPool);
            if (!pool || slot < 0 || static_cast<uint32_t>(slot) >= rd32(ram, pool + 8))
                return false;
            const uint32_t list = rd32(ram, rd32(ram, pool) + slot * kTxdItem);
            if (list)
            {
                view.ram = ram;
                return true;
            }
            const uint32_t owner = rd32(ram, kStreamingOwner);
            if (!owner)
                return false;
            const uint32_t index = rd32(ram, owner + 8) + static_cast<uint32_t>(slot);
            const uint32_t info = rd32(ram, owner + 200) + index * 0x18u;
            const uint32_t offset = rd32(ram, info + 0x10), sectors = rd32(ram, info + 0x14);
            IPS2DiscImage *disc = ps2_disc::image();
            uint32_t imgLsn = 0, imgBytes = 0;
            bool dir = false;
            if (offset == 0xFFFFFFFFu || !sectors || sectors > 4096u || !disc ||
                !disc->findFile("GTA3PS2.IMG", imgLsn, imgBytes, dir) || dir)
                return false;
            view.file.resize(size_t(sectors) * 2048u);
            return disc->readBytes((uint64_t(imgLsn) + offset) * 2048u, view.file.size(), view.file.data());
        }

        bool sameName(const char *a, const char *b)
        {
            for (; *a && *b; ++a, ++b)
                if (std::tolower(static_cast<unsigned char>(*a)) != std::tolower(static_cast<unsigned char>(*b)))
                    return false;
            return *a == *b;
        }

        int slotOf(const uint8_t *ram, const char *name)
        {
            const uint32_t pool = rd32(ram, kTxdPool);
            if (!pool)
                return -1;
            const uint32_t items = rd32(ram, pool), count = std::min(rd32(ram, pool + 8), 4096u);
            for (uint32_t i = 0; i < count; ++i)
            {
                char text[21] = {};
                std::memcpy(text, ram + ((items + i * kTxdItem + 8) & kRamMask), 20);
                if (sameName(text, name))
                    return static_cast<int>(i);
            }
            return -1;
        }

        std::string slotName(const uint8_t *ram, int slot)
        {
            const uint32_t pool = rd32(ram, kTxdPool);
            if (!pool || slot < 0 || static_cast<uint32_t>(slot) >= rd32(ram, pool + 8))
                return {};
            char text[21] = {};
            std::memcpy(text, ram + ((rd32(ram, pool) + slot * kTxdItem + 8) & kRamMask), 20);
            return text;
        }

        // The texture `name` of a dictionary as RGBA (alpha 0..255; the PS2's 0x80 is opaque): 4-bit (16 colours) or
        // 8-bit (256, stored in the GS's CSM1 order) indices, linear (game-internals.md 7; tools/txd2xtx.py read_xtx).
        Icon textureOf(const uint8_t *ram, int slot, const char *name)
        {
            Icon icon;
            DictView v;
            if (!openDict(ram, slot, v))
                return icon;
            uint32_t list = 0x20u;
            if (v.ram)
            {
                const uint32_t pool = rd32(ram, kTxdPool);
                list = rd32(ram, rd32(ram, pool) + slot * kTxdItem);
            }
            const uint32_t head = list + 8u;
            uint32_t link = v.u32(head);
            for (int guard = 0; link && link != head && guard < 512; ++guard, link = v.u32(link))
            {
                const uint32_t tex = link - 8u;
                if (!v.ok(tex + 16u, 32u))
                    break;
                char text[33] = {};
                std::memcpy(text, v.at(tex + 16u), 32);
                if (!sameName(text, name))
                    continue;
                const uint32_t ras = v.u32(tex), texels = v.u32(ras + 8u), flags = v.u32(ras + 12u);
                const int w = 1 << (flags & 63u), h = 1 << ((flags >> 6) & 63u), d = static_cast<int>((flags >> 12) & 63u);
                if ((d != 4 && d != 8) || w > 1024 || h > 1024)
                    break;
                const uint32_t pixelBytes = static_cast<uint32_t>(w * h * d / 8), colours = d == 4 ? 16u : 256u;
                if (!v.ok(texels, pixelBytes + colours * 4u))
                    break;
                const uint8_t *px = v.at(texels), *pal = v.at(texels + pixelBytes);
                icon.w = w;
                icon.h = h;
                icon.rgba.resize(size_t(w) * h * 4u);
                for (int i = 0; i < w * h; ++i)
                {
                    uint32_t index = d == 4 ? ((px[i >> 1] >> ((i & 1) * 4)) & 15u) : px[i];
                    if (d == 8) // CSM1: index bits 3 and 4 swapped
                        index = (index & ~0x18u) | ((index & 0x08u) << 1) | ((index & 0x10u) >> 1);
                    const uint8_t *c = pal + index * 4u;
                    uint8_t *o = icon.rgba.data() + size_t(i) * 4u;
                    o[0] = c[0];
                    o[1] = c[1];
                    o[2] = c[2];
                    o[3] = static_cast<uint8_t>(std::min(255u, c[3] * 255u / 128u));
                }
                break;
            }
            return icon;
        }

        // icons by key: "w<type>" a weapon, "r<k>" a station; made on the game thread, turned into ImGui textures on the
        // host's (iconTexture)
        std::mutex g_iconMutex;
        std::vector<std::pair<std::string, Icon>> g_iconsMade; // waiting for the host
        std::set<std::string> g_iconsAsked;                    // game thread: made (found or not) once
        std::map<std::string, ImTextureData *> g_iconTextures; // host thread

        void makeIcons(const uint8_t *ram, const Snapshot &s)
        {
            for (int k = 0; k < kSlots; ++k)
            {
                if (s.type[k] < 0)
                    continue;
                std::string key = (s.mode == Mode::Radio ? "r" : "w") + std::to_string(s.type[k]);
                if (!g_iconsAsked.insert(key).second)
                    continue;
                if (s.mode == Mode::Radio)
                    continue; // the stations' logos: captureRadioIcons, while the menus' dictionary is there
                Icon icon;
                if (s.type[k] == 0)
                    icon = textureOf(ram, slotOf(ram, "hud"), "fist");
                else if (const int model = trainer::weaponModel(s.type[k]); model > 0)
                {
                    const uint32_t info = rd32(ram, rd32(ram, kModelInfos) + static_cast<uint32_t>(model) * 4u);
                    int16_t slot = -1;
                    if (info)
                        std::memcpy(&slot, ram + ((info + 0x1Eu) & kRamMask), 2);
                    const std::string dict = slotName(ram, slot);
                    if (!dict.empty())
                        icon = textureOf(ram, slot, dict.c_str());
                }
                if (icon.rgba.empty())
                    std::fprintf(stderr, "[wheel] icon %s: not found (its name instead)\n", key.c_str());
                std::lock_guard<std::mutex> lock(g_iconMutex);
                g_iconsMade.emplace_back(std::move(key), std::move(icon));
            }
        }

        // The stations' logos are the pause menu's (its Audio page): radio_1 .. radio_9 in the dictionary frontend1. It is
        // on no disc file as such (the menus build it), and is in memory only while a menu is - the start menu, the pause
        // menu: taken from there the first time it is (each frame a look at one pointer), the names until then.
        bool g_radioIcons = false; // game thread: taken
        int g_frontendSlot = -1;
        uint32_t g_frontendLook = 0;

        void captureRadioIcons(const uint8_t *ram)
        {
            if (g_radioIcons)
                return;
            const uint32_t pool = rd32(ram, kTxdPool);
            if (!pool)
                return;
            if (g_frontendSlot < 0)
            {
                if (g_frontendLook++ % 64u) // the slot by name: a walk of the pool, not every frame
                    return;
                g_frontendSlot = slotOf(ram, "frontend1");
                if (g_frontendSlot < 0)
                    return;
            }
            if (!rd32(ram, rd32(ram, pool) + static_cast<uint32_t>(g_frontendSlot) * kTxdItem))
                return; // not in memory now
            std::vector<std::pair<std::string, Icon>> made;
            for (int k = 0; k < 9; ++k) // 9: Radio Off has none
            {
                Icon icon = textureOf(ram, g_frontendSlot, ("radio_" + std::to_string(k + 1)).c_str());
                if (icon.rgba.empty())
                {
                    std::fprintf(stderr, "[wheel] station logo radio_%d not in frontend1: the names stay\n", k + 1);
                    g_radioIcons = true; // not this game's layout: don't look again
                    return;
                }
                made.emplace_back("r" + std::to_string(k), std::move(icon));
            }
            std::fprintf(stderr, "[wheel] station logos taken from frontend1 (%dx%d)\n", made[0].second.w, made[0].second.h);
            g_radioIcons = true;
            std::lock_guard<std::mutex> lock(g_iconMutex);
            for (auto &m : made)
                g_iconsMade.push_back(std::move(m));
        }

        // host thread: the icon's texture (nullptr: none)
        ImTextureData *iconTexture(const std::string &key)
        {
            {
                std::lock_guard<std::mutex> lock(g_iconMutex);
                for (auto &[k, icon] : g_iconsMade)
                {
                    ImTextureData *t = nullptr;
                    if (!icon.rgba.empty())
                    {
                        t = IM_NEW(ImTextureData)();
                        t->Create(ImTextureFormat_RGBA32, icon.w, icon.h);
                        std::memcpy(t->GetPixels(), icon.rgba.data(), icon.rgba.size());
                        ImGui::RegisterUserTexture(t);
                    }
                    g_iconTextures[k] = t;
                }
                g_iconsMade.clear();
            }
            const auto it = g_iconTextures.find(key);
            return it == g_iconTextures.end() ? nullptr : it->second;
        }

        // The wheel's names: the weapons' and the stations' as the game's text has them (vcs_trainer)
        std::string weaponName(int type)
        {
            static std::vector<trainer::Entry> names;
            static size_t seen = 0;
            if (names.empty() || seen < 3)
            {
                names = trainer::weapons();
                ++seen;
            }
            if (type == 0)
                return "Unarmed";
            for (const auto &e : names)
                if (e.id == type)
                    return e.name;
            char text[24];
            std::snprintf(text, sizeof(text), "Weapon %d", type);
            return text;
        }

        std::string stationName(int k)
        {
            static std::vector<trainer::Entry> names;
            if (names.empty() || names[0].name == "Flash FM")
                names = trainer::radioStations();
            return k >= 0 && k < static_cast<int>(names.size()) ? names[k].name : std::string();
        }

        void draw(const Snapshot &s, int selected)
        {
            ImDrawList *dl = ImGui::GetForegroundDrawList();
            const ImVec2 size = ImGui::GetIO().DisplaySize;
            const ImVec2 c(size.x * 0.5f, size.y * 0.5f);
            const float R = std::min(size.x, size.y) * 0.36f, r = R * 0.46f;
            dl->AddRectFilled(ImVec2(0, 0), size, IM_COL32(0, 0, 0, 90));
            const float step = 6.28318531f / kSlots, gap = 0.012f;
            ImFont *font = ui::fontSemibold() ? ui::fontSemibold() : ImGui::GetFont();
            const float textSize = std::max(13.0f, R * 0.07f);
            for (int k = 0; k < kSlots; ++k)
            {
                const bool has = s.type[k] >= 0;
                const bool sel = k == selected, cur = k == s.current;
                const ImU32 fill = sel ? ui::palette::u32(ui::palette::kPink, 0.88f)
                                       : IM_COL32(12, 18, 24, has ? 175 : 110);
                // the sector as one polygon (an annulus' sector is not convex: no seams between pieces)
                const float a0 = -1.57079633f + (k - 0.5f) * step + gap, a1 = a0 + step - 2.0f * gap;
                dl->PathArcTo(c, R, a0, a1, 24);
                dl->PathArcTo(c, r, a1, a0, 12);
                dl->PathFillConcave(fill);
                if (cur)
                {
                    dl->PathArcTo(c, R - 3.0f, a0, a1, 24);
                    dl->PathStroke(ui::palette::u32(ui::palette::kPinkSoft, 0.95f), 0, 4.0f);
                }
                // the label in the middle of the sector
                const float am = (a0 + a1) * 0.5f, rm = (R + r) * 0.5f;
                const ImVec2 at(c.x + std::cos(am) * rm, c.y + std::sin(am) * rm);
                // the game's icon when there is one (the ammo under it), else the name
                ImTextureData *icon = has ? iconTexture((s.mode == Mode::Radio ? "r" : "w") + std::to_string(s.type[k])) : nullptr;
                if (icon)
                {
                    const float side = std::min((R - r) * 0.78f, rm * step * 0.80f);
                    const float aspect = static_cast<float>(icon->Width) / static_cast<float>(icon->Height);
                    const float iw = aspect >= 1.0f ? side : side * aspect, ih = aspect >= 1.0f ? side / aspect : side;
                    const bool ammo = s.mode == Mode::Weapons && s.ammo[k] >= 0;
                    const float lift = ammo ? textSize * 0.45f : 0.0f;
                    const ImU32 tint = has ? IM_COL32(255, 255, 255, 255) : IM_COL32(255, 255, 255, 90);
                    dl->AddImage(icon->GetTexRef(), ImVec2(at.x - iw * 0.5f, at.y - ih * 0.5f - lift),
                                 ImVec2(at.x + iw * 0.5f, at.y + ih * 0.5f - lift), ImVec2(0, 0), ImVec2(1, 1), tint);
                    if (ammo)
                    {
                        const std::string n = std::to_string(s.ammo[k]);
                        const float sz = textSize * 0.85f;
                        const ImVec2 w = font->CalcTextSizeA(sz, FLT_MAX, 0.0f, n.c_str());
                        const float y = at.y + ih * 0.5f - lift + 1.0f;
                        dl->AddText(font, sz, ImVec2(at.x - w.x * 0.5f + 1.5f, y + 1.5f), IM_COL32(0, 0, 0, 160), n.c_str());
                        dl->AddText(font, sz, ImVec2(at.x - w.x * 0.5f, y), IM_COL32(255, 220, 120, 235), n.c_str());
                    }
                    continue;
                }
                std::string label = s.mode == Mode::Radio ? stationName(s.type[k]) : (has ? weaponName(s.type[k]) : "-");
                const ImU32 col = has ? IM_COL32(255, 255, 255, 235) : IM_COL32(255, 255, 255, 90);
                // two lines at most: split at the space nearest the middle when it is wider than the sector
                const float maxW = rm * step * 0.92f;
                ImVec2 ts = font->CalcTextSizeA(textSize, FLT_MAX, 0.0f, label.c_str());
                std::vector<std::string> lines{label};
                if (ts.x > maxW)
                {
                    size_t best = std::string::npos;
                    for (size_t p = label.find(' '); p != std::string::npos; p = label.find(' ', p + 1))
                        if (best == std::string::npos ||
                            std::abs(static_cast<int>(p) - static_cast<int>(label.size() / 2)) <
                                std::abs(static_cast<int>(best) - static_cast<int>(label.size() / 2)))
                            best = p;
                    if (best != std::string::npos)
                        lines = {label.substr(0, best), label.substr(best + 1)};
                }
                if (s.mode == Mode::Weapons && s.ammo[k] >= 0)
                    lines.push_back(std::to_string(s.ammo[k]));
                const float lh = textSize * 1.05f;
                float y = at.y - lh * lines.size() * 0.5f;
                for (size_t n = 0; n < lines.size(); ++n)
                {
                    const bool ammoLine = s.mode == Mode::Weapons && s.ammo[k] >= 0 && n + 1 == lines.size();
                    const float sz = ammoLine ? textSize * 0.85f : textSize;
                    const ImVec2 w = font->CalcTextSizeA(sz, FLT_MAX, 0.0f, lines[n].c_str());
                    dl->AddText(font, sz, ImVec2(at.x - w.x * 0.5f + 1.5f, y + 1.5f), IM_COL32(0, 0, 0, 160), lines[n].c_str());
                    dl->AddText(font, sz, ImVec2(at.x - w.x * 0.5f, y), ammoLine ? IM_COL32(255, 220, 120, 235) : col,
                                lines[n].c_str());
                    y += lh;
                }
            }
            // the centre: what letting go takes
            const int shown = selected >= 0 ? selected : s.current;
            std::string title = s.mode == Mode::Radio ? "Radio" : "Weapons";
            std::string name = shown < 0 ? "" : s.mode == Mode::Radio ? stationName(shown)
                                                : s.type[shown] >= 0 ? weaponName(s.type[shown]) : "Empty";
            dl->AddCircleFilled(c, r * 0.94f, IM_COL32(8, 12, 16, 190), 64);
            const float big = textSize * 1.35f, small = textSize * 0.9f;
            ImVec2 w = font->CalcTextSizeA(small, FLT_MAX, 0.0f, title.c_str());
            dl->AddText(font, small, ImVec2(c.x - w.x * 0.5f, c.y - big * 1.2f), ui::palette::u32(ui::palette::kPinkSoft), title.c_str());
            w = font->CalcTextSizeA(big, FLT_MAX, 0.0f, name.c_str());
            if (w.x > r * 1.8f)
            {
                const float k = r * 1.8f / w.x;
                w.x *= k;
                w.y *= k;
                dl->AddText(font, big * k, ImVec2(c.x - w.x * 0.5f, c.y - w.y * 0.5f), IM_COL32(255, 255, 255, 245), name.c_str());
            }
            else
                dl->AddText(font, big, ImVec2(c.x - w.x * 0.5f, c.y - w.y * 0.5f), IM_COL32(255, 255, 255, 245), name.c_str());
            if (s.mode == Mode::Weapons && shown >= 0 && s.ammo[shown] >= 0)
            {
                const std::string ammo = std::to_string(s.ammo[shown]);
                w = font->CalcTextSizeA(small, FLT_MAX, 0.0f, ammo.c_str());
                dl->AddText(font, small, ImVec2(c.x - w.x * 0.5f, c.y + big * 0.7f), IM_COL32(255, 220, 120, 235), ammo.c_str());
            }
        }
    }

    void registerSettings()
    {
        settings::Spec s;
        s.key = "controls.wheel_key";
        s.page = "Keyboard";
        s.section = "Shortcuts";
        s.label = "Weapon / radio wheel";
        s.help = "Hold to open a wheel as in GTA V: on foot your weapons, in a vehicle the radio stations. Point with the "
                 "mouse and let go to take one. Tab by default: a key an action has too (Tab is Pick up weapon on foot) "
                 "opens the wheel when held, and a quick press is that action.";
        s.type = settings::Type::Key;
        s.group = "keys";
        s.optional = true;
        s.defaultValue = platform::KEY_TAB;
        settings::add(s);

        s = {};
        s.key = "controls.weapon_switch";
        s.page = "Keyboard";
        s.section = "Shortcuts";
        s.label = "Weapon and radio switching";
        s.help = "Original: the game's way - next / previous weapon and next station by their keys and the mouse wheel, no "
                 "wheel. Wheel: only the weapon / radio wheel; those keys and the mouse wheel no longer switch (a gamepad "
                 "still does, and the mouse wheel still picks the drive-by gun). Both: the wheel and the game's way.";
        s.type = settings::Type::Choice;
        s.choices = {{"Original", 0}, {"Wheel", 1}, {"Both", 2}};
        s.defaultValue = 2;
        s.env = "VCS_WEAPON_SWITCH";
        s.onChange = [](int v) { g_switchMode.store(v, std::memory_order_relaxed); };
        settings::add(s);

        s = {};
        s.key = "controls.wheel_slow";
        s.page = "Keyboard";
        s.section = "Shortcuts";
        s.label = "Wheel slows the game";
        s.help = "While the weapon / radio wheel is open the game runs at a quarter speed. Off: it runs on.";
        s.type = settings::Type::Toggle;
        s.defaultValue = 1;
        s.env = "VCS_WHEEL_SLOW";
        s.onChange = [](int v) { g_slowMotion.store(v != 0, std::memory_order_relaxed); };
        settings::add(s);
    }

    void install(PS2Runtime &)
    {
        // wheel -> ok open=<0|1> mode=<weapons|radio> selected=<k> current=<k> opened=<n> picks=<n> (tests)
        ps2control::addCommand("wheel", [](const std::string &, ps2control::Reply reply) {
            Snapshot s;
            {
                std::lock_guard<std::mutex> lock(g_mutex);
                s = g_shot;
            }
            char text[160];
            std::snprintf(text, sizeof(text), "ok open=%d mode=%s selected=%d current=%d opened=%llu picks=%llu", s.open ? 1 : 0,
                          s.mode == Mode::Radio ? "radio" : "weapons", g_selected.load(), s.current,
                          (unsigned long long)g_opened.load(), (unsigned long long)g_picks.load());
            reply(text);
        });
    }

    void onHostFrame(bool menus)
    {
        const int key = settings::value("controls.wheel_key");
        g_key.store(key, std::memory_order_relaxed);
        g_menus.store(menus, std::memory_order_relaxed);
        Snapshot s;
        {
            std::lock_guard<std::mutex> lock(g_mutex);
            s = g_shot;
        }
        if (s.open && !menus)
            draw(s, g_selected.load(std::memory_order_relaxed));
        // the picture loses its colour while the wheel is open (as GTA V's), eased in and out
        const float target = s.open && !menus ? kDesaturate : 0.0f;
        const float dt = std::clamp(ImGui::GetIO().DeltaTime, 0.0f, 0.1f);
        const float was = g_desat;
        g_desat = target > g_desat ? std::min(target, g_desat + kDesatSpeed * kDesaturate * dt * 0.5f)
                                   : std::max(target, g_desat - kDesatSpeed * kDesaturate * dt);
        if (g_desat != was)
            gsHwSetDesaturate(g_desat);
    }

    void gameFrame(uint8_t *rdram, bool controllable, bool driving, bool shared)
    {
        if (!rdram)
            return;
        const uint32_t ped = rd32(rdram, kPlayerPed);
        captureRadioIcons(rdram);
        // The press: a key no action of the situation has is the wheel's at once (as before); a shared one (Tab, Pick
        // up weapon) waits kHoldMs - let go sooner, it is a tap the action gets; held on, the wheel's until let go.
        // read here, as the actions read their keys at this pad read (read on the host frame it was a frame late: the
        // press's first read would be the action's)
        const int key = g_key.load(std::memory_order_relaxed);
        const bool held = key > 0 && enabled() && !g_menus.load(std::memory_order_relaxed) && ps2control::keyDown(key);
        const auto now = ps2x::hostNow();
        if (held && !g_wasHeld)
        {
            g_pressAt = now;
            g_pending = shared && controllable && ped;
            g_owned = false;
        }
        else if (!held && g_wasHeld && g_pending)
        {
            g_pending = false;
            g_tapUntil = now + std::chrono::milliseconds(kTapMs);
            g_tapReads = kTapReads;
        }
        if (held && g_pending && (!controllable || now - g_pressAt >= std::chrono::milliseconds(kHoldMs)))
        {
            g_pending = false;
            g_owned = controllable; // the game took control meanwhile: the key goes to the actions as it is
        }
        g_wasHeld = held;
        const bool want = held && !g_pending && controllable && ped && enabled();
        if (want)
            g_owned = true;
        if (g_tapReads > 0 || (now < g_tapUntil && !held))
        {
            g_use = KeyUse::Tap;
            if (g_tapReads > 0)
                --g_tapReads;
        }
        else
        {
            g_tapUntil = {};
            g_use = held && (g_pending || g_owned) ? KeyUse::Withhold : KeyUse::Pass;
        }
        if (!g_open && want)
        {
            g_open = true;
            g_mode = driving ? Mode::Radio : Mode::Weapons;
            g_vehicle = driving ? rd32(rdram, ped + kPedVehicle) : 0;
            g_vx = g_vy = 0.0f;
            g_selected.store(-1, std::memory_order_relaxed);
            g_opened.fetch_add(1, std::memory_order_relaxed);
            if (g_slowMotion.load(std::memory_order_relaxed))
            {
                g_savedScale = rdf(rdram, kTimeScale);
                g_scaled = true;
            }
        }
        if (!g_open)
            return;
        const bool sameVehicle = g_mode != Mode::Radio || (driving && rd32(rdram, ped + kPedVehicle) == g_vehicle);
        if (want && sameVehicle)
        {
            Snapshot s;
            s.open = true;
            snapshot(rdram, ped, s);
            makeIcons(rdram, s); // the game's icons of what it shows, once each
            {
                std::lock_guard<std::mutex> lock(g_mutex);
                g_shot = s;
            }
            if (g_scaled)
                wrf(rdram, kTimeScale, g_savedScale * kSlowScale);
            return;
        }
        // closed: by the key (take the pick), or the game took control / the vehicle changed (nothing taken)
        restoreScale(rdram);
        g_open = false;
        Snapshot s;
        {
            std::lock_guard<std::mutex> lock(g_mutex);
            s = g_shot;
            g_shot.open = false;
        }
        const int pick = g_selected.load(std::memory_order_relaxed);
        if (!controllable || !sameVehicle || pick < 0 || pick == s.current)
            return;
        if (s.mode == Mode::Weapons && s.type[pick] >= 0)
        {
            trainer::selectWeapon(s.type[pick]);
            g_picks.fetch_add(1, std::memory_order_relaxed);
        }
        else if (s.mode == Mode::Radio)
        {
            g_radioPick.store(pick, std::memory_order_relaxed);
            g_picks.fetch_add(1, std::memory_order_relaxed);
        }
    }

    bool takeMouse(float dx, float dy)
    {
        if (!g_open)
            return false;
        g_vx += dx;
        g_vy += dy;
        const float len = std::sqrt(g_vx * g_vx + g_vy * g_vy);
        if (len > kReach)
        {
            g_vx *= kReach / len;
            g_vy *= kReach / len;
        }
        if (len > kDeadzone)
            g_selected.store(sectorOf(g_vx, g_vy), std::memory_order_relaxed);
        return true;
    }

    int key() { return enabled() ? g_key.load(std::memory_order_relaxed) : 0; }
    bool enabled() { return g_switchMode.load(std::memory_order_relaxed) != 0; }
    bool replacesOriginal() { return g_switchMode.load(std::memory_order_relaxed) == 1; }
    KeyUse keyUse() { return g_use; }

    int takeRadioPick() { return g_radioPick.exchange(-1, std::memory_order_relaxed); }

    bool open() { return g_open; }
}
