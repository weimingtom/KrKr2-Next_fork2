/**
 * @file OnScreenKeyboard.h
 * @brief ASCII on-screen keyboard for SetImeMode / TVPShowIME (SDL/GLES).
 *
 * Designed for gptokeyb mouse simulation on handhelds: non-blocking overlay,
 * pointer hit-testing injects OnKeyPress into the target window.
 */
#pragma once

#include <cstdint>

class tTJSNI_Window;

void TVPShowOnScreenKeyboard(tTJSNI_Window *target);
void TVPHideOnScreenKeyboard();
bool TVPIsOnScreenKeyboardActive();

/** Pointer event types for hit-testing. */
enum TVPOskPointerType {
    kTVPOskPointerDown = 0,
    kTVPOskPointerUp = 1,
    kTVPOskPointerMove = 2,
};

/**
 * @return true if the event was consumed by the keyboard (do not forward).
 */
bool TVPOnScreenKeyboardHandlePointer(TVPOskPointerType type, double x,
                                      double y, int32_t button);

/** Composite keyboard onto the current GLES framebuffer (call before swap). */
void TVPOnScreenKeyboardRender();
