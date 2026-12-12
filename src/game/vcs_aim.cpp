// See vcs_aim.h and game-internals.md 12c.
#include "game/vcs_aim.h"

#include "game/vcs_memory.h"
#include "game/vcs_trainer.h"
#include "ps2_runtime.h"
#include "ps2_runtime_macros.h"
#include "runtime/ps2_control.h"
#include "settings/settings.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <utility>

namespace vcs::aim
{
    bool logOn(); // VCS_AIM_LOG=1

    namespace
    {
        constexpr uint32_t kRamMask = PS2_RAM_MASK;
        constexpr uint32_t kPlayerPed = 0x004E4910u; // CWorld::Players[0].m_pPed
        // the ped (game-internals.md 12, 12c)
        constexpr uint32_t kPedPos = 0x30u, kPedVehicle = 0x480u, kPedState = 0x8C4u, kPedSlot = 0x789u, kPedWeapons = 0x578u;
        constexpr uint32_t kPedTarget = 0x820u;     // what the player is locked on to (the dummy object in free aim)
        constexpr uint32_t kPedAimPoint = 0xC90u;   // the free-aim point (the game keeps the dummy there)
        constexpr uint32_t kPedFreeAimWord = 0xCCCu; // the high word of the flags at +0xCC8: bit 51 = free aim
        constexpr uint32_t kFreeAimBit = 0x00080000u;
        constexpr uint32_t kForcedBit = 0x00200000u; // bit 53: a script's forced free aim (SET_PLAYER_FORCE_FREE_AIMING)
        constexpr uint32_t kEntityFlags = 0x48u;    // & 0xE: 6 ped, 8 object
        constexpr uint32_t kPedAttachedTo = 0x858u; // the vehicle a script attached him to (ATTACH_CHAR_TO_CAR)
        // TheCamera and its CCams (game-internals.md 12b)
        constexpr uint32_t kTheCamera = 0x006F44D0u;
        constexpr uint32_t kActiveCam = kTheCamera + 0x50u;
        constexpr uint32_t kCams = kTheCamera + 0x70u, kCamSize = 0x270u;
        constexpr uint32_t kCamSource = 0x20u, kCamAlpha = 0x78u, kCamBeta = 0x7Cu;
        constexpr uint32_t kCamModeLockOn = 11;
        constexpr uint32_t kCamModeMountedGun = 45; // first person behind a gun on a vehicle (VC's HELICANNON_1STPERSON)
        constexpr uint32_t kTimeStep = 0x004CD110u; // CTimer::ms_fTimeStep (1.0 = 1/50 s)
        // the camera's blend from one CCam to the next (game-internals.md 12c): a byte set while it runs, and its
        // durations in ms (400 into the lock-on / free-aim camera, 350 out of it)
        constexpr uint32_t kTransition = kTheCamera + 0x8D0u;
        constexpr uint32_t kTransitionDurations[2] = {kTheCamera + 0x8DCu, kTheCamera + 0x8E0u};
        constexpr uint32_t kBlendInMs = 100, kBlendOutMs = 200;

        // the hooked functions
        constexpr uint32_t kGameProcess = 0x003BA8D8u;   // CGame::Process: scripts, the world (peds move, guns fire)
        constexpr uint32_t kCameraProcess = 0x00378DD8u; // CCamera::Process: after the world, before the HUD
        constexpr uint32_t kShotLine = 0x002D0870u;      // the weapons' line test (CWorld::ProcessLineOfSight, 8 args)
        constexpr uint32_t kMovesAiming = 0x001F1698u;   // the ped's weapon lets him move while aiming (info byte 0 bit 7)
        constexpr uint32_t kMovesAimingCamReturn = 0x00375B44u; // its call in CCamera::CamControl (FUN_00372450)
        constexpr uint32_t kShotLineReturn = 0x002C47A4u; // its call in FireInstantHit (0x2c3e48) for a locked-on shooter
        constexpr uint32_t kPelletLineReturn = 0x002C8278u; // its call for each shotgun pellet (FUN_002C7C28)
        // [Minty1804 fork] FireInstantHit's other call for a shooter with a target (0x2C490C): taken when the ped's arm is
        // not pointed at it (+0x1D8 bits 0 / 32 and +0x35C bit 0 clear, the test at 0x2C42A4) - the shot then follows the
        // gun's bone (FUN_00175338 of the hand's matrix). The rifles (SMG, assault rifle, AK, M249) lose their arm IK
        // when aimed steeply up, so their free-aim shots went where the barrel pointed, ahead (the player's report,
        // 2026-12-07); the pistols, shotguns and the small SMGs kept it.
        constexpr uint32_t kBoneLineReturn = 0x002C4914u;
        // CPed::SetAttack's (FUN_001D0970) melee check for a player without the free-aim bit: a ped within reach turns the
        // shot into a melee attack (FUN_001D23C8 returns him; SetFight follows)
        constexpr uint32_t kMeleeCheck = 0x001D23C8u, kMeleeCheckReturn = 0x001D12D8u;
        // the free-aim circle: RenderOneXLUSprite (FUN_003A0D08; f15 / f16 its half width / height, f14 the depth) called
        // by the HUD (FUN_00319058) at the screen's centre; its caller's sp + 0x38 the sprite scale (CalcScreenCoors' w)
        constexpr uint32_t kSprite = 0x003A0D08u, kAimCircleReturn = 0x00319424u;
        // [ChrisM-Pek] free aim from the driver's seat (game-internals.md 12c): the car controller's driver fire
        // (FUN_002CEBE0, called from 0x13AE2C), its line test's return, the weapon info getter and its call in the driver's
        // weapon gate, the game's slot selector (traced from SET_CURRENT_CHAR_WEAPON)
        constexpr uint32_t kDriverFire = 0x002CEBE0u, kDriverShotReturn = 0x002CC850u;
        constexpr uint32_t kGetWeaponInfo = 0x00407120u, kDriverInfoReturn = 0x002CEC90u;
        constexpr uint32_t kBikeInfoReturn = 0x002CF538u, kJetSkiInfoReturn = 0x002CF0F0u;
        constexpr uint32_t kSelectWeapon = 0x00200168u;
        constexpr uint32_t kDriverReturn = 0x0013AE34u;
        constexpr uint32_t kRestoreWindows = 0x001000BCu; // unregistered padding between the first two ELF functions
        constexpr uint32_t kWindowFlags = 0x88u;
        // Guest memory for the shot's start point: the EE kernel's area below the game (0x00000-0x7FFFF), unused by the
        // recompiled runtime and the game (all zero in play, 2026-10-31).
        constexpr uint32_t kScratch = 0x00060000u;
        constexpr uint32_t kDriverInfoScratch = kScratch + 0x10;

        constexpr float kDummyDistance = 12.0f; // metres from Vic: the lock drops past ~30 (the weapons' lock-on range)
        constexpr float kPivotHeight = 0.6f;    // the dummy turns about Vic's shoulders
        constexpr float kPitchLimit = 1.2f;
        constexpr float kStartPitchLimit = 0.35f; // aiming starts about level, not where a steep camera looked
        constexpr uint32_t kCamModeFollowPed = 4;
        constexpr float kStickRate = 2.0f;      // radians a second at full tilt (gamepad)
        // in a car (the game's drive-by free aim, FUN_002343E0): the dummy at the gun's range from Vic, between 35 deg
        // below and 20 deg above level. The game's own limit below is 5 deg (70..95 deg from Vic's up), which leaves the
        // wheels of a car alongside out of reach in Jive Drive (willzmkv, gothamor#177); the game skips its 95 deg clamp
        // while the left stick is centred, so the dummy's pitch holds. VCS_CAR_AIM_PITCH=0: the game's 5 deg.
        constexpr float kCarPitchDownGame = -0.0872665f, kCarPitchDown = -0.6108652f, kCarPitchUp = 0.3490659f;
        // on foot (the forced free aim): 50..110 deg from Vic's up (20 deg below level, 40 above), and 110 deg either side
        // of his heading
        constexpr float kFootPitchDown = -0.3490659f, kFootPitchUp = 0.6981317f, kFootYawLimit = 1.9198622f;
        constexpr uint32_t kWeaponInfo = 0x00712770u; // *(*(this) + 4) + type * 0x70: the weapon's info, +8 its range

        // The first shot of the guns that walk while aiming (game-internals.md 12c "The first shot"): CPed::Attack
        // (FUN_001D26C8) blends their attack animation in afresh and lets it run from 0, so the first bullet waits for
        // the fire point (0.43 s for the Mac 10, 0.5 for the Micro SMG). Its SetFinishCallback call right after that
        // blend (FUN_0018ECE8, returning to 0x1D3DAC) is replaced for the player: the callback is stored as the game
        // does, then SetCurrentTime (FUN_0018EB70) runs as a guest tail call with the weapon's loop start (info +0x44),
        // where the animation's held fire loop begins - the gun is already up, the first bullet leaves at once.
        constexpr uint32_t kSetFinishCallback = 0x0018ECE8u, kSetCurrentTime = 0x0018EB70u;
        constexpr uint32_t kAttackBlendReturns[2] = {0x001D1904u, 0x001D3DACu}; // SetAttack (FUN_001D0970), Attack
        constexpr uint32_t kInfoWalksAiming = 0x80u, kInfoLoopStart = 0x44u, kInfoFirePoint = 0x4Cu;
        std::atomic<int> g_quickShot{1};
        std::atomic<uint32_t> g_quickShots{0};

        PS2Runtime::RecompiledFunction g_origGame = nullptr, g_origCamera = nullptr, g_origShotLine = nullptr,
                                       g_origMovesAiming = nullptr, g_origFinishCallback = nullptr, g_origMelee = nullptr,
                                       g_origSprite = nullptr;
        // the free-aim circle (Game > Combat: Aiming circle)
        enum Circle
        {
            CircleOriginal = 0,
            CircleSmall = 1,
            CircleSpread = 2,
        };
        std::atomic<int> g_circle{CircleOriginal};
        std::atomic<uint32_t> g_pellets{0}; // shotgun pellets sent down the camera ray ("aimstate")
        std::atomic<uint32_t> g_meleeSkips{0};
        PS2Runtime::RecompiledFunction g_origDriverFire = nullptr, g_origWeaponInfo = nullptr, g_origBikeFire = nullptr;
        constexpr uint32_t kBikeFire = 0x002CF078u;
        uint32_t g_windowFlags = 0, g_windowBefore[2] = {};
        uint32_t g_restoreRa = 0;       // where kRestoreWindows returns to (the routine's own caller)
        bool g_restorePending = false;  // flags forced, not yet put back
        uint32_t g_driver = 0; // the vehicle as of the latest pad sample (game thread)
        uint32_t g_wheelVehicle = 0, g_weaponReturn = 0;
        int g_driverWheel = 0;
        bool g_vehicleWheel = false;
        std::atomic<bool> g_driverReticle{false};
        uint8_t *g_rdram = nullptr;

        enum class State
        {
            Idle,     // not aiming
            Entering, // R1 + L3 sent: waiting for the game's free-aim lock
            Active,   // the dummy is ours
            Released, // R1 up for a few reports (a lock that went wrong: a ped instead of the dummy, or none), then
                      // Idle again - the game never sees R1 held long enough to lock on to a ped
            Held,     // the gun went (ran dry: the game puts the fists in his hand; or changed) while the button is
                      // held: R1 up until it is let go or a gun is back in hand (then free aim again)
            Script,   // the game's own free aim a script started (a car's drive-by mode, the forced free aim on foot): the
                      // dummy is ours, no buttons
            Mounted,  // a gun on a vehicle a script attached him to (Farewell To Arms' helicopter door): its camera is ours
        };
        // game thread
        State g_state = State::Idle;
        // The waits below are counted in PS2 frames (1/30 s, ps2Frames()): as frames they ran out 4.8 times sooner at
        // 144 fps - the retry, the blend and the hand-back cut short (willzmkv, gothamor#180). VCS_AIM_TIMING=0: a frame
        // counts one, as before.
        float g_wait = 0.0f;          // Entering: PS2 frames waited; Released: PS2 frames left with R1 up
        constexpr float kRetryFrames = 8.0f;
        uint32_t g_dummy = 0;
        float g_yaw = 0, g_pitch = 0; // the aim from Vic's shoulders: yaw from +x toward +y, pitch up
        float g_quickBlend = 0.0f;    // PS2 frames left to shorten the camera's blend into / out of free aim
        uint32_t g_blendMs = kBlendInMs; // to this
        float g_handBack = 0.0f;      // PS2 frames left to give the follow camera the aim's heading when it is back
        float g_handBeta = 0;
        std::atomic<bool> g_active{false};
        std::atomic<uint32_t> g_shots{0}; // shots sent down the camera ray ("aimstate")

        uint32_t rd32(uint32_t a)
        {
            uint32_t v;
            std::memcpy(&v, g_rdram + (a & kRamMask), 4);
            return v;
        }
        void wr32(uint32_t a, uint32_t v) { std::memcpy(g_rdram + (a & kRamMask), &v, 4); }
        float rdf(uint32_t a)
        {
            float v;
            std::memcpy(&v, g_rdram + (a & kRamMask), 4);
            return v;
        }
        void wrf(uint32_t a, float v) { std::memcpy(g_rdram + (a & kRamMask), &v, 4); }
        // this frame as PS2 frames (1/30 s = a step of 50/30): 1 at 30 fps and below, ~0.21 at 144
        float ps2Frames()
        {
            static const bool on = [] {
                const char *e = std::getenv("VCS_AIM_TIMING");
                return !(e && e[0] == '0');
            }();
            if (!on || !g_rdram)
                return 1.0f;
            constexpr float kPs2Step = 50.0f / 30.0f;
            const float step = rdf(kTimeStep);
            if (!(step > 0.0f) || step >= kPs2Step * 0.9f)
                return 1.0f;
            return std::clamp(step / kPs2Step, 0.05f, 1.0f);
        }
        void wrVec(uint32_t a, const float v[3])
        {
            for (int i = 0; i < 3; ++i)
                wrf(a + i * 4, v[i]);
        }

        uint32_t activeCam() { return kCams + g_rdram[kActiveCam] * kCamSize; }
        bool isObject(uint32_t e) { return e && (rd32(e + kEntityFlags) & 0xEu) == 8u; }
        bool freeAimBit(uint32_t ped) { return rd32(ped + kPedFreeAimWord) & kFreeAimBit; }
        void setFreeAimBit(uint32_t ped, bool on)
        {
            const uint32_t w = rd32(ped + kPedFreeAimWord);
            wr32(ped + kPedFreeAimWord, on ? w | kFreeAimBit : w & ~kFreeAimBit);
        }

