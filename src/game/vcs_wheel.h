// [Minty1804 fork] The weapon / radio wheel (the player's wish, 2026-12-07: "a weapon and radio wheel like GTA V's";
// the idea of LSDCXX's Weapon Wheel for PC Vice City, a closed .asi - nothing taken from it but the idea). Hold its key
// (Keyboard > Shortcuts > Weapon / radio wheel, none by default): on foot the player's ten weapon slots around a
// ring, in a vehicle the radio's stations and Radio Off. The mouse points at one; letting the key go takes it - a
// weapon by the game's SET_CURRENT_CHAR_WEAPON (vcs_trainer.h selectWeapon), a station by the game's own L1 after
// the vehicle's station is put one before it (the mouse wheel's radio step back, vcs_input.cpp). While it is open the
// mouse does not turn the camera and the game runs at a quarter speed (CTimer::ms_fTimeScale, `0x4CD168`; Keyboard >
// Shortcuts > Wheel slows the game). Drawn by the host's UI (ImGui) over the picture. docs/game-internals.md 12k.
#pragma once

#include <cstdint>

class PS2Runtime;

namespace vcs::wheel
{
    void registerSettings();
    void install(PS2Runtime &runtime); // the control channel's "wheel" command (tests)

    // Host frame, after the menus: the key, and the wheel drawn while it is open. menus: a menu is up (no wheel).
    void onHostFrame(bool menus);

    // Game thread, at the pad read (vcs_input.cpp), before the mouse turns the camera: the wheel opens / closes here.
    // controllable: the player has control (in game, not paused, no cutscene); driving: in a vehicle as its driver.
    void gameFrame(uint8_t *rdram, bool controllable, bool driving);
    // the mouse's motion this frame: true while the wheel is open (it is the wheel's, not the camera's)
    bool takeMouse(float dx, float dy);
    // a station picked when the wheel closed (0..8, 9 off), or -1: vcs_input.cpp tunes it on this game frame
    int takeRadioPick();
    bool open();
}
