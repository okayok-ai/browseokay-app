// Copyright 2026 Okayok AI

#include "chrome/browser/browseokay/ui/space_window_mac.h"

#import <Cocoa/Cocoa.h>

#include <cstdint>
#include <map>
#include <utility>

#include "base/no_destructor.h"
#include "ui/gfx/mac/coordinate_conversion.h"

namespace browseokay {
namespace {

NSWindow* ToNSWindow(gfx::NativeWindow win) {
  return win ? win.GetNativeNSWindow() : nil;
}

std::map<uintptr_t, base::RepeatingClosure>& LockedWindows() {
  static base::NoDestructor<std::map<uintptr_t, base::RepeatingClosure>> map;
  return *map;
}

CFTypeRef g_key_monitor_ref = nullptr;

uintptr_t WindowKey(NSWindow* win) {
  return reinterpret_cast<uintptr_t>((__bridge void*)win);
}

void EnsureKeyMonitorInstalled() {
  if (g_key_monitor_ref != nullptr) {
    return;
  }
  id monitor = [NSEvent
      addLocalMonitorForEventsMatchingMask:(NSEventMaskKeyDown |
                                            NSEventMaskKeyUp)
                                   handler:^NSEvent*(NSEvent* event) {
    NSWindow* win = [event window];
    if (!win) {
      return event;
    }
    auto& map = LockedWindows();
    auto it = map.find(WindowKey(win));
    if (it == map.end()) {
      return event;
    }
    const NSEventModifierFlags mods =
        [event modifierFlags] & NSEventModifierFlagDeviceIndependentFlagsMask;
    NSString* chars = [[event charactersIgnoringModifiers] lowercaseString];
    const bool has_cmd = (mods & NSEventModifierFlagCommand) != 0;
    const bool has_opt = (mods & NSEventModifierFlagOption) != 0;
    const bool has_ctrl = (mods & NSEventModifierFlagControl) != 0;
    const bool has_shift = (mods & NSEventModifierFlagShift) != 0;
    // Allow essential macOS app/window shortcuts: Cmd+Q, Cmd+W, Cmd+H, Cmd+M.
    if (has_cmd && !has_ctrl && !has_opt && !has_shift &&
        ([chars isEqualToString:@"q"] || [chars isEqualToString:@"w"] ||
         [chars isEqualToString:@"h"] || [chars isEqualToString:@"m"])) {
      return event;
    }
    // Allow Cmd+Shift+S (Spaces manager toggle, keyCode 1 = kVK_ANSI_S).
    if (has_cmd && has_shift && !has_ctrl && !has_opt &&
        ([event keyCode] == 1 || [chars isEqualToString:@"s"])) {
      return event;
    }
    // Allow Option+Tab / Option+Shift+Tab (switch between Spaces).
    if (has_opt && !has_cmd && !has_ctrl && [event keyCode] == 48) {
      return event;
    }
    // Allow Option+1..9 (direct Space jump, ANSI 1..9 & keypad 1..9).
    if (has_opt && !has_cmd && !has_ctrl && !has_shift) {
      const unsigned short kc = [event keyCode];
      if (kc == 18 || kc == 19 || kc == 20 || kc == 21 || kc == 23 ||
          kc == 22 || kc == 26 || kc == 28 || kc == 25 || kc == 83 ||
          kc == 84 || kc == 85 || kc == 86 || kc == 87 || kc == 88 ||
          kc == 89 || kc == 91 || kc == 92) {
        return event;
      }
    }
    if ([event type] == NSEventTypeKeyDown && ![event isARepeat] &&
        it->second) {
      it->second.Run();
    }
    return nil;
  }];
  if (monitor != nil) {
    g_key_monitor_ref = CFBridgingRetain(monitor);
  }
}

void RemoveKeyMonitorIfIdle() {
  if (LockedWindows().empty() && g_key_monitor_ref != nullptr) {
    id monitor = CFBridgingRelease(g_key_monitor_ref);
    g_key_monitor_ref = nullptr;
    [NSEvent removeMonitor:monitor];
  }
}

}  // namespace

void PrepareSpaceWindowBehind(gfx::NativeWindow target,
                              gfx::NativeWindow front,
                              const gfx::Rect& stage_bounds) {
  NSWindow* target_ns = ToNSWindow(target);
  if (!target_ns) {
    return;
  }
  NSWindow* front_ns = ToNSWindow(front);
  if (front_ns && target_ns == front_ns) {
    return;
  }
  if ([target_ns isMiniaturized]) {
    [target_ns deminiaturize:nil];
  }
  const bool target_fullscreen =
      ([target_ns styleMask] & NSWindowStyleMaskFullScreen) != 0;
  const bool front_fullscreen =
      front_ns && (([front_ns styleMask] & NSWindowStyleMaskFullScreen) != 0);
  if (!target_fullscreen) {
    if (!stage_bounds.IsEmpty()) {
      [target_ns setFrame:gfx::ScreenRectToNSRect(stage_bounds) display:YES];
    } else if (front_ns && !front_fullscreen) {
      [target_ns setFrame:[front_ns frame] display:YES];
    }
  }
  [target_ns setExcludedFromWindowsMenu:NO];
  [target_ns setIgnoresMouseEvents:NO];
  [target_ns setAlphaValue:1.0];
  if (front_ns) {
    [target_ns orderWindow:NSWindowBelow relativeTo:[front_ns windowNumber]];
  } else {
    [target_ns orderFront:nil];
  }
}

void PromoteSpaceWindowAtomic(gfx::NativeWindow target,
                              gfx::NativeWindow old_front) {
  NSWindow* target_ns = ToNSWindow(target);
  NSWindow* old_ns = ToNSWindow(old_front);
  if (target_ns) {
    if ([target_ns isMiniaturized]) {
      [target_ns deminiaturize:nil];
    }
    const bool target_fullscreen =
        ([target_ns styleMask] & NSWindowStyleMaskFullScreen) != 0;
    const bool old_fullscreen =
        old_ns && (([old_ns styleMask] & NSWindowStyleMaskFullScreen) != 0);
    if (old_ns && old_ns != target_ns && !target_fullscreen &&
        !old_fullscreen) {
      [target_ns setFrame:[old_ns frame] display:NO];
    }
    [target_ns setExcludedFromWindowsMenu:NO];
    [target_ns setIgnoresMouseEvents:NO];
    [target_ns setAlphaValue:1.0];
    [target_ns makeKeyAndOrderFront:nil];
  }
  if (old_ns && old_ns != target_ns) {
    const bool old_fullscreen =
        ([old_ns styleMask] & NSWindowStyleMaskFullScreen) != 0;
    if (!old_fullscreen) {
      [old_ns setAlphaValue:0.0];
      [old_ns setIgnoresMouseEvents:YES];
      [old_ns setExcludedFromWindowsMenu:YES];
      if (target_ns) {
        [old_ns orderWindow:NSWindowBelow relativeTo:[target_ns windowNumber]];
      }
    }
  }
}

void RestoreParkedSpaceWindow(gfx::NativeWindow window,
                              const gfx::Rect& stage_bounds) {
  NSWindow* ns = ToNSWindow(window);
  if (!ns) {
    return;
  }
  if ([ns isMiniaturized]) {
    [ns deminiaturize:nil];
  }
  if (!stage_bounds.IsEmpty() &&
      (([ns styleMask] & NSWindowStyleMaskFullScreen) == 0)) {
    [ns setFrame:gfx::ScreenRectToNSRect(stage_bounds) display:YES];
  }
  [ns setExcludedFromWindowsMenu:NO];
  [ns setIgnoresMouseEvents:NO];
  [ns setAlphaValue:1.0];
  [ns makeKeyAndOrderFront:nil];
}

void ParkSpaceWindow(gfx::NativeWindow window) {
  NSWindow* ns = ToNSWindow(window);
  if (!ns) {
    return;
  }
  if (([ns styleMask] & NSWindowStyleMaskFullScreen) != 0) {
    return;
  }
  [ns setAlphaValue:0.0];
  [ns setIgnoresMouseEvents:YES];
  [ns setExcludedFromWindowsMenu:YES];
}

bool IsSpaceWindowActiveOnStage(gfx::NativeWindow window) {
  NSWindow* ns = ToNSWindow(window);
  if (!ns) {
    return false;
  }
  return [ns isVisible] && [ns alphaValue] > 0.05;
}

void SetAgentKeyboardLockForWindow(gfx::NativeWindow window,
                                   bool locked,
                                   base::RepeatingClosure on_blocked_key) {
  NSWindow* ns = ToNSWindow(window);
  if (!ns) {
    return;
  }
  const uintptr_t key = WindowKey(ns);
  if (locked) {
    LockedWindows()[key] = std::move(on_blocked_key);
    EnsureKeyMonitorInstalled();
  } else {
    LockedWindows().erase(key);
    RemoveKeyMonitorIfIdle();
  }
}

}  // namespace browseokay