        // Weapon types (docs/TRAINER.md): 19..29 pistols, shotguns, SMGs, rifles; 33..35 flame-thrower, M249, minigun.
        // Not 30..32 (the snipers and the rocket launcher aim through their scopes), 38 / 39 (camera, binoculars),
        // melee (1..11) or thrown (12..17).
        bool isGun(uint32_t type) { return (type >= 19 && type <= 29) || (type >= 33 && type <= 35); }

        // The game's side-window animation suits pistols and SMGs.
        bool isDriverGun(uint32_t type) { return (type >= 19 && type <= 20) || (type >= 24 && type <= 27); }
        uint32_t slotType(uint32_t ped, int slot) { return rd32(ped + kPedWeapons + slot * 0x1Cu); }
        int weaponSlot(uint32_t ped) { return static_cast<int8_t>(g_rdram[(ped + kPedSlot) & kRamMask]); }
        bool driverGun(uint32_t ped)
        {
            const int slot = weaponSlot(ped);
            return slot >= 0 && slot < 10 && isDriverGun(slotType(ped, slot));
        }

        uint32_t drivenVehicle(uint32_t ped)
        {
            if (!ped || rd32(ped + kPedState) != 0x37)
                return 0;
            const uint32_t vehicle = rd32(ped + kPedVehicle);
            return vehicle && rd32(vehicle + 0x384) == ped ? vehicle : 0;
        }

        uint32_t driverCar(uint32_t ped)
        {
            const uint32_t car = drivenVehicle(ped);
            // [Minty1804 fork] (2026-12-10, the player's wish) every vehicle the game's driver's fire (FUN_002CEBE0,
            // from 0x13AE2C) shoots from, measured with an SMG (shots = rounds used): cars 0, the jet ski 2, bikes 6, the
            // BMX 8, the quad 9. Boats (1: Speeder, Dinghy) fire nothing from the driver's seat, helicopters (4) and
            // planes (5, the hovercraft too) have their own weapons; the RC Bandit (194) is driven from outside.
            if (!car || (rd32(car + 0x54) >> 16) == 194)
                return 0;
            const uint32_t type = rd32(car + 0x354);
            return type == 0 || type == 2 || type == 6 || type == 8 || type == 9 ? car : 0;
        }

        bool onFoot(uint32_t ped) { return ped && !rd32(ped + kPedVehicle) && rd32(ped + kPedState) != 0x37; }

        // The game's free aim, started by a script: bit 51 and the dummy object as the target, in a car (a mission's
        // drive-by mode) or forced (bit 53: the shooting range). Not the player's own (R1 + L3 on foot: neither).
        bool scriptFreeAim(uint32_t ped)
        {
            return ped && freeAimBit(ped) && isObject(rd32(ped + kPedTarget)) &&
                   (rd32(ped + kPedVehicle) || (rd32(ped + kPedFreeAimWord) & kForcedBit));
        }

        // Attached to a vehicle by a script (ATTACH_CHAR_TO_CAR with a weapon) and behind its gun: Vic does not aim
        // through the free aim there, the camera is the aim (game-internals.md 12c).
        bool mountedGun(uint32_t ped)
        {
            return ped && rd32(ped + kPedAttachedTo) && (rd32(activeCam()) & 0xFFFFu) == kCamModeMountedGun;
        }

        float weaponRange(uint32_t ped)
        {
            const int8_t slot = static_cast<int8_t>(g_rdram[(ped + kPedSlot) & kRamMask]);
            const uint32_t type = slot >= 0 && slot < 10 ? rd32(ped + kPedWeapons + slot * 0x1Cu) : 0;
            const uint32_t table = rd32(rd32(kWeaponInfo) + 4);
            const float range = type && type < 60 && table ? rdf(table + type * 0x70u + 8) : 0.0f;
            return range >= 5.0f && range <= 200.0f ? range : 30.0f;
        }

        void dummyPlace(uint32_t ped)
        {
            const float cp = std::cos(g_pitch);
            const float at[3] = {rdf(ped + kPedPos) + kDummyDistance * cp * std::cos(g_yaw),
                                 rdf(ped + kPedPos + 4) + kDummyDistance * cp * std::sin(g_yaw),
                                 rdf(ped + kPedPos + 8) + kPivotHeight + kDummyDistance * std::sin(g_pitch)};
            wrVec(g_dummy + kPedPos, at);
            wrVec(ped + kPedAimPoint, at);
        }

        // The aim along where the camera `cam` looks (its Front), about level.
        void aimAlongCamera(uint32_t cam)
        {
            const float fx = rdf(cam + 0x10), fy = rdf(cam + 0x14), fz = rdf(cam + 0x18);
            g_yaw = std::atan2(fy, fx);
            g_pitch = std::clamp(std::asin(std::clamp(fz, -1.0f, 1.0f)), -kStartPitchLimit, kStartPitchLimit);
        }

        void stop(const char *why)
        {
            if (g_state == State::Active)
            {
                std::fprintf(stderr, "[aim] free aim off (%s)\n", why);
                // the follow camera comes back looking where the aim did (game-internals.md 12c)
                g_handBeta = rdf(activeCam() + kCamBeta);
                g_handBack = 30.0f;
                g_quickBlend = 10.0f;
                g_blendMs = kBlendOutMs;
            }
            g_state = State::Idle;
            g_active = false;
        }

        // Turns the follow camera's view about Vic by `delta` radians (about z): its heading, its source points
        // (+0x220 / +0x230), and this frame's Source, Front, Up and target point.
        void turnFollowCamera(uint32_t cam, uint32_t ped, float delta)
        {
            const float px = rdf(ped + kPedPos), py = rdf(ped + kPedPos + 4), c = std::cos(delta), s = std::sin(delta);
            const float beta = std::fmod(rdf(cam + kCamBeta) + delta, 6.2831855f);
            wrf(cam + kCamBeta, beta < 0.0f ? beta + 6.2831855f : beta);
            for (uint32_t at : {cam + 0x220u, cam + 0x230u, cam + kCamSource, cam + 0x1A0u})
            {
                const float ox = rdf(at) - px, oy = rdf(at + 4) - py;
                wrf(at, px + ox * c - oy * s);
                wrf(at + 4, py + ox * s + oy * c);
            }
            for (uint32_t at : {cam + 0x10u, cam + 0x60u})
            {
                const float x = rdf(at), y = rdf(at + 4);
                wrf(at, x * c - y * s);
                wrf(at + 4, x * s + y * c);
            }
        }

        // CGame::Process: the world runs with the free-aim bit cleared - to the game a lock-on to an object, so Vic
        // walks / strafes / stands as he does locked on with this weapon, and the left stick moves him (in the game's
        // free aim it moves the dummy, and Vic stands still).
        PS2_GUEST_CC void gameProcess(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            if (g_weaponReturn && GPR_U32(ctx, 31) == kGameProcess)
            {
                SET_GPR_U32(ctx, 31, g_weaponReturn);
                g_weaponReturn = 0;
            }
            else if (g_driverWheel)
            {
                const uint32_t ped = rd32(kPlayerPed);
                const int step = g_driverWheel;
                g_driverWheel = 0;
                if (g_wheelVehicle == drivenVehicle(ped))
                {
                    const int current = std::clamp(weaponSlot(ped), 0, 9);
                    for (int i = 1; i < 10; ++i)
                    {
                        const int slot = (current + step * i + 10) % 10;
                        if (!isDriverGun(slotType(ped, slot)) || !rd32(ped + kPedWeapons + slot * 0x1Cu + 0xC))
                            continue;
                        // The selector returns here before CGame::Process runs; it can yield like any guest call.
                        g_weaponReturn = GPR_U32(ctx, 31);
                        SET_GPR_U32(ctx, 31, kGameProcess);
                        SET_GPR_U32(ctx, 4, ped);
                        SET_GPR_U32(ctx, 5, slot);
                        ctx->pc = kSelectWeapon;
                        return;
                    }
                }
            }
            if (g_state == State::Active)
                if (const uint32_t ped = rd32(kPlayerPed))
                    setFreeAimBit(ped, false);
            g_origGame(rdram, ctx, runtime);
        }

        // CCamera::Process: the camera and then the HUD see free aim again (its camera centres the dummy, its circle is
        // drawn on it).
        // Also: the blend between the follow camera and the free-aim camera, started by the update when the mode changes
        // (400 ms in, 350 ms out, eased), is cut to 100 ms in and 200 ms out the frames after free aim starts or ends -
        // a PC shooter's aim comes up at once; going out takes about as long as Vic's raising the gun takes going in
        // (the user's ask). Other blends (cutscenes, vehicles, the PS2 lock-on) are the game's.
        PS2_GUEST_CC void cameraProcess(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            if (g_state == State::Active)
                if (const uint32_t ped = rd32(kPlayerPed); ped && rd32(ped + kPedTarget) == g_dummy)
                    setFreeAimBit(ped, true);
            if (g_quickBlend > 0.0f)
            {
                g_quickBlend = std::max(0.0f, g_quickBlend - ps2Frames());
                if (rdram[kTransition])
                    for (uint32_t at : kTransitionDurations)
                        wr32(at, std::min(rd32(at), g_blendMs));
            }
            g_origCamera(rdram, ctx, runtime);
        }

        // Does the ped's weapon let him move while aiming (FUN_001F1698, a0 the ped)? CCamera::CamControl asks when the
        // camera goes from the lock-on camera back to the follow camera: with a gun that stands Vic still (shotguns,
        // rifles, the SMG, heavy weapons) it cuts to the follow camera at once, with one that walks it blends (game-
        // internals.md 12c). Leaving free aim, that question is answered yes for the camera, so every gun's aim ends
        // in the same blend (the user's report: the stand-still guns' end was instant). Nothing else asks it here.
        PS2_GUEST_CC void movesAiming(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            if (g_handBack > 0 && GPR_U32(ctx, 31) == kMovesAimingCamReturn)
            {
                SET_GPR_U64(ctx, 2, 1);
                ctx->pc = GPR_U32(ctx, 31);
                return;
            }
            g_origMovesAiming(rdram, ctx, runtime);
        }

        bool lookingLeft(uint32_t cam)
        {
            const uint32_t front = cam + 0x10;
            return rdf(front) * rdf(g_driver) + rdf(front + 4) * rdf(g_driver + 4) +
                   rdf(front + 8) * rdf(g_driver + 8) < 0.0f;
        }

        PS2_GUEST_CC void restoreWindows(uint8_t *, R5900Context *ctx, PS2Runtime *)
        {
            wr32(g_windowFlags, g_windowBefore[0]);
            wr32(g_windowFlags + 4, g_windowBefore[1]);
            g_restorePending = false;
            SET_GPR_U32(ctx, 31, g_restoreRa);
            ctx->pc = g_restoreRa;
        }

        // [Minty1804 fork] (2026-12-10, the player's wish: the lean-out to match the aim better) The game has one clip a
        // side for the driver's drive-by (0x69 / 0x6A, or 0x6B / 0x6C by a car flag, FUN_002CEBE0 0x2CED40), each pointing
        // straight out of its window: aimed ahead, the gun pointed 90 deg off. Two things bring the pose nearer the aim:
        // - the side is held until the aim is kSideHold past the car's axis (it flipped on the sign of a dot product, so
        //   near straight ahead or behind the clip snapped from window to window);
        // - the torso is turned from the window toward the aim by the game's own IK, CPedIK::PointGunInDirection
        //   FUN_002EE6F0 (a0 the IK at ped + 0x330, f12 a yaw - the torso's yaw is f12 minus the ped's heading, clamped to
        //   +-50 deg by the torso table 0x4881D8, put on top of the clip - f13 the pitch). The game runs it from the ped's
        //   ProcessControl through CPed::PointGunAt FUN_001F1438 (call at 0x1F8990, ra 0x1F8998) when ped +0x1C8 bit 8 is
        //   set: that bit is set at the same ProcessControl's weapon info call (ra 0x1F88D0) while the driver aims, and
        //   PointGunAt is replaced then by PointGunInDirection with the yaw from the window to the aim (and the bit cleared).
        //   Measured: the torso's yaw is the asked one up to 50 deg; shots and the lean-out unchanged. VCS_DRIVER_IK=0: no
        //   turn (the side hold stays).
        constexpr uint32_t kPointGunAt = 0x001F1438u, kPointGunInDirection = 0x002EE6F0u;
        constexpr uint32_t kAimInfoReturn = 0x001F88D0u; // ProcessControl's weapon info call, before its aim test
        constexpr uint32_t kPedFlags = 0x1C8u, kAimingGunBit = 0x100u, kPedIk = 0x330u;
        constexpr float kSideHold = 0.2618f; // 15 deg
        // bikes: the clip ahead, left past 55 deg, back ahead under 35 (the torso covers 50 deg either side of a clip)
        constexpr float kAheadIn = 0.6109f, kAheadOut = 0.9599f;
        constexpr uint32_t kFrameCounter = 0x004CD124u; // CTimer::m_FrameCounter
        PS2Runtime::RecompiledFunction g_origPointGunAt = nullptr, g_origPointGunInDirection = nullptr;
        bool g_ikOn = true;
        bool g_ikSet = false;    // we set ped +0x1C8 bit 8 this ProcessControl
        float g_ikTurn = 0.0f;   // the aim's angle from the window's (radians, + left), from the driver's fire
        uint32_t g_ikFrame = 0;  // the frame counter of that
        int g_side = 1;          // the window the driver leans out of: 1 left, -1 right, 0 ahead (bikes' own clip)
        uint32_t g_sideCar = 0;  // the car the side is held for

        float headingOf(uint32_t matrix) { return std::atan2(-rdf(matrix + 0x10), rdf(matrix + 0x14)); }
        float wrapAngle(float a)
        {
            while (a > 3.14159265f)
                a -= 6.28318531f;
            while (a < -3.14159265f)
                a += 6.28318531f;
            return a;
        }

