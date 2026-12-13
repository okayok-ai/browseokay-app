// Copyright 2026 Okayok AI
// Native macOS helpers for Space stage transitions and Agent keyboard lock.

#ifndef CHROME_BROWSER_BROWSEOKAY_UI_SPACE_WINDOW_MAC_H_
#define CHROME_BROWSER_BROWSEOKAY_UI_SPACE_WINDOW_MAC_H_

#include "base/functional/callback.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/gfx/native_ui_types.h"

namespace browseokay {

// Positions |target| at |stage_bounds| and places it directly behind |front|
// (NSWindowBelow) so CoreAnimation/Viz composites fresh Retina frames while the
// zoom animation plays.
void OrderSpaceWindowBehind(gfx::NativeWindow target,
                            gfx::NativeWindow front,
                            const gfx::Rect& stage_bounds);

// Blocks human keyboard & IME input on |window| while an Agent is driving,
// allowing only essential macOS app/window shortcuts (Cmd+Q/W/H/M, Option+S).
// Invokes |on_blocked_key| on keyDown so the overlay can show the takeover hint.
// Optional |allow_key_fn| returns true to allow normal keystrokes (e.g. when
// focus is inside the un-occluded Global Agent Panel).
void SetAgentKeyboardLockForWindow(gfx::NativeWindow window,
                                   bool locked,
                                   base::RepeatingClosure on_blocked_key,
                                   base::RepeatingCallback<bool()> allow_key_fn =
                                       {});

}  // namespace browseokay

#endif  // CHROME_BROWSER_BROWSEOKAY_UI_SPACE_WINDOW_MAC_H_
