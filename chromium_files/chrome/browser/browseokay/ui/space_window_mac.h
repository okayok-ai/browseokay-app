// Copyright 2026 Okayok AI
// Native macOS window-level Space stage transitions: keeps background Space
// windows resident without orderOut: surface eviction, pre-warms the target
// Space directly behind the active window during the zoom animation, and
// promotes it atomically on landing for zero-flash Space switching.

#ifndef CHROME_BROWSER_BROWSEOKAY_UI_SPACE_WINDOW_MAC_H_
#define CHROME_BROWSER_BROWSEOKAY_UI_SPACE_WINDOW_MAC_H_

#include "base/functional/callback.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/gfx/native_ui_types.h"

namespace browseokay {

// Positions |target| at |stage_bounds|, restores alpha=1 and mouse events, and
// places it directly behind |front| (NSWindowBelow) so CoreAnimation/Viz
// composites fresh Retina frames while the zoom animation plays.
void PrepareSpaceWindowBehind(gfx::NativeWindow target,
                              gfx::NativeWindow front,
                              const gfx::Rect& stage_bounds);

// Atomically promotes |target| to key & frontmost, then parks |old_front|
// invisible (alpha=0, ignoresMouseEvents=YES) without orderOut: eviction.
void PromoteSpaceWindowAtomic(gfx::NativeWindow target,
                              gfx::NativeWindow old_front);

// Restores a parked window to visible & interactive (e.g. fallback on close).
void RestoreParkedSpaceWindow(gfx::NativeWindow window,
                              const gfx::Rect& stage_bounds);

// Parks a window invisibly without destroying its backing surface.
void ParkSpaceWindow(gfx::NativeWindow window);

// True if the window is currently both visible and non-parked (alpha > 0.05).
bool IsSpaceWindowActiveOnStage(gfx::NativeWindow window);

// Blocks human keyboard & IME input on |window| while an Agent is driving,
// allowing only essential macOS app/window shortcuts (Cmd+Q/W/H/M, Option+S).
// Invokes |on_blocked_key| on keyDown so the overlay can show the takeover hint.
void SetAgentKeyboardLockForWindow(gfx::NativeWindow window,
                                   bool locked,
                                   base::RepeatingClosure on_blocked_key);

}  // namespace browseokay

#endif  // CHROME_BROWSER_BROWSEOKAY_UI_SPACE_WINDOW_MAC_H_