        // PointGunInDirection's last step puts the yaw on the torso's keyframe: FUN_0024E468 (a0 the quaternion, a1 an axis,
        // f12 degrees, a2 2 = in the frame of the bone it hangs from) from 0x2EE9D8, $s1 the skeleton (+4 bones, +0x28
        // their matrices of 64 bytes, +0x30 {id} of 8). The axis is that bone's first, up along the spine (the constant
        // 1 0 0 at 0x4B46E8): right for somebody upright; a rider bent over the tank turned about his slanting back, and
        // the gun rose as he turned (measured on the PCJ: 45 deg of turn lifted it by 39). For the driver it is the
        // world's vertical in that bone's frame instead. On a bike he turns half as far again as the torso's table lets
        // him (50 deg -> 75): behind him there is no clip.
        constexpr uint32_t kRotateFrame = 0x0024E468u, kTorsoYawReturn = 0x002EE9E0u;
        constexpr uint32_t kTorsoParent = 2u;      // the bone's id the torso (id 3, ped +0x2C0) hangs from
        constexpr uint32_t kTorsoAxis = 0x60180u;  // our axis, next to the stand-in association
        constexpr float kBikeTurn = 1.5f;
        PS2Runtime::RecompiledFunction g_origRotateFrame = nullptr;
        bool g_ikOurs = false; // the running PointGunInDirection is the driver's
        PS2_GUEST_CC void rotateFrame(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            if (GPR_U32(ctx, 31) == kTorsoYawReturn && GPR_U32(ctx, 18) == rd32(kPlayerPed) + kPedIk &&
                std::exchange(g_ikOurs, false))
            {
                const uint32_t hier = GPR_U32(ctx, 17), n = rd32(hier + 4u), ids = rd32(hier + 0x30u);
                for (uint32_t i = 0; i < n && i < 64u; ++i)
                    if ((rd32(ids + i * 8u) & 0xFFu) == kTorsoParent)
                    {
                        const uint32_t m = rd32(hier + 0x28u) + i * 64u;
                        const float x = rdf(m + 8u), y = rdf(m + 0x18u), z = rdf(m + 0x28u), l = std::sqrt(x * x + y * y + z * z);
                        if (l > 0.5f && l < 2.0f && x > 0.2f)
                        {
                            wrf(kTorsoAxis, x / l);
                            wrf(kTorsoAxis + 4u, y / l);
                            wrf(kTorsoAxis + 8u, z / l);
                            SET_GPR_U32(ctx, 5, kTorsoAxis);
                        }
                        break;
                    }
                if (g_driver && rd32(g_driver + 0x354u) != 0)
                    ctx->f[12] *= kBikeTurn;
            }
            g_origRotateFrame(rdram, ctx, runtime);
        }

        PS2_GUEST_CC void pointGunAt(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            const uint32_t ped = GPR_U32(ctx, 4);
            if (g_ikSet && ped == rd32(kPlayerPed))
            {
                g_ikSet = false;
                wr32(ped + kPedFlags, rd32(ped + kPedFlags) & ~kAimingGunBit);
                SET_GPR_U32(ctx, 4, ped + kPedIk);
                ctx->f[12] = headingOf(ped) + g_ikTurn / (g_origRotateFrame && rd32(g_driver + 0x354u) != 0 ? kBikeTurn : 1.0f);
                ctx->f[13] = 0.0f;
                g_ikOurs = g_origRotateFrame != nullptr;
                g_origPointGunInDirection(rdram, ctx, runtime); // in PointGunAt's place: returns to its caller
                return;
            }
            g_origPointGunAt(rdram, ctx, runtime);
        }

        // The chase camera's window flags choose the lean-out's side: set for the routine's call alone, put back by the
        // guest continuation kRestoreWindows at its return (even if it yields before it finishes).
        void forceWindows(R5900Context *ctx, uint32_t cam, int side)
        {
            g_windowFlags = cam + kWindowFlags;
            g_windowBefore[0] = rd32(g_windowFlags);
            g_windowBefore[1] = rd32(g_windowFlags + 4);
            wr32(g_windowFlags, side == 1);
            wr32(g_windowFlags + 4, side == -1);
            g_restoreRa = GPR_U32(ctx, 31);
            g_restorePending = true;
            SET_GPR_U32(ctx, 31, kRestoreWindows);
        }

        // [Minty1804 fork] (2026-12-11, the player's wish) The driver of a car aims with the passenger's lean-out.
        // The game's passengers (Jive Drive, FUN_00216B60; game-internals.md 12c "The passenger's lean-out") sit on the
        // window's sill, and the held clip's *time* is the aim, so the gun follows it all the way round: the window clip
        // on the seat's own side, the roof clip (firing over the car) on the other, a short clip between them when the
        // aim crosses the car's axis. The left seats' clips fit the driver's window. Only the pose is run here, from the
        // hook on the driver's fire (guest calls chained before it); the shots, their rate and the ammo stay
        // FUN_002CEBE0's: it looks its own window clip up (0x69 / 0x6A) and fires once that has stopped, so those lookups
        // are answered with a stand-in (kLeanClip: running until Vic is out of the window, then stopped) and it neither
        // plays its clip nor waits for it. VCS_DRIVER_LEAN=0: the driver's own clips with the torso turned, as before.
        constexpr uint32_t kBlendAnim = 0x00215868u; // CAnimManager::BlendAnimation(ped, clump, group, id, f12 delta)
        constexpr uint32_t kLeanGroup = 0x3B;        // "driveby"
        constexpr uint32_t kLeanBegin = 0xF2, kLeanWindow = 0xF3, kLeanRoof = 0xF4;
        constexpr uint32_t kLeanRearToRoof = 0xF5, kLeanRearToWindow = 0xF6, kLeanFrontToRoof = 0xF7, kLeanFrontToWindow = 0xF8;
        constexpr uint32_t kCarSit = 0x61, kCarSitLow = 0x62;       // the driver's seat, and a low car's
        constexpr uint32_t kSteerFirst = 0x65, kDriverClipLast = 0x6C; // his steering and the old window clips (partial)
        constexpr uint32_t kAnimManager = 0x0048F048u;
        constexpr uint32_t kLeanClip = kScratch + 0x100; // the stand-in association
        constexpr uint32_t kOwnClipReturns[2] = {0x002CEDA4u, 0x002CEE54u}; // FUN_002CEBE0's lookups of the side's own clip
        constexpr float kLeanCross = 0.14f; // 8 deg past the axis before he changes side
        // How far Vic is moved out of his seat while he leans out, by model: the seat's and the window's places differ from
        // one body to the next (a van's door stands further out, a lorry's sill higher), the clip does not, and the door
        // or the roof cut through him. Outwards and up in metres, on top of the seat (CPed::SetPedPositionInCar
        // FUN_0020C468 hands the driver's seat to FUN_00214AD0 first). `roof` false: the roof is too high to fire over -
        // he aims right through the cabin from his seat, the driver's own clip with the torso turned.
        struct LeanFit
        {
            uint16_t model;
            float out, up;
            bool roof;
        };
        constexpr LeanFit kLeanFits[] = {
            // chosen on pictures of each at 5, -90 and 178 deg (2026-12-11)
            {180, 0.15f, 0.10f, true},  // Bobcat
            {182, 0.18f, 0.15f, true},  // Burrito
            {200, 0.15f, 0.10f, true},  // Landstalker
            {183, 0.12f, 0.08f, true},  // Cabbie
            {195, 0.12f, 0.08f, true},  // Glendale
            {197, 0.12f, 0.08f, true},  // Hermes
            {267, 0.12f, 0.08f, true},  // Cuban Hermes
            {271, 0.12f, 0.08f, true},  // Regina
            {210, 0.25f, 0.28f, true},  // Pony
            {217, 0.20f, 0.20f, true},  // Walton
            {218, 0.22f, 0.15f, true},  // Barracks OL
            {220, 0.28f, 0.30f, true},  // Flatbed
            {221, 0.22f, 0.15f, true},  // Barracks OL
            {223, 0.16f, 0.14f, true},  // Moonbeam
            {224, 0.28f, 0.30f, true},  // Rumpo
            {234, 0.28f, 0.36f, true},  // VCPD Enforcer
            {240, 0.22f, 0.24f, true},  // Securicar
            {245, 0.20f, 0.16f, true},  // Sandking
            {268, 0.22f, 0.22f, true},  // FBI Rancher
            {269, 0.22f, 0.20f, true},  // Gang Rancher
            {216, 0.22f, 0.12f, false}, // Linerunner
            {227, 0.22f, 0.12f, false}, // Ambulance
            {235, 0.22f, 0.12f, false}, // Boxville
            {236, 0.22f, 0.12f, false}, // Benson
            {238, 0.22f, 0.12f, false}, // Mule
            {241, 0.22f, 0.12f, false}, // Trashmaster
            {243, 0.22f, 0.12f, false}, // Yankee
            {244, 0.22f, 0.12f, false}, // Mr. Whoopee
        };
        LeanFit g_leanTune = {0, 0.0f, 0.0f, true}; // leanstate fit <out> <up> <roof>: instead of the table, model 1
        LeanFit leanFit(uint32_t car)
        {
            const uint16_t model = static_cast<uint16_t>(rd32(car + 0x54u) >> 16);
            if (g_leanTune.model)
                return g_leanTune;
            for (const LeanFit &f : kLeanFits)
                if (f.model == model)
                    return f;
            return {model, 0.0f, 0.0f, true};
        }
        constexpr uint32_t kSeatAdjust = 0x00214AD0u, kSeatAdjustReturn = 0x0020C7ECu; // the driver's seat, a1 its place
        PS2Runtime::RecompiledFunction g_origSeatAdjust = nullptr;
        float g_leanOut = 0.0f; // 0 in the seat .. 1 moved out; over a fifth of a second
        uint32_t g_leanOutAt = 0;
        struct Lean
        {
            enum Phase { None, Begin, Held, Crossing } phase = None;
            uint32_t car = 0, ped = 0, clip = 0;
            bool roof = false;
            float rel = 0.0f; // the aim from the car's axis, + left
        } g_lean;
        bool g_leanOn = true;
        uint32_t g_leanPc = 0; // the guest calls' return
        struct LeanCall
        {
            uint32_t fn, a0, a1, a2, a3;
            float f12;
            uint32_t hold; // the clip to stop and set to the aim once the call is back
        };
        bool g_leanBack = false; // the pose's guest calls are done: the driver's fire itself now
        struct
        {
            __m128i ra, a0;
            uint32_t hold;
        } g_leanReturn;

        uint32_t findClip(uint32_t ped, uint32_t id)
        {
            uint32_t a = rd32(rd32(rd32(ped + 0x50u) + 0x18u));
            while (a && (rd32(a + 0x30u) & 0xFFFFu) != id)
                a = rd32(a);
            return a;
        }
        float clipLength(uint32_t assoc) { return rdf(rd32(assoc + 0x20u) + 0x20u); }
        bool clipEnded(uint32_t assoc)
        {
            return !assoc || !(rd32(assoc + 8u) & 1u) || rdf(assoc + 0x28u) >= clipLength(assoc) - 1e-3f;
        }
        // the block's clips are in memory (the group's entry: 0x14 bytes, +4 its associations)
        bool leanClipsLoaded()
        {
            const uint32_t mgr = rd32(kAnimManager);
            const uint32_t groups = mgr ? rd32(rd32(mgr + 0xCu) + 0x1014Cu) : 0;
            return groups && rd32(groups + kLeanGroup * 0x14u + 4u);
        }
        // The held clip's time for the aim. FUN_00216B60 takes it from the cosine of the angle, up to 20 deg off; here it is
        // from the gun's own direction along each clip, measured (leanstate, 26 times a clip, 2026-12-11): straight lines,
        // the roof clip 0 to 180 deg, the window clip 6.6 deg at its start, 87.3 at half, 179.3 at its end.
        std::atomic<float> g_leanTest{-1.0f}; // leanstate <0..1>: the held clip's time fixed, to measure where it points
        float leanTime(uint32_t assoc, bool roof, float rel)
        {
            if (const float t = g_leanTest.load(std::memory_order_relaxed); t >= 0.0f)
                return clipLength(assoc) * std::min(t, 0.999f);
            constexpr float kDeg = 57.29578f;
            // the side's own half circle; past the axis (before he changes side) the clip's end
            const float side = wrapAngle(roof ? -rel : rel) * kDeg;
            const float a = side >= 0.0f ? side : side < -90.0f ? 180.0f : 0.0f;
            const float t = roof ? a / 180.0f : a < 87.3f ? (a - 6.6f) / 161.4f : 0.5f + (a - 87.3f) / 184.0f;
            return clipLength(assoc) * std::clamp(t, 0.0f, 0.999f);
        }
        // Cars whose window or body the pose does not fit (pictures of every car, 2026-12-11): the Domestobot (no window),
        // the Patriot (he sits far inside: his head came through the roof), the Coach, the Rhino, the Forklift (head in its roof). The driver's own there.
        bool leanFits(uint32_t car)
        {
            const uint32_t model = rd32(car + 0x54u) >> 16;
            return rd32(car + 0x354u) == 0 && model != 208 && model != 209 && model != 237 && model != 246 && model != 251;
        }
        // out of the car or no longer its driver: the lean-out's clips fade under whatever the game plays then
        void leanDrop()
        {
            for (uint32_t id = kLeanBegin; g_lean.ped == rd32(kPlayerPed) && id <= kLeanFrontToWindow; ++id)
                if (const uint32_t a = findClip(g_lean.ped, id))
                {
                    wrf(a + 0x24u, -8.0f);
                    wr32(a + 8u, rd32(a + 8u) | 4u);
                }
            g_lean = {};
        }
        // The pose's next step for this frame; true: `call` is to be made before the driver's fire.
        bool leanStep(uint32_t car, uint32_t ped, bool aiming, LeanCall &call)
        {
            const uint32_t clump = rd32(ped + 0x50u);
            const auto blend = [&](uint32_t group, uint32_t id, float delta, bool hold) {
                g_lean.clip = id;
                call = {kBlendAnim, ped, clump, group, id, delta, hold ? id : 0u};
                return true;
            };
            if (!aiming)
            {
                if (g_lean.phase == Lean::None)
                    return false;
                const bool low = (rd32(car + 0x264u) >> 15) & 1u; // +0x260 bit 47
                g_lean = {};
                call = {kBlendAnim, ped, clump, 0, low ? kCarSitLow : kCarSit, 5.0f, 0};
                return true;
            }
            // his arms are the lean-out's: the steering clips go on top of any pose
            for (uint32_t a = rd32(rd32(clump + 0x18u)); a; a = rd32(a))
                if (const uint32_t id = rd32(a + 0x30u) & 0xFFFFu; id >= kSteerFirst && id <= kDriverClipLast)
                {
                    wrf(a + 0x10u, 0.0f);
                    wrf(a + 0x24u, -1000.0f);
                    wr32(a + 8u, rd32(a + 8u) | 4u);
                }
            const float rel = g_lean.rel;
            const bool wantRoof = !leanFit(car).roof ? false : g_lean.phase == Lean::None || g_lean.phase == Lean::Begin ? rel < 0.0f
                                  : std::sin(rel) > std::sin(kLeanCross)                    ? false
                                  : std::sin(rel) < -std::sin(kLeanCross)                   ? true
                                                                                            : g_lean.roof;
            switch (g_lean.phase)
            {
            case Lean::None:
                g_lean.phase = Lean::Begin;
                g_lean.car = car;
                g_lean.ped = ped;
                return blend(kLeanGroup, kLeanBegin, 8.0f, false);
            case Lean::Begin:
            case Lean::Crossing:
                if (!clipEnded(findClip(ped, g_lean.clip)))
                    return false;
                if (g_lean.phase == Lean::Begin)
                    g_lean.roof = wantRoof;
                g_lean.phase = Lean::Held;
                return blend(kLeanGroup, g_lean.roof ? kLeanRoof : kLeanWindow, 8.0f, true);
            case Lean::Held:
                if (wantRoof != g_lean.roof)
                {
                    const bool front = std::cos(rel) >= 0.0f;
                    g_lean.roof = wantRoof;
                    g_lean.phase = Lean::Crossing;
                    return blend(kLeanGroup, wantRoof ? (front ? kLeanFrontToRoof : kLeanRearToRoof)
                                                      : (front ? kLeanFrontToWindow : kLeanRearToWindow), 8.0f, false);
                }
                if (const uint32_t a = findClip(ped, g_lean.clip); !a || rdf(a + 0x24u) < 0.0f)
                    return blend(kLeanGroup, g_lean.clip, 8.0f, true); // something else took the pose over
                else
                {
                    wr32(a + 8u, rd32(a + 8u) & ~1u);
                    call = {kSetCurrentTime, a, 0, 0, 0, leanTime(a, g_lean.roof, rel), 0};
                    return true;
                }
            }
            return false;
        }
        void leanGuestCall(R5900Context *ctx, const LeanCall &c)
        {
            SET_GPR_U32(ctx, 4, c.a0);
            SET_GPR_U32(ctx, 5, c.a1);
            SET_GPR_U32(ctx, 6, c.a2);
            SET_GPR_U32(ctx, 7, c.a3);
            ctx->f[12] = c.f12;
            SET_GPR_U32(ctx, 31, g_leanPc);
            g_leanReturn.hold = c.hold;
            ctx->pc = c.fn;
        }
        PS2_GUEST_CC void leanReturn(uint8_t *, R5900Context *ctx, PS2Runtime *)
        {
            if (const uint32_t hold = std::exchange(g_leanReturn.hold, 0u))
                if (const uint32_t a = findClip(g_lean.ped, hold))
                {
                    wr32(a + 8u, rd32(a + 8u) & ~1u);
                    leanGuestCall(ctx, {kSetCurrentTime, a, 0, 0, 0, leanTime(a, g_lean.roof, g_lean.rel), 0});
                    return;
                }
            g_leanBack = true;
            ctx->r[4] = g_leanReturn.a0;
            ctx->r[31] = g_leanReturn.ra;
            ctx->pc = kDriverFire;
        }
        PS2_GUEST_CC void seatAdjust(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            const uint32_t ped = GPR_U32(ctx, 4), at = GPR_U32(ctx, 5);
            if (GPR_U32(ctx, 31) == kSeatAdjustReturn && ped == rd32(kPlayerPed) && (g_lean.phase != Lean::None || g_leanOut > 0.0f))
            {
                const uint32_t now = rd32(0x004CD104u); // CTimer::m_snTimeInMilliseconds
                const float step = static_cast<float>(std::min(now - g_leanOutAt, 100u)) / 200.0f;
                g_leanOutAt = now;
                g_leanOut = std::clamp(g_leanOut + (g_lean.phase != Lean::None ? step : -step), 0.0f, 1.0f);
                const uint32_t car = rd32(ped + kPedVehicle);
                if (car && rd32(car + 0x354u) == 0)
                {
                    const LeanFit fit = leanFit(car);
                    wrf(at, rdf(at) + fit.out * g_leanOut); // + outwards: the seat's x is mirrored after this
                    wrf(at + 8u, rdf(at + 8u) + fit.up * g_leanOut);
                }
            }
            g_origSeatAdjust(rdram, ctx, runtime);
        }
        // before the driver's fire: the pose's guest call, which comes back to it
        bool lean(R5900Context *ctx, uint32_t car)
        {
            if (!g_leanOn || GPR_U32(ctx, 31) != kDriverReturn)
                return false;
            const uint32_t ped = rd32(kPlayerPed);
            bool aiming = car == g_driver && car && leanFits(car) && driverGun(ped) && leanClipsLoaded();
            if (aiming && !leanFit(car).roof)
            {
                const uint32_t cam = activeCam();
                const float left = std::sin(wrapAngle(std::atan2(-rdf(cam + 0x10), rdf(cam + 0x14)) - headingOf(car)));
                aiming = left > (g_lean.phase == Lean::None ? 0.0f : -std::sin(kLeanCross));
            }
            if (!aiming && (g_lean.phase == Lean::None || car != g_lean.car))
                return false;
            if (aiming && g_lean.phase != Lean::None && (g_lean.car != car || g_lean.ped != ped))
                g_lean = {};
            if (aiming)
            {
                const uint32_t cam = activeCam();
                g_lean.rel = wrapAngle(std::atan2(-rdf(cam + 0x10), rdf(cam + 0x14)) - headingOf(car));
            }
            LeanCall call;
            if (!leanStep(car, ped, aiming, call))
                return false;
            g_leanReturn.ra = ctx->r[31];
            g_leanReturn.a0 = ctx->r[4];
            leanGuestCall(ctx, call);
            return true;
        }

        // where the gun points when the driver fires, from the hand's matrix (a3) the shot's muzzle is put through
        // (FUN_00175338 from 0x2CC37C): the gun lies along the hand's first axis. For leanstate.
        constexpr uint32_t kTransformPoints = 0x00175338u, kDriverMuzzleReturn = 0x002CC384u,
                           kBikeMuzzleReturn = 0x002CB930u;
        PS2Runtime::RecompiledFunction g_origTransformPoints = nullptr;
        std::atomic<float> g_leanGun{0.0f}, g_leanGunPitch{0.0f};
        PS2_GUEST_CC void transformPoints(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            if ((GPR_U32(ctx, 31) == kDriverMuzzleReturn || GPR_U32(ctx, 31) == kBikeMuzzleReturn) && GPR_U32(ctx, 18) == g_driver && g_driver)
            {
                const uint32_t m = GPR_U32(ctx, 7);
                const float x = rdf(m), y = rdf(m + 4), z = rdf(m + 8);
                g_leanGun.store(wrapAngle(std::atan2(-x, y) - headingOf(g_driver)) * 57.29578f);
                g_leanGunPitch.store(std::atan2(z, std::hypot(x, y)) * 57.29578f);
            }
            g_origTransformPoints(rdram, ctx, runtime);
        }

        // The side the driver fires to (g_side), held past a few degrees; returns the aim's angle from the vehicle's axis
        // (+ left). Bikes, the BMX, the quad and the jet ski have a clip ahead too; cars a side only.
        float chooseSide(uint32_t car, uint32_t cam)
        {
            const float rel = wrapAngle(std::atan2(-rdf(cam + 0x10), rdf(cam + 0x14)) - headingOf(car));
            const bool ahead = rd32(car + 0x354u) != 0;
            const float a = std::fabs(rel);
            if (g_sideCar != car)
            {
                g_sideCar = car;
                g_side = ahead && a < kAheadIn ? 0 : (rel > 0.0f ? 1 : -1);
            }
            else if (g_side == 0)
            {
                if (a > kAheadOut)
                    g_side = rel > 0.0f ? 1 : -1;
            }
            else if (ahead && a < kAheadIn)
                g_side = 0;
            else if (g_side == 1 ? (rel < -kSideHold && rel > -3.14159265f + kSideHold)
                                 : (rel > kSideHold && rel < 3.14159265f - kSideHold))
                g_side = -g_side;
            return rel;
        }

        PS2_GUEST_CC void driverFire(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            const uint32_t car = GPR_U32(ctx, 4);
            if (!std::exchange(g_leanBack, false) && lean(ctx, car))
                return;
            if (g_driver && car == g_driver && GPR_U32(ctx, 31) == kDriverReturn)
            {
                const uint32_t ped = rd32(kPlayerPed);
                if (driverGun(ped))
                {
                    // The chase camera's window flags choose the lean-out animation. Restore them at the guest return,
                    // even if the driver routine yields before it finishes.
                    const uint32_t cam = activeCam();
                    const float rel = chooseSide(car, cam);
                    if (g_lean.phase != Lean::None) // the side he fires to is the pose's
                    {
                        g_side = g_lean.roof ? -1 : 1;
                        wr32(kLeanClip + 8u, g_lean.phase == Lean::Begin ? 1u : 0u);
                        wrf(kLeanClip + 0x24u, 0.0f);
                    }
                    else if (rd32(car + 0x354u) == 0 && g_leanOn && !leanFit(car).roof)
                        g_side = -1; // too high a roof: leaning out to the left, through the cabin to the right
                    g_ikTurn = wrapAngle(rel - static_cast<float>(g_side) * 1.57079633f);
                    std::memcpy(&g_ikFrame, rdram + kFrameCounter, 4);
                    if (!g_restorePending)
                        forceWindows(ctx, cam, g_side);
                }
            }
            g_origDriverFire(rdram, ctx, runtime);
        }

        // [Minty1804 fork] (2026-12-11, the player's report: no pose on a bike) Bikes, the BMX, the quad and the jet ski fire
        // from FUN_002CF078 (a0 the vehicle, a1 its driver, a2 the bike's animation group; through the vehicles' own
        // FUN_002CF818 / 002CF840, the jet ski through FUN_002CF4A8). It reads the same window flags: with one set the
        // side's clip is held (0xC9 left, 0xCA right) for as long, with neither the one ahead (0xCB), that one only with
        // the fire button down. While the driver aims: the flags as the aim is, the fire button taken as down for the
        // choice of the clip alone (its call returning to kAheadTestReturn; the shot asks again), the clips blended in
        // instead of put on at once (AddAnimation -> BlendAnimation, the old one left to it), and the torso turned from
        // the clip toward the aim by the game's IK as in a car (driverWeaponInfo, pointGunAt).
        constexpr uint32_t kAheadTest = 0x00285F20u, kAheadTestReturn = 0x002CF1ACu;
        constexpr uint32_t kAddAnim = 0x00224FD0u;
        constexpr uint32_t kBikeAddReturns[3] = {0x002CF258u, 0x002CF304u, 0x002CF3A8u};
        // FUN_002CF078's lookups of clips it drops at once: the other ways' and, with no aim, all three
        constexpr uint32_t kBikeDropReturns[9] = {0x002CF1C4u, 0x002CF1E8u, 0x002CF270u, 0x002CF294u, 0x002CF314u, 0x002CF338u,
                                                  0x002CF420u, 0x002CF444u, 0x002CF468u};
        PS2Runtime::RecompiledFunction g_origAheadTest = nullptr, g_origAddAnim = nullptr;
        uint32_t g_bikePed = 0; // the driver posed by us: his clips fade until he gets off or aims no more
        bool g_bikeAiming = false;
        constexpr float kBikeClipYaw = 1.57079633f; // the side clips' direction from the bike's axis

        PS2_GUEST_CC void bikeFire(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            const uint32_t bike = GPR_U32(ctx, 4), ped = GPR_U32(ctx, 5);
            g_bikeAiming = false;
            if (g_driver && bike == g_driver && ped == rd32(kPlayerPed) && driverGun(ped))
            {
                const uint32_t cam = activeCam();
                const float rel = chooseSide(bike, cam);
                g_ikTurn = wrapAngle(rel - static_cast<float>(g_side) * kBikeClipYaw);
                std::memcpy(&g_ikFrame, rdram + kFrameCounter, 4);
                g_bikeAiming = true;
                g_bikePed = ped;
                if (!g_restorePending)
                    forceWindows(ctx, cam, g_side);
            }
            g_origBikeFire(rdram, ctx, runtime);
        }
        PS2_GUEST_CC void aheadTest(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            if (g_bikeAiming && GPR_U32(ctx, 31) == kAheadTestReturn && GPR_U32(ctx, 16) == g_bikePed)
            {
                SET_GPR_U64(ctx, 2, 1);
                ctx->pc = kAheadTestReturn;
                return;
            }
            g_origAheadTest(rdram, ctx, runtime);
        }
        PS2_GUEST_CC void addAnim(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            const uint32_t ra = GPR_U32(ctx, 31);
            if (g_bikeAiming && (ra == kBikeAddReturns[0] || ra == kBikeAddReturns[1] || ra == kBikeAddReturns[2]) &&
                GPR_U32(ctx, 16) == g_bikePed) // $s0 the ped
            {
                SET_GPR_U32(ctx, 4, g_bikePed);
                ctx->f[12] = 8.0f;
                ctx->pc = kBlendAnim;
                return;
            }
            g_origAddAnim(rdram, ctx, runtime);
        }

        PS2_GUEST_CC void driverWeaponInfo(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            const uint32_t type = GPR_U32(ctx, 4);
            if (g_ikOn && GPR_U32(ctx, 31) == kAimInfoReturn)
            {
                const uint32_t ped = GPR_U32(ctx, 18); // ProcessControl's $s2
                if (ped && ped == rd32(kPlayerPed))
                {
                    uint32_t frame;
                    std::memcpy(&frame, rdram + kFrameCounter, 4);
                    // the driver's fire ran this frame or the last (the car may be processed after the ped)
                    const bool aimingNow = g_driver && rd32(ped + kPedVehicle) == g_driver && driverGun(ped) &&
                                           frame - g_ikFrame <= 1u &&
                                           g_lean.phase == Lean::None;
                    if (aimingNow)
                        wr32(ped + kPedFlags, rd32(ped + kPedFlags) | kAimingGunBit);
                    else if (g_ikSet)
                        wr32(ped + kPedFlags, rd32(ped + kPedFlags) & ~kAimingGunBit);
                    g_ikSet = aimingNow;
                }
            }
            // the driver's weapon gate in each of the game's drive-by routines: cars (FUN_002CEBE0, the vehicle in $s3),
            // bikes, the BMX and the quad (FUN_002CF4A8, $s5), the jet ski (FUN_002CF078 from it, $s6)
            const uint32_t ra = GPR_U32(ctx, 31);
            const bool gate = (ra == kDriverInfoReturn && GPR_U32(ctx, 19) == g_driver) ||
                              (ra == kBikeInfoReturn && GPR_U32(ctx, 21) == g_driver) ||
                              (ra == kJetSkiInfoReturn && GPR_U32(ctx, 22) == g_driver);
            if (g_driver && gate && type >= 19 && type <= 20)
            {
                // The driver checks for weapon slot 5 here. Give this check a copy so all other users see the pistol's slot.
                const uint32_t table = rd32(rd32(kWeaponInfo) + 4);
                std::memcpy(rdram + kDriverInfoScratch, rdram + ((table + type * 0x70u) & kRamMask), 0x70);
                wr32(kDriverInfoScratch + 0x68, 5);
                SET_GPR_U32(ctx, 2, kDriverInfoScratch);
                ctx->pc = ra;
                return;
            }
            g_origWeaponInfo(rdram, ctx, runtime);
        }

        // The weapons' line test (from a0 to a1; t1 the shooter). For the player's free-aim shot (FireInstantHit's call
        // for a locked-on shooter) the line is the camera's through the circle: from the point on it level with the gun
        // to as far as the gun reaches. The gun's own start (a0) is left for the tracer and the impact's effects; the
        // end (a1, FireInstantHit's) gets the camera line's end, so the tracer goes where the shot went.
        //
        // The shotgun's pellets (FUN_002C7C28: a horizontal fan about the line from the gun to the target, a line test
        // each) go the same way: each pellet's line is the camera's, turned by the pellet's own angle in the fan, so the
        // fan is centred on the circle instead of on the line from the gun - up close those two part (the gun is beside
        // the camera's line), and a man right under the circle was missed (the user's report, 2026-11-18).
        //
        // Both start kStartBack short of the gun's depth along the camera's line: a man pressed against Vic, beside the
        // gun, is hit as well (the shooter himself is the test's ignored entity, t1).
        constexpr float kStartBack = 0.75f;
        PS2_GUEST_CC void shotLine(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            const uint32_t ped = rd32(kPlayerPed), ra = GPR_U32(ctx, 31);
            // [ChrisM-Pek] the driver's shot (driverFire): the line through the reticle above the car
            const bool driver = g_driver && ra == kDriverShotReturn && GPR_U32(ctx, 18) == g_driver;
            const bool atDummy = (g_state == State::Active || g_state == State::Script) &&
                                 (ra == kShotLineReturn || ra == kPelletLineReturn || ra == kBoneLineReturn) && ped &&
                                 rd32(ped + kPedTarget) == g_dummy;
            if (logOn() && ped && GPR_U32(ctx, 9) == ped && !atDummy && !driver)
                std::fprintf(stderr, "[aim] the player's line test from ra 0x%x not through the circle (state %d, target 0x%x, dummy 0x%x)\n",
                             ra, static_cast<int>(g_state), rd32(ped + kPedTarget), g_dummy);
            if ((driver || atDummy) && ped && GPR_U32(ctx, 9) == ped)
            {
                const uint32_t from = GPR_U32(ctx, 4), to = GPR_U32(ctx, 5), cam = activeCam();
                const float src[3] = {rdf(cam + kCamSource), rdf(cam + kCamSource + 4), rdf(cam + kCamSource + 8)};
                const float gun[3] = {rdf(from), rdf(from + 4), rdf(from + 8)};
                const float end[3] = {rdf(to), rdf(to + 4), rdf(to + 8)};
                float aim[3] = {}, dir[3];
                if (driver)
                {
                    // The vertical half-extent is the PS2's horizontal tan(FOV/2) divided by 4:3, even in Hor+.
                    const float fov = std::clamp(rdf(cam + 0x134), 1.0f, 130.0f);
                    const float up = (1.0f - 2.0f * kDriverReticleY) * 0.75f * std::tan(fov * 0.008726646f);
                    for (int i = 0; i < 3; ++i)
                        dir[i] = rdf(cam + 0x10 + i * 4) + up * rdf(cam + 0x60 + i * 4);
                }
                else
                    for (int i = 0; i < 3; ++i)
                    {
                        aim[i] = rdf(g_dummy + kPedPos + i * 4);
                        dir[i] = aim[i] - src[i];
                    }
                const float len = std::sqrt(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]);
                const float range = driver ? weaponRange(ped) :
                    std::sqrt((end[0] - gun[0]) * (end[0] - gun[0]) + (end[1] - gun[1]) * (end[1] - gun[1]) +
                              (end[2] - gun[2]) * (end[2] - gun[2]));
                if (len > 0.01f && range > 0.01f)
                {
                    for (float &d : dir)
                        d /= len;
                    if (ra == kPelletLineReturn)
                    {
                        // the pellet's turn in the fan: its heading from the gun less the target's
                        float turn = std::atan2(end[1] - gun[1], end[0] - gun[0]) - std::atan2(aim[1] - gun[1], aim[0] - gun[0]);
                        turn = std::remainder(turn, 6.2831855f);
                        const float c = std::cos(turn), s = std::sin(turn), x = dir[0], y = dir[1];
                        dir[0] = x * c - y * s;
                        dir[1] = x * s + y * c;
                    }
                    const float along = std::max(0.0f, (gun[0] - src[0]) * dir[0] + (gun[1] - src[1]) * dir[1] +
                                                           (gun[2] - src[2]) * dir[2] - kStartBack);
                    const float start[3] = {src[0] + dir[0] * along, src[1] + dir[1] * along, src[2] + dir[2] * along};
                    const float stop[3] = {start[0] + dir[0] * range, start[1] + dir[1] * range, start[2] + dir[2] * range};
                    wrVec(kScratch, start);
                    wr32(kScratch + 12, 0);
                    if (ra == kPelletLineReturn)
                    {
                        // the pellet's own end stays (the loop may build the next from it): the line's end is ours
                        wrVec(kScratch + 16, stop);
                        wr32(kScratch + 28, 0);
                        SET_GPR_U32(ctx, 5, kScratch + 16);
                    }
                    else
                        wrVec(to, stop);
                    SET_GPR_U32(ctx, 4, kScratch);
                    (ra == kPelletLineReturn ? g_pellets : g_shots).fetch_add(1, std::memory_order_relaxed);
                }
            }
            g_origShotLine(rdram, ctx, runtime);
        }

        // SetAttack's melee check (kMeleeCheck): in free aim the world runs without the free-aim bit (gameProcess), so the
        // check the game skips in its own free aim ran - a man within reach turned the shot into a swing of the gun that
        // did nothing (the user's report: up close the shotgun "would not fire"). Answered "no one" for the player in
        // free aim, as with the bit set.
        PS2_GUEST_CC void meleeCheck(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            const uint32_t ped = rd32(kPlayerPed);
            if ((g_state == State::Active || g_state == State::Script) && GPR_U32(ctx, 31) == kMeleeCheckReturn && ped &&
                GPR_U32(ctx, 4) == ped && rd32(ped + kPedTarget) == g_dummy)
            {
                g_meleeSkips.fetch_add(1, std::memory_order_relaxed);
                SET_GPR_U64(ctx, 2, 0);
                ctx->pc = GPR_U32(ctx, 31);
                return;
            }
            g_origMelee(rdram, ctx, runtime);
        }

        // The half-angle of a shotgun's pellet fan (FUN_002C7C28's), 0 for the other guns: no spread for the player
        // (his accuracy is 100 - FireInstantHit's offsets are zero; game-internals.md 12c "Spread").
        float fanHalfAngle(uint32_t ped)
        {
            const int8_t slot = static_cast<int8_t>(g_rdram[(ped + kPedSlot) & kRamMask]);
            switch (slot >= 0 && slot < 10 ? rd32(ped + kPedWeapons + slot * 0x1Cu) : 0)
            {
            case 21: return 0.157f / 2;  // the shotgun: 3 pellets over 0.157 rad
            case 22: return 0.1047f / 2; // the stubby shotgun: 3 over 0.1047
            case 23: return 0.314f / 2;  // the SPAS 12: 5 over 0.314
            default: return 0.0f;
            }
        }

        // The driver's circle (2026-12-11, the player's wish: the one used on foot): the HUD's own routine FUN_00319058 draws
        // it. It stops when the crosshair's record at 0x6EDD30 is off (+0 on, +0x10 a place, +0x2C the colour, +0x30 the
        // ped aimed at or 0, +0x34 his health), projects the place, and with bit 51 of the player's +0xCC8 (free aim) puts
        // the circle at the screen's centre, its depth and scale the place's. For the driver the record is on for that
        // call, its place ahead of the camera at the dummy's distance, the bit with it; both are put back when the circle
        // is drawn (sprite), which also moves it to the height the shots go to.
        constexpr uint32_t kDrawCircle = 0x00319058u, kCrosshair = 0x006EDD30u, kPlayerAimBits = 0xCC8u + 4u;
        constexpr uint32_t kAimBit51 = 1u << 19;
        PS2Runtime::RecompiledFunction g_origDrawCircle = nullptr;
        bool g_driverCircle = false;
        uint32_t g_crosshairWas[14] = {}, g_aimBitsWas = 0;
        void restoreCrosshair()
        {
            if (!std::exchange(g_driverCircle, false))
                return;
            for (uint32_t i = 0; i < 14; ++i)
                wr32(kCrosshair + i * 4u, g_crosshairWas[i]);
            if (const uint32_t ped = rd32(kPlayerPed); ped && !(g_aimBitsWas & kAimBit51))
                wr32(ped + kPlayerAimBits, rd32(ped + kPlayerAimBits) & ~kAimBit51);
        }
        PS2_GUEST_CC void drawCircle(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            restoreCrosshair();
            const uint32_t ped = rd32(kPlayerPed), cam = activeCam();
            if (ped && cam && driverReticle() && !vcs::trainer::toggle(vcs::trainer::HideHud))
            {
                for (uint32_t i = 0; i < 14; ++i)
                    g_crosshairWas[i] = rd32(kCrosshair + i * 4u);
                g_aimBitsWas = rd32(ped + kPlayerAimBits);
                g_driverCircle = true;
                wr32(kCrosshair, 1u);
                wr32(kCrosshair + 0x30u, 0u);
                for (uint32_t i = 0; i < 3; ++i)
                    wrf(kCrosshair + 0x10u + i * 4u, rdf(cam + kCamSource + i * 4u) + kDummyDistance * rdf(cam + 0x10u + i * 4u));
                wr32(kCrosshair + 0x2Cu, 0xFFFFFFFFu);
                wr32(ped + kPlayerAimBits, g_aimBitsWas | kAimBit51);
            }
            g_origDrawCircle(rdram, ctx, runtime);
        }

        // The free-aim circle (kSprite from the HUD): Original keeps the game's 28 pixels (of 640); Small draws it at half
        // that; Spread at the size of the gun's shot - a dot for the guns that hit where the circle's centre is, the fan
        // of pellets at the aim's distance for a shotgun.
        PS2_GUEST_CC void sprite(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            const int mode = g_circle.load(std::memory_order_relaxed);
            const uint32_t ped = rd32(kPlayerPed);
            if (GPR_U32(ctx, 31) == kAimCircleReturn)
            {
                if (logOn())
                    std::fprintf(stderr, "[aim-log] circle %u %u %u at %.1f %.1f half %.2f %.2f depth %.2f scale %.3f\n",
                                 GPR_U32(ctx, 4), GPR_U32(ctx, 5), GPR_U32(ctx, 6), ctx->f[12], ctx->f[13], ctx->f[15], ctx->f[16],
                                 ctx->f[14], rdf(GPR_U32(ctx, 29) + 0x38));
                if (g_driverCircle)
                {
                    ctx->f[13] *= 2.0f * kDriverReticleY; // the centre's height comes in
                    restoreCrosshair();
                }
            }
            if (mode != CircleOriginal && GPR_U32(ctx, 31) == kAimCircleReturn && ped)
            {
                constexpr float kOriginal = 14.0f, kSmall = 7.0f, kLargest = 64.0f;
                float half = kSmall;
                if (mode == CircleSpread)
                    if (const float fan = fanHalfAngle(ped); fan > 0.0f)
                    {
                        // a width at the circle's depth on screen: times CalcScreenCoors' w (the caller's sp + 0x38)
                        const float depth = ctx->f[14], scale = rdf(GPR_U32(ctx, 29) + 0x38);
                        if (depth > 0.0f && scale > 0.0f && std::isfinite(scale))
                            half = std::clamp(std::tan(fan) * depth * scale, kSmall, kLargest);
                    }
                const float k = half / kOriginal; // f15 is 10.5 on the game's own widescreen: kept in proportion
                ctx->f[15] *= k;
                ctx->f[16] *= k;
            }
            g_origSprite(rdram, ctx, runtime);
        }

        // Aim speed (Game > Combat): CPedIK's limb tables (VC's, game-internals.md 12c "Raising the gun") -
        // per limb max / min yaw, the yaw step, max / min pitch, the pitch step, radians; the steps are taken once a frame
        // toward the target. Head 0x4881A8, head restore 0x4881C0, torso 0x4881D8, upper arm 0x4881F0, lower arm 0x488208.
        // The functions that read them (all with a0 the CPedIK, whose +0 is its ped) get the steps scaled for the player:
        // twice as fast per second as at 30 fps (x 2 x the time step / 1.667), never slower than the original at the frame
        // rate played (its steps are per frame: a higher frame rate already turns the limbs faster).
        constexpr uint32_t kLimbTables = 0x004881A8u;
        constexpr int kLimbCount = 5;
        constexpr uint32_t kIkReaders[] = {0x002EE188u, 0x002EE4C0u, 0x002EE6F0u, 0x002EEA28u, 0x002EEED0u};
        PS2Runtime::RecompiledFunction g_origIk[std::size(kIkReaders)] = {};
        std::atomic<int> g_aimSpeed{1}; // x1 (Original), 2, 3
        float g_limbSteps[kLimbCount][2] = {}; // the executable's steps, read at the first call
        int g_limbRead = 0;                   // 0 not yet, 1 read, -1 not the tables expected (left alone)
        bool g_limbScaled = false;
        void limbSteps(bool player)
        {
            if (g_limbRead == 0)
            {
                // VC's tables: steps of 15 / 8, 10 / 5, 8 / 5, 20 / 20, 15 / 10 degrees
                const bool tables = std::fabs(rdf(kLimbTables + 8) - 0.2617994f) < 1e-4f &&
                                    std::fabs(rdf(kLimbTables + 3 * 24 + 8) - 0.3490659f) < 1e-4f &&
                                    std::fabs(rdf(kLimbTables + 4 * 24 + 8) - 0.2617994f) < 1e-4f;
                g_limbRead = tables ? 1 : -1;
                if (!tables)
                    std::fprintf(stderr, "[aim] the limb tables not found: Aim speed left alone\n");
                for (int i = 0; tables && i < kLimbCount; ++i)
                {
                    g_limbSteps[i][0] = rdf(kLimbTables + i * 24u + 8u);
                    g_limbSteps[i][1] = rdf(kLimbTables + i * 24u + 20u);
                }
            }
            if (g_limbRead < 0)
                return;
            const int k = g_aimSpeed.load(std::memory_order_relaxed);
            const bool scale = player && k > 1;
            if (!scale && !g_limbScaled)
                return;
            // x2 for both: x3 with Faster's immediate raise left the arm pointing aside, not at the circle (2026-11-18)
            const float f = scale ? std::max(1.0f, 2.0f * std::clamp(rdf(kTimeStep), 0.05f, 3.4f) / (50.0f / 30.0f)) : 1.0f;
            for (int i = 0; i < kLimbCount; ++i)
            {
                wrf(kLimbTables + i * 24u + 8u, g_limbSteps[i][0] * f);
                wrf(kLimbTables + i * 24u + 20u, g_limbSteps[i][1] * f);
            }
            g_limbScaled = scale;
        }
        template <int I> PS2_GUEST_CC void ikReader(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            const uint32_t ik = GPR_U32(ctx, 4);
            const bool player = rd32(ik) == rd32(kPlayerPed);
            limbSteps(player);
            if (player && logOn()) // CPedIK: +0xC / +0x10 the torso's yaw / pitch, +0x2C its flags (1 torso done, 4 aims with the arm)
                std::fprintf(stderr, "[aim-log] ik%d t=%u flags=%x torso=%.2f,%.2f\n", I, rd32(0x004CD104u), rd32(ik + 0x2C),
                             rdf(ik + 0xC), rdf(ik + 0x10));
            g_origIk[I](rdram, ctx, runtime);
        }

        // CAnimManager::BlendAnimation(a0 clump, a1 group, a2 animation, f12 blend delta): the player's, logged (VCS_AIM_LOG)
        PS2Runtime::RecompiledFunction g_origBlendAnim = nullptr;
        // CPed::SetLockOnTarget-like (FUN_0023AD28, a0 ped, a1 target; through the vtable at 0x490324): its caller, logged
        PS2Runtime::RecompiledFunction g_origLockOn = nullptr;
        PS2_GUEST_CC void lockOnLog(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            if (GPR_U32(ctx, 4) == rd32(kPlayerPed))
                std::fprintf(stderr, "[aim-log] lock-on t=%u ra=0x%x target=0x%x state=0x%x\n", rd32(0x004CD104u),
                             GPR_U32(ctx, 31), GPR_U32(ctx, 5), rd32(GPR_U32(ctx, 4) + kPedState));
            g_origLockOn(rdram, ctx, runtime);
        }
        // the game's free-aim entry (FUN_002394D8, a0 the player): its caller, logged
        PS2Runtime::RecompiledFunction g_origFreeAimEnter = nullptr;
        PS2_GUEST_CC void freeAimEnterLog(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            std::fprintf(stderr, "[aim-log] free-aim enter t=%u ra=0x%x state=0x%x\n", rd32(0x004CD104u), GPR_U32(ctx, 31),
                         rd32(GPR_U32(ctx, 4) + kPedState));
            g_origFreeAimEnter(rdram, ctx, runtime);
        }
        PS2_GUEST_CC void blendAnim(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            const uint32_t ped = rd32(kPlayerPed);
            if (ped && GPR_U32(ctx, 4) == rd32(ped + 0x50u))
                std::fprintf(stderr, "[aim-log] blend t=%u ra=0x%x group=%d anim=%d delta=%.2f state=0x%x\n", rd32(0x004CD104u),
                             GPR_U32(ctx, 31), static_cast<int>(GPR_U32(ctx, 5)), static_cast<int>(GPR_U32(ctx, 6)), ctx->f[12],
                             rd32(ped + kPedState));
            g_origBlendAnim(rdram, ctx, runtime);
        }

        // CAnimBlendAssociation::SetFinishCallback(a0 assoc, a1 callback, a2 data): see kSetFinishCallback.
        PS2_GUEST_CC void finishCallback(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            const uint32_t assoc = GPR_U32(ctx, 4), ped = GPR_U32(ctx, 6);
            static const bool log = [] { const char *e = std::getenv("VCS_AIM_LOG"); return e && e[0] == '1'; }();
            if (log && ped && ped == rd32(kPlayerPed))
                std::fprintf(stderr, "[aim-log] finish-callback ra=0x%x cb=0x%x assoc=0x%x anim=%d time=%.4f\n",
                             GPR_U32(ctx, 31), GPR_U32(ctx, 5), assoc, assoc ? (int)(int16_t)rd32(assoc + 0x30) : -1,
                             assoc ? rdf(assoc + 0x28) : 0.0f);
            if (g_quickShot.load(std::memory_order_relaxed) && (GPR_U32(ctx, 31) == kAttackBlendReturns[0] || GPR_U32(ctx, 31) == kAttackBlendReturns[1]) && assoc &&
                ped && ped == rd32(kPlayerPed))
            {
                const int8_t slot = static_cast<int8_t>(g_rdram[(ped + kPedSlot) & kRamMask]);
                const uint32_t type = slot >= 0 && slot < 10 ? rd32(ped + kPedWeapons + slot * 0x1Cu) : 0;
                const uint32_t table = rd32(rd32(kWeaponInfo) + 4);
                const uint32_t info = isGun(type) && table ? table + type * 0x70u : 0;
                const float start = info ? rdf(info + kInfoLoopStart) : 0.0f;
                if (info && (rd32(info) & kInfoWalksAiming) && start > 0.0f && start < rdf(info + kInfoFirePoint) &&
                    rdf(assoc + 0x28) < start)
                {
                    // FUN_0018ECE8's body: data, the callback kind, the callback
                    wr32(assoc + 0x3C, ped);
                    wr32(assoc + 0x34, 1);
                    wr32(assoc + 0x38, GPR_U32(ctx, 5));
                    // SetCurrentTime(assoc, start), returning where SetFinishCallback would have
                    ctx->f[12] = start;
                    ctx->pc = kSetCurrentTime;
                    g_quickShots.fetch_add(1, std::memory_order_relaxed);
                    return;
                }
            }
            g_origFinishCallback(rdram, ctx, runtime);
        }

        // The gun's raise when aiming starts (game-internals.md 12c "Aim start"): FUN_001D06A0, every frame while he aims,
        // looks up the weapon's aim animation (FUN_002159A8 -> RpAnimBlendClumpGetAssociation, FUN_001787E8) and, once
        // its time passes 0.4 x the weapon's loop start (info +0x44; +0x50 for the crouched one), jumps it to the loop
        // start and sets the IK's "aims with the arm" flag (CPedIK +0x2C bit 2): the arm swings up to the target only
        // then (~200 ms after the button at 30 fps). The lookup is done here, on the host (the same list walk), and for
        // the player with Aim speed above Original the animation's time is moved to that point sooner: Fast at half of
        // it, Faster as soon as the torso has turned - the game's own jump does the rest.
        constexpr uint32_t kGetAssoc = 0x001787E8u;
        constexpr uint32_t kRaiseLookupReturns[2] = {0x001D06F4u, 0x001D074Cu}; // FUN_002159A8's calls in FUN_001D06A0
        constexpr uint32_t kRaiseLoopStart[2] = {0x44u, 0x50u};
        constexpr float kRaiseJoin = 0.4f; // FUN_001D06A0's 0x3ECCCCCD
        std::atomic<uint32_t> g_raiseSkips{0};
        PS2Runtime::RecompiledFunction g_origGetAssoc = nullptr;
        PS2_GUEST_CC void getAssoc(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            (void)rdram;
            (void)runtime;
            const uint32_t clump = GPR_U32(ctx, 4);
            const uint16_t id = static_cast<uint16_t>(GPR_U32(ctx, 5));
            // the driver's fire looking for its window clip while he leans out with the passenger's
            if (const uint32_t ra = GPR_U32(ctx, 31); g_lean.phase != Lean::None && g_driver && g_driver == g_lean.car &&
                (ra == kOwnClipReturns[0] || ra == kOwnClipReturns[1]) && clump == rd32(g_lean.ped + 0x50u))
            {
                SET_GPR_U64(ctx, 2, kLeanClip);
                ctx->pc = ra;
                return;
            }
            uint32_t a = rd32(rd32(clump + 0x18u));
            while (a && static_cast<uint16_t>(rd32(a + 0x30u)) != id)
                a = rd32(a);
            // a bike's aiming clip about to be dropped at once: faded out instead, and not found
            if (const uint32_t ra = GPR_U32(ctx, 31); a && g_bikePed && clump == rd32(g_bikePed + 0x50u) && g_bikePed == rd32(kPlayerPed) &&
                std::find(std::begin(kBikeDropReturns), std::end(kBikeDropReturns), ra) != std::end(kBikeDropReturns))
            {
                wrf(a + 0x24u, -8.0f);
                wr32(a + 8u, rd32(a + 8u) | 4u);
                a = 0;
            }
            const int k = g_aimSpeed.load(std::memory_order_relaxed);
            if (a && (k > 1 || logOn()))
            {
                const uint32_t ped = rd32(kPlayerPed), ret = rd32(GPR_U32(ctx, 29) + 0x18u); // FUN_002159A8's saved $ra
                const int which = ret == kRaiseLookupReturns[0] ? 0 : ret == kRaiseLookupReturns[1] ? 1 : -1;
                if (which >= 0 && ped && clump == rd32(ped + 0x50u))
                {
                    const int8_t slot = static_cast<int8_t>(g_rdram[(ped + kPedSlot) & kRamMask]);
                    const uint32_t type = slot >= 0 && slot < 10 ? rd32(ped + kPedWeapons + slot * 0x1Cu) : 0;
                    const uint32_t table = rd32(rd32(kWeaponInfo) + 4);
                    const uint32_t info = isGun(type) && table ? table + type * 0x70u : 0;
                    const float join = info ? kRaiseJoin * rdf(info + kRaiseLoopStart[which]) : 0.0f, t = rdf(a + 0x28u);
                    if (logOn())
                        std::fprintf(stderr, "[aim-log] raise t=%u anim=%d time=%.3f join=%.3f\n", rd32(0x004CD104u), id, t,
                                     join);
                    // Faster: as soon as the torso has turned (its "done" flag, or its yaw still since the last frame). The
                    // arm takes over from the torso when it starts, and the torso stops where it is: started before it had
                    // turned, the arm (its yaw only 5 / -120 deg) pointed aside of the circle (seen at 144 fps).
                    const uint32_t ik = ped + 0x330u;
                    const float yaw = rdf(ik + 0xCu);
                    static float s_yaw = 0.0f;
                    static uint32_t s_when = 0;
                    const uint32_t now = rd32(0x004CD104u); // CTimer::m_snTimeInMilliseconds
                    const bool turned = (rd32(ik + 0x2Cu) & 1u) ||
                                        (now - s_when < 200u && now != s_when && yaw != 0.0f && std::fabs(yaw - s_yaw) < 1e-4f);
                    if (now != s_when)
                        s_yaw = yaw, s_when = now;
                    if (k > 1 && join > 0.0f && t <= join && (t >= join * 0.5f || (k == 3 && turned)))
                    {
                        wrf(a + 0x28u, join + 1e-4f);
                        g_raiseSkips.fetch_add(1, std::memory_order_relaxed);
                    }
                }
            }
            SET_GPR_U64(ctx, 2, a);
            ctx->pc = GPR_U32(ctx, 31);
        }

        // a jump (the ped state from take-off to the end of the landing) and a sprint (game-internals.md 12c)
        constexpr uint32_t kPedStateJump = 0x2Bu;
        constexpr uint32_t kPedMoveState = 0x8D4u, kMoveSprint = 5; // FUN_00235D30 checks it before the free-aim entry
    }

    namespace
    {
        // [Minty1804 fork] Keep aiming when hit (Game > Combat, off by default; the player's report, 2026-12-07: with
        // the stubby, police fire kept him from shooting without knocking him down). game-internals.md 12c "Hit while
        // aiming". CPed::Attack (FUN_001D26C8) plays the reload animation (0xD8, 0x1D3904..0x1D3A2C) when the attack
        // animation is past its loop end (info +0x48, $f22) or no longer running (association +8 bit 0 clear) while the
        // weapon is reloading (state 2). A hit stops the attack animation (the flinch, anims 32 / 33); a shotgun is in
        // state 2 after every shot, so a hit then plays the reload: it blends the attack animation out, whose end clears
        // the attack (FUN_001D1930 -> SetIdle) - the gun down until the reload ends (~0.9 s a hit). For the player, at
        // the pad test just before that branch (FUN_00286580 from 0x1D3884, player-only: $s2 the ped, $s3 the info, $s4
        // the attack association), the running bit is set back when the animation was stopped before its loop end with
        // the weapon reloading: the attack goes on, the reload finishes inside it as without a hit. A clip run dry (the
        // animation past its loop end) still plays the reload. The hit's flinch (32 / 33) still plays over the gun: the
        // attack animation, running again, is blended back in by the game once it ends. VCS_KEEP_AIM=0|1 for one run.
        constexpr uint32_t kPadTestReturn = 0x001D388Cu, kPadTest = 0x00286580u;
        constexpr uint32_t kInfoLoopEnd = 0x48u, kAssocFlags = 0x8u, kAssocTime = 0x28u;
        std::atomic<int> g_keepAim{0};
        std::atomic<uint32_t> g_keepAimHits{0};
        PS2Runtime::RecompiledFunction g_origPadTest = nullptr;
        PS2_GUEST_CC void padTest(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            if (GPR_U32(ctx, 31) == kPadTestReturn && g_keepAim.load(std::memory_order_relaxed))
            {
                const uint32_t ped = GPR_U32(ctx, 18), info = GPR_U32(ctx, 19), assoc = GPR_U32(ctx, 20);
                if (ped && ped == rd32(kPlayerPed) && info && assoc && rd32(ped + kPedState) == 0x10u)
                {
                    const int8_t slot = static_cast<int8_t>(g_rdram[(ped + kPedSlot) & kRamMask]);
                    const uint32_t state = slot >= 0 && slot < 10 ? rd32(ped + kPedWeapons + slot * 0x1Cu + 4u) : 0;
                    const uint32_t flags = rd32(assoc + kAssocFlags);
                    if (state == 2 && !(flags & 1u) && rdf(assoc + kAssocTime) <= rdf(info + kInfoLoopEnd))
                    {
                        wr32(assoc + kAssocFlags, flags | 1u);
                        g_keepAimHits.fetch_add(1, std::memory_order_relaxed);
                        if (logOn())
                            std::fprintf(stderr, "[aim-log] keep aim: attack animation %d running again at %.2f (flags 0x%x)\n",
                                         static_cast<int>(static_cast<int16_t>(rd32(assoc + 0x30u))), rdf(assoc + kAssocTime), flags);
                    }
                }
            }
            g_origPadTest(rdram, ctx, runtime);
        }
    }

    bool logOn();

    void registerSettings()
    {
        // The instant first shot is always on (the user's choice, 2026-11-17: no menu option any more). The Micro SMG
        // and the Mac 10 fire as soon as fire is pressed; the original plays the start of the firing animation first.
        // VCS_QUICK_FIRST_SHOT=0 brings the original back for one run.
        const char *e = std::getenv("VCS_QUICK_FIRST_SHOT");
        g_quickShot.store(e && e[0] == '0' ? 0 : 1, std::memory_order_relaxed);

        settings::Spec s;
        s.key = "enhance.aim_circle";
        s.page = "Game";
        s.section = "Combat";
        s.label = "Aiming circle";
        s.help = "The circle of free aim. Original: the game's. Small: half its size. Spread: as big as the shot - a small "
                 "dot for guns (they hit its centre), the spread of the pellets for shotguns.";
        s.type = settings::Type::Choice;
        s.choices = {{"Original", CircleOriginal}, {"Small", CircleSmall}, {"Spread", CircleSpread}};
        s.defaultValue = CircleOriginal;
        s.env = "VCS_AIM_CIRCLE";
        s.onChange = [](int v) { g_circle.store(v, std::memory_order_relaxed); };
        settings::add(s);

        s = {};
        s.key = "enhance.aim_speed";
        s.page = "Game";
        s.section = "Combat";
        s.label = "Aim speed";
        s.help = "How fast Vic raises his gun when he starts aiming, and turns his arms and body with the aim (other people "
                 "as in the game). Fast: the gun up in about two thirds of the game's time. Faster: at once.";
        s.type = settings::Type::Choice;
        // [Minty1804 fork] the game's own speed (1) is no choice any more (the player's, 2026-12-09); VCS_AIM_SPEED=1
        // still gives one run the original. An old vcs.ini's 1 reads as Fast.
        s.choices = {{"Fast", 2}, {"Faster", 3}};
        s.defaultValue = 2;
        s.env = "VCS_AIM_SPEED";
        s.onChange = [](int v) {
            const char *e = std::getenv("VCS_AIM_SPEED");
            g_aimSpeed.store(e && e[0] == '1' ? 1 : std::clamp(v, 2, 3), std::memory_order_relaxed);
        };
        settings::add(s);

        // [Minty1804 fork] Keep aiming when hit: always on, no setting (the player's choice, 2026-12-09); VCS_KEEP_AIM=0
        // gives one run the game's way back (a hit just after a shot plays the reload and takes the gun down).
        {
            const char *e = std::getenv("VCS_KEEP_AIM");
            g_keepAim.store(e && e[0] == '0' ? 0 : 1, std::memory_order_relaxed);
        }
    }

    void install(PS2Runtime &runtime)
    {
        g_rdram = runtime.memory().getRDRAM();
        if ((g_origPadTest = runtime.lookupFunction(kPadTest)))
            runtime.replaceFunction(kPadTest, &padTest);
        if ((g_origFinishCallback = runtime.lookupFunction(kSetFinishCallback)))
            runtime.replaceFunction(kSetFinishCallback, &finishCallback);
        if ((g_origGetAssoc = runtime.lookupFunction(kGetAssoc)))
            runtime.replaceFunction(kGetAssoc, &getAssoc);
        if (logOn() && (g_origLockOn = runtime.lookupFunction(0x0023AD28u)))
            runtime.replaceFunction(0x0023AD28u, &lockOnLog);
        if (logOn() && (g_origFreeAimEnter = runtime.lookupFunction(0x002394D8u)))
            runtime.replaceFunction(0x002394D8u, &freeAimEnterLog);
        if (logOn() && (g_origBlendAnim = runtime.lookupFunction(0x00215868u)))
            runtime.replaceFunction(0x00215868u, &blendAnim);
        {
            bool all = true;
            for (size_t i = 0; i < std::size(kIkReaders); ++i)
                all = all && (g_origIk[i] = runtime.lookupFunction(kIkReaders[i]));
            if (all)
            {
                runtime.replaceFunction(kIkReaders[0], &ikReader<0>);
                runtime.replaceFunction(kIkReaders[1], &ikReader<1>);
                runtime.replaceFunction(kIkReaders[2], &ikReader<2>);
                runtime.replaceFunction(kIkReaders[3], &ikReader<3>);
                runtime.replaceFunction(kIkReaders[4], &ikReader<4>);
            }
            else
                std::fprintf(stderr, "[aim] the IK functions not found: Aim speed left alone\n");
        }
        // quickshot -> ok on=<0|1> shots=<attacks started at the loop start so far>
        ps2control::addCommand("quickshot", [](const std::string &, ps2control::Reply reply) {
            char text[64];
            std::snprintf(text, sizeof(text), "ok on=%d shots=%u", g_quickShot.load(), g_quickShots.load());
            reply(text);
        });
        // CGame::Process before the switch: the wheel's weapon change in a vehicle works with free aim off too
        g_origGame = runtime.lookupFunction(kGameProcess);
        if (!g_origGame)
            return;
        g_vehicleWheel = runtime.hasFunction(kSelectWeapon);
        runtime.replaceFunction(kGameProcess, &gameProcess);
        if (const char *e = std::getenv("VCS_FREEAIM"); e && e[0] == '0')
        {
            std::fprintf(stderr, "[aim] free aim off (VCS_FREEAIM=0)\n");
            return;
        }
        g_origCamera = runtime.lookupFunction(kCameraProcess);
        g_origShotLine = runtime.lookupFunction(kShotLine);
        g_origMovesAiming = runtime.lookupFunction(kMovesAiming);
        if (!g_origCamera || !g_origShotLine || !g_origMovesAiming)
            return;
        runtime.replaceFunction(kCameraProcess, &cameraProcess);
        runtime.replaceFunction(kShotLine, &shotLine);
        runtime.replaceFunction(kMovesAiming, &movesAiming);
        if ((g_origMelee = runtime.lookupFunction(kMeleeCheck)))
            runtime.replaceFunction(kMeleeCheck, &meleeCheck);
        if ((g_origDrawCircle = runtime.lookupFunction(kDrawCircle)))
            runtime.replaceFunction(kDrawCircle, &drawCircle);
        if ((g_origSprite = runtime.lookupFunction(kSprite)))
            runtime.replaceFunction(kSprite, &sprite);
        g_origDriverFire = runtime.lookupFunction(kDriverFire);
        g_origWeaponInfo = runtime.lookupFunction(kGetWeaponInfo);
        if (g_origDriverFire && g_origWeaponInfo && runtime.hasFunction(kDriverReturn) &&
            !runtime.hasFunction(kRestoreWindows) && runtime.registerFunction(kRestoreWindows, &restoreWindows))
        {
            runtime.replaceFunction(kDriverFire, &driverFire);
            if ((g_origRotateFrame = runtime.lookupFunction(kRotateFrame)))
                runtime.replaceFunction(kRotateFrame, &rotateFrame);
            if ((g_origBikeFire = runtime.lookupFunction(kBikeFire)))
                runtime.replaceFunction(kBikeFire, &bikeFire);
            if (g_origBikeFire && (g_origAheadTest = runtime.lookupFunction(kAheadTest)))
                runtime.replaceFunction(kAheadTest, &aheadTest);
            if (g_origBikeFire && runtime.hasFunction(kBlendAnim) && (g_origAddAnim = runtime.lookupFunction(kAddAnim)))
                runtime.replaceFunction(kAddAnim, &addAnim);
            if (const char *e = std::getenv("VCS_DRIVER_IK"); e && e[0] == '0')
                g_ikOn = false;
            if (g_ikOn && (g_origPointGunAt = runtime.lookupFunction(kPointGunAt)) &&
                (g_origPointGunInDirection = runtime.lookupFunction(kPointGunInDirection)))
                runtime.replaceFunction(kPointGunAt, &pointGunAt);
            else
                g_ikOn = false;
            runtime.replaceFunction(kGetWeaponInfo, &driverWeaponInfo);
            if (const char *e = std::getenv("VCS_DRIVER_MUZZLE"); e && e[0] == '1' && (g_origTransformPoints = runtime.lookupFunction(kTransformPoints)))
                runtime.replaceFunction(kTransformPoints, &transformPoints);
            if (const char *e = std::getenv("VCS_DRIVER_LEAN"); e && e[0] == '0')
                g_leanOn = false;
            g_leanOn = g_leanOn && g_origGetAssoc && runtime.hasFunction(kBlendAnim) && runtime.hasFunction(kSetCurrentTime) &&
                       (g_leanPc = vcs::memory::freeGuestAddress(runtime)) && runtime.registerFunction(g_leanPc, &leanReturn);
            if (g_leanOn && (g_origSeatAdjust = runtime.lookupFunction(kSeatAdjust)))
                runtime.replaceFunction(kSeatAdjust, &seatAdjust);
        }
        else
            g_origDriverFire = nullptr;
        // aimstate -> ok active=<0|1> driver=<0|1 the driver's reticle> shots=<shots down the camera ray so far>
        // pellets=<shotgun pellets, the same>
        // melee=<melee checks answered "no one"> raise=<gun raises moved sooner by Aim speed>
        // (tools/controls_check.py)
        // leanstate -> ok phase=<0 none|1 getting out|2 held|3 changing side> clip=<id> roof=<0|1> aim=<degrees from the car's
        // axis, + left> t=<the held clip's time, 0..1> gun=<where the gun pointed at the last shot, with VCS_DRIVER_MUZZLE=1>
        ps2control::addCommand("leanstate", [](const std::string &args, ps2control::Reply reply) {
            if (args.compare(0, 4, "fit ") == 0) // leanstate fit <out> <up> <over the roof 0|1>: tuning kLeanFits
            {
                int roof = 1;
                std::sscanf(args.c_str() + 4, "%f %f %d", &g_leanTune.out, &g_leanTune.up, &roof);
                g_leanTune.model = 1;
                g_leanTune.roof = roof != 0;
            }
            else if (!args.empty())
                g_leanTest.store(std::strtof(args.c_str(), nullptr));
            const uint32_t a = g_lean.phase != Lean::None ? findClip(g_lean.ped, g_lean.clip) : 0;
            char text[192];
            std::snprintf(text, sizeof(text), "ok phase=%d clip=%x roof=%d aim=%.1f t=%.3f gun=%.1f pitch=%.1f", static_cast<int>(g_lean.phase),
                          g_lean.clip, g_lean.roof ? 1 : 0, g_lean.rel * 57.29578f,
                          a && clipLength(a) > 0.0f ? rdf(a + 0x28u) / clipLength(a) : -1.0f, g_leanGun.load(), g_leanGunPitch.load());
            reply(text);
        });
        ps2control::addCommand("aimstate", [](const std::string &, ps2control::Reply reply) {
            char text[192];
            std::snprintf(text, sizeof(text), "ok active=%d driver=%d shots=%u pellets=%u melee=%u raise=%u keepaim=%u", g_active.load() ? 1 : 0, driverReticle() ? 1 : 0,
                          g_shots.load(), g_pellets.load(), g_meleeSkips.load(), g_raiseSkips.load(), g_keepAimHits.load());
            reply(text);
        });
    }

    bool gunInHand()
    {
        const uint32_t ped = g_rdram ? rd32(kPlayerPed) : 0;
        if (!ped)
            return false;
        const int8_t slot = static_cast<int8_t>(g_rdram[(ped + kPedSlot) & kRamMask]);
        return slot >= 0 && slot < 10 && isGun(rd32(ped + kPedWeapons + slot * 0x1Cu));
    }

    bool aiming() { return g_active.load(std::memory_order_relaxed); }
    bool driverReticle() { return g_driverReticle.load(std::memory_order_relaxed); }
    void driverWheel(int step)
    {
        if (!g_vehicleWheel || !step)
            return;
        g_wheelVehicle = drivenVehicle(rd32(kPlayerPed));
        g_driverWheel = g_wheelVehicle ? step : 0;
    }

    // The follow camera's first update after free aim starts it afresh behind Vic (a heading of its own, whatever the
    // aim's), and the view showed that for a frame (the user's report: a one-frame snap to another angle). Here, after
    // that update and before the frame's camera is built from it, the whole view is turned back to the aim's heading;
    // the follow camera carries on from there.
    void cameraUpdated(uint32_t cam)
    {
        if (g_handBack <= 0 || !g_rdram || cam != activeCam() || (rd32(cam) & 0xFFFFu) != kCamModeFollowPed)
            return;
        g_handBack = 0;
        if (const uint32_t ped = rd32(kPlayerPed))
            turnFollowCamera(cam, ped, std::remainder(g_handBeta - rdf(cam + kCamBeta), 6.2831855f));
    }

    namespace
    {
        // The game's free aim started by a script (game-internals.md 12c): in a car (a mission's drive-by mode) the game
        // moves the dummy with the car, on foot (the forced free aim: the shooting range) Vic stands still; either way
        // the left stick turns it (FUN_002343E0, in the world update after this pad read), within limits, then it is
        // pulled onto whatever the camera's line to it hits. Here the mouse / right stick turn it instead (the left
        // stick centred), within the same limits (the game's apply only while its stick moves it), placed at the gun's
        // range from Vic as the game keeps it, and the lock-on camera is turned by the same amount first, as on foot.
        // No button: the game aims all the time in this mode, and the fire button shoots (through the circle: the shot
        // line as on foot). The gamepad's R1 fires too; the keyboard / mouse R1 is left to the game (it does nothing
        // here) - our own free aim's R1 + L3 would end the script's.
        Output scripted(uint32_t ped, const Input &in)
        {
            Output out;
            const uint32_t cam = activeCam();
            const bool car = rd32(ped + kPedVehicle) != 0;
            if (g_state != State::Script)
            {
                if (g_state == State::Active)
                    stop("a script's free aim");
                // aim where the camera looks, level
                g_yaw = std::atan2(rdf(cam + 0x14), rdf(cam + 0x10));
                g_pitch = 0.0f;
                g_dummy = rd32(ped + kPedTarget);
                g_state = State::Script;
                g_active = true;
                std::fprintf(stderr, "[aim] the game's free aim (%s, dummy 0x%x)\n",
                             car ? "a car's drive-by" : "forced by a script", g_dummy);
            }
            g_dummy = rd32(ped + kPedTarget);
            // the gamepad's R1 fires (the user's ask: Jive Drive, then the range - the right thumb is on the stick)
            out.camera = out.leftStick = out.padR1Fires = true;

            const float dt = std::clamp(rdf(kTimeStep), 0.05f, 3.4f) / 50.0f;
            float turn = in.turn + in.turnRate * kStickRate * dt;
            if (!car)
            {
                // within 110 deg of Vic's heading (his forward, the matrix's +0x10)
                const float heading = std::atan2(rdf(ped + 0x14), rdf(ped + 0x10));
                const float to = std::clamp(std::remainder(g_yaw + turn - heading, 6.2831855f), -kFootYawLimit, kFootYawLimit);
                turn = std::remainder(heading + to - g_yaw, 6.2831855f);
            }
            static const bool lowerCarPitch = [] {
                const char *e = std::getenv("VCS_CAR_AIM_PITCH");
                return !(e && e[0] == '0');
            }();
            const float carDown = lowerCarPitch ? kCarPitchDown : kCarPitchDownGame;
            const float pitch = std::clamp(g_pitch + in.tilt + in.tiltRate * kStickRate * dt, car ? carDown : kFootPitchDown,
                                           car ? kCarPitchUp : kFootPitchUp);
            const float tilt = pitch - g_pitch;
            g_yaw = std::remainder(g_yaw + turn, 6.2831855f);
            g_pitch = pitch;
            if (rd32(cam) == kCamModeLockOn && (turn != 0.0f || tilt != 0.0f))
            {
                const float beta = std::fmod(rdf(cam + kCamBeta) + turn, 6.2831855f);
                wrf(cam + kCamBeta, beta < 0.0f ? beta + 6.2831855f : beta);
                wrf(cam + kCamAlpha, rdf(cam + kCamAlpha) + tilt);
            }
            const float range = weaponRange(ped), cp = std::cos(g_pitch);
            const float at[3] = {rdf(ped + kPedPos) + range * cp * std::cos(g_yaw),
                                 rdf(ped + kPedPos + 4) + range * cp * std::sin(g_yaw),
                                 rdf(ped + kPedPos + 8) + (car ? 0.0f : kPivotHeight) + range * std::sin(g_pitch)};
            wrVec(g_dummy + kPedPos, at);
            wrVec(ped + kPedAimPoint, at);
            return out;
        }

        // A gun on a vehicle (game-internals.md 12c: Farewell To Arms puts Vic in its helicopter's door with an M249): the
        // camera (mode 45, FUN_00297cb8) is the aim, its circle in the middle, and the left stick turns it - its heading
        // (+0x7C) is the turn from the side Vic faces, signed, kept within the attachment's limit (70 deg there), its
        // pitch within the script's. Here the mouse / right stick turn it instead (the left stick centred), the gamepad's
        // R1 fires, as in a script's free aim; the camera's update keeps both in its limits.
        Output mounted(uint32_t ped, const Input &in)
        {
            Output out;
            if (g_state != State::Mounted)
            {
                if (g_state == State::Active)
                    stop("a gun on a vehicle");
                g_state = State::Mounted;
                g_active = true;
                std::fprintf(stderr, "[aim] a gun on a vehicle (attached to 0x%x)\n", rd32(ped + kPedAttachedTo));
            }
            out.camera = out.leftStick = out.padR1Fires = true;
            const uint32_t cam = activeCam();
            const float dt = std::clamp(rdf(kTimeStep), 0.05f, 3.4f) / 50.0f;
            const float turn = in.turn + in.turnRate * kStickRate * dt;
            const float tilt = in.tilt + in.tiltRate * kStickRate * dt;
            // signed: wrapped into 0..2 pi a turn right of the middle became the limit on the left (the user's report)
            wrf(cam + kCamBeta, std::remainder(rdf(cam + kCamBeta) + turn, 6.2831855f));
            wrf(cam + kCamAlpha, rdf(cam + kCamAlpha) + tilt);
            return out;
        }
    }

    Output updateInner(const Input &in);

    bool logOn()
    {
        static const bool log = [] {
            const char *e = std::getenv("VCS_AIM_LOG");
            return e && e[0] == '1';
        }();
        return log;
    }

    // VCS_AIM_LOG=1: one line a pad read while a button is held or free aim runs (state, the ped's state / +0x35C /
    // target kind, the clip, the buttons sent) - for timing the entry and the first shot (game-internals.md 12c)
    void logFrame(const Input &in, const Output &out)
    {
        if (logOn() && g_rdram && (in.want || in.fire || in.target || g_state != State::Idle))
        {
            const uint32_t ped = rd32(kPlayerPed);
            const uint32_t target = ped ? rd32(ped + kPedTarget) : 0;
            int clip = -1;
            if (ped)
            {
                const int8_t slot = static_cast<int8_t>(g_rdram[(ped + kPedSlot) & kRamMask]);
                if (slot >= 0 && slot < 10)
                    clip = static_cast<int>(rd32(ped + kPedWeapons + slot * 0x1Cu + 8u));
            }
            std::fprintf(stderr, "[aim-log] t=%u fire=%d clip=%d want=%d state=%d wait=%.1f ped=0x%02x 35c=%02x tgt=%u bit51=%d r1=%d l3=%d own=%d\n",
                         rd32(0x004CD104u), in.fire ? 1 : 0, clip, in.want ? 1 : 0, static_cast<int>(g_state), g_wait,
                         ped ? rd32(ped + kPedState) : 0u, ped ? rd32(ped + 0x35Cu) & 0xFFu : 0u,
                         target ? (rd32(target + kEntityFlags) & 0xEu) : 0u, ped && freeAimBit(ped) ? 1 : 0, out.r1 ? 1 : 0,
                         out.l3 ? 1 : 0, out.own ? 1 : 0);
            if (ped) // the free-aim entry's conditions (FUN_00235D30 before its FUN_002394D8 call, game-internals.md 12c)
                std::fprintf(stderr, "[aim-log] entry cc8=%02x slot=%02x move=%u ccc=%02x 1c8=%08x 1d0=%08x e8=%08x\n",
                             g_rdram[(ped + 0xCC8u) & kRamMask], g_rdram[(ped + kPedSlot) & kRamMask], rd32(ped + 0x8D4u),
                             g_rdram[(ped + 0xCCCu) & kRamMask], rd32(ped + 0x1C8u), rd32(ped + 0x1D0u), rd32(ped + 0xECu));
            if (ped && rd32(ped + 0x50u)) // his animations: id time / length (the hierarchy's +0x20) blend (+0x1C?) flags (+8)
            {
                char line[512];
                int n = std::snprintf(line, sizeof(line), "[aim-log] anims");
                for (uint32_t a = rd32(rd32(rd32(ped + 0x50u) + 0x18u)), i = 0; a && i < 12 && n < 440; a = rd32(a), ++i)
                    n += std::snprintf(line + n, sizeof(line) - n, " %d:%.2f/%.2f b%.2f d%.2f f%x", static_cast<int16_t>(rd32(a + 0x30u)),
                                       rdf(a + 0x28u), rd32(a + 0x20u) ? rdf(rd32(a + 0x20u) + 0x20u) : -1.0f, rdf(a + 0x1Cu),
                                       rdf(a + 0x24u), rd32(a + 0x8u) & 0xFFFFu);
                std::fprintf(stderr, "%s\n", line);
            }
            if (ped) // the camera (TheCamera's matrix: +0x10 forward, +0x30 position) from Vic, his heading (+0x10)
            {
                const float dx = rdf(kTheCamera + 0x30) - rdf(ped + kPedPos), dy = rdf(kTheCamera + 0x34) - rdf(ped + kPedPos + 4);
                std::fprintf(stderr, "[aim-log] cam mode=%u blend=%u dist=%.2f h=%.2f look=%.1f,%.1f vic=%.1f aim=%.1f\n",
                             rd32(activeCam()) & 0xFFFFu, g_rdram[kTransition], std::hypot(dx, dy),
                             rdf(kTheCamera + 0x38) - rdf(ped + kPedPos + 8),
                             std::atan2(rdf(kTheCamera + 0x14), rdf(kTheCamera + 0x10)) * 57.29578f,
                             std::asin(std::clamp(rdf(kTheCamera + 0x18), -1.0f, 1.0f)) * 57.29578f,
                             std::atan2(rdf(ped + 0x14), rdf(ped + 0x10)) * 57.29578f, g_yaw * 57.29578f);
            }
        }
    }

    Output update(const Input &in)
    {
        const Output out = updateInner(in);
        logFrame(in, out);
        return out;
    }

    bool manualDriveByVehicle() { return g_rdram && driverCar(rd32(kPlayerPed)) != 0; }

    Output updateInner(const Input &in)
    {
        Output out;
        const uint32_t ped = g_rdram && g_origMovesAiming && g_origCamera && g_origShotLine ? rd32(kPlayerPed) : 0;
        const uint32_t car = g_origDriverFire && in.driverWant ? driverCar(ped) : 0;
        const uint32_t camMode = car ? rd32(activeCam()) & 0xFFFFu : 0;
        const uint32_t driver = (camMode == 18 || camMode == 22 /* the jet ski's (a boat's) follow camera */) && rd32(activeCam() + 0x74) == 3 && rd32(kTheCamera + 0x7E0) == 0 ? car : 0;
        g_driver = driver;
        if (!driver)
            g_sideCar = 0; // the next aim starts on the side it looks to
        if (g_lean.phase != Lean::None && (!ped || drivenVehicle(ped) != g_lean.car))
            leanDrop();
        g_driverReticle.store(driver && driverGun(ped), std::memory_order_relaxed);
        if (driver)
        {
            stop("driving");
            out.driver = true;
            return out;
        }
        const float frames = ps2Frames();
        if (g_handBack > 0.0f)
            g_handBack = std::max(0.0f, g_handBack - frames); // the camera hasn't come back to the follow camera in time: leave it
        if (in.on && scriptFreeAim(ped))
            return scripted(ped, in);
        if (in.on && mountedGun(ped))
            return mounted(ped, in);
        if (g_state == State::Script || g_state == State::Mounted)
        {
            std::fprintf(stderr, g_state == State::Script ? "[aim] the game's free aim off\n" : "[aim] the gun on a vehicle off\n");
            g_state = State::Idle;
            g_active = false;
        }
        if (!ped || !in.want || !onFoot(ped))
        {
            stop(!in.want ? "released" : "not on foot");
            return out;
        }
        if (!gunInHand())
        {
            // fists or melee from the start: the PS2's R1 (lock-on). The gun gone during a free aim (it ran dry and
            // the game put the fists in his hand, or the player changed weapon): R1 stays up until the button is let
            // go - no lock-on on whoever is near, and no free aim flicking on and off (the user's report)
            if (g_state == State::Idle)
                return out;
            stop("no gun in hand");
            g_state = State::Held;
            out.own = true;
            return out;
        }
        out.own = true;
        const uint32_t cam = activeCam();
        switch (g_state)
        {
        case State::Released:
            if ((g_wait -= frames) <= 0.0f)
                g_state = State::Idle; // R1 up until now; the next report enters again
            return out;
        case State::Held: // a gun in hand again, the button still held: free aim again
        case State::Idle:
        {
            aimAlongCamera(cam);
            g_state = State::Entering;
            g_wait = 0.0f;
            g_quickBlend = 30.0f; // until a few frames after the free-aim lock is there
            g_blendMs = kBlendInMs;
            g_handBack = 0.0f;
            // The camera is the game's until its free aim is there: the mouse keeps turning it meanwhile. Sprinting the
            // game never enters free aim, and taking the camera from the first R1 froze it for each try (20 frames,
            // then 8 turning: the user's "incredibly choppy" turn with the right button held while running).
            out.r1 = out.l3 = true;
            return out;
        }
        case State::Entering:
        {
            const uint32_t target = rd32(ped + kPedTarget);
            if (!(isObject(target) && freeAimBit(ped)))
            {
                // not yet (Vic may still be busy: firing, reloading, changing weapon; sprinting he never gets there).
                // The game took R1 without L3 and locked on to a ped, or ~20 frames went by: let go a few frames, then
                // try again. The camera turns as without the button meanwhile; the aim starts where it then looks.
                aimAlongCamera(cam);
                // In a jump (ped state 0x2B) or a sprint (move state +0x8D4 = 5) the game takes no aim, R1 or not: the
                // try waits for its end instead of letting go for 8 frames and missing it (the aim then came up to 0.3 s
                // late). The jump and its landing play whole: the aim comes the frame they end.
                const bool busy = rd32(ped + kPedState) == kPedStateJump || rd32(ped + kPedMoveState) == kMoveSprint;
                out.r1 = !target && (busy || (g_wait += frames) < 20.0f);
                // L3 held with R1 for the whole try, not only its first frame: the game enters free aim on a frame both
                // are held (FUN_00235D30), and refuses while Vic is in the air or landing - a jump took the try's one L3
                // frame, and the aim only came with the next try, ~1 s after landing (the player's report, 2026-11-18).
                // Held, not pulsed: a new L3 press is the game's own toggle elsewhere.
                out.l3 = out.r1;
                if (!out.r1)
                {
                    g_state = State::Released;
                    g_wait = kRetryFrames;
                }
                return out;
            }
            g_dummy = target;
            g_state = State::Active;
            g_active = true;
            std::fprintf(stderr, "[aim] free aim on (dummy 0x%x, %d frame(s) after R1 + L3)\n", target,
                         static_cast<int>(std::ceil(g_wait)) + 1);
            break;
        }
        case State::Active:
            if (rd32(ped + kPedTarget) != g_dummy)
            {
                stop("lock lost");
                g_state = State::Released;
                g_wait = kRetryFrames;
                return out;
            }
            break;
        }
        out.camera = true;

        // turn the aim, and the camera by the same amount before its update (as the mouse turns the follow camera:
        // the camera then has nothing left to catch up, game-internals.md 12c)
        const float dt = std::clamp(rdf(kTimeStep), 0.05f, 3.4f) / 50.0f;
        const float turn = in.turn + in.turnRate * kStickRate * dt;
        const float pitch = std::clamp(g_pitch + in.tilt + in.tiltRate * kStickRate * dt, -kPitchLimit, kPitchLimit);
        const float tilt = pitch - g_pitch;
        g_yaw = std::remainder(g_yaw + turn, 6.2831855f);
        g_pitch = pitch;
        if (rd32(cam) == kCamModeLockOn && (turn != 0.0f || tilt != 0.0f))
        {
            const float beta = std::fmod(rdf(cam + kCamBeta) + turn, 6.2831855f);
            wrf(cam + kCamBeta, beta < 0.0f ? beta + 6.2831855f : beta);
            wrf(cam + kCamAlpha, rdf(cam + kCamAlpha) + tilt);
        }
        dummyPlace(ped);
        out.r1 = true;
        return out;
    }
}
