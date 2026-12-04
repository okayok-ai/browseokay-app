// Copyright 2026 Okayok AI

#include "chrome/browser/browseokay/ui/space_window_mac.h"

#import <Cocoa/Cocoa.h>

#include "ui/gfx/mac/coordinate_conversion.h"

namespace browseokay {
namespace {

NSWindow* ToNSWindow(gfx::NativeWindow win) {
  return win ? win.GetNativeNSWindow() : nil;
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
  if (!stage_bounds.IsEmpty()) {
    [target_ns setFrame:gfx::ScreenRectToNSRect(stage_bounds) display:YES];
  } else if (front_ns) {
    [target_ns setFrame:[front_ns frame] display:YES];
  }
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
    if (old_ns && old_ns != target_ns) {
      [target_ns setFrame:[old_ns frame] display:NO];
    }
    [target_ns setIgnoresMouseEvents:NO];
    [target_ns setAlphaValue:1.0];
    [target_ns makeKeyAndOrderFront:nil];
  }
  if (old_ns && old_ns != target_ns) {
    [old_ns setAlphaValue:0.0];
    [old_ns setIgnoresMouseEvents:YES];
    if (target_ns) {
      [old_ns orderWindow:NSWindowBelow relativeTo:[target_ns windowNumber]];
    }
  }
}

void RestoreParkedSpaceWindow(gfx::NativeWindow window,
                              const gfx::Rect& stage_bounds) {
  NSWindow* ns = ToNSWindow(window);
  if (!ns) {
    return;
  }
  if (!stage_bounds.IsEmpty()) {
    [ns setFrame:gfx::ScreenRectToNSRect(stage_bounds) display:YES];
  }
  [ns setIgnoresMouseEvents:NO];
  [ns setAlphaValue:1.0];
  [ns makeKeyAndOrderFront:nil];
}

void ParkSpaceWindow(gfx::NativeWindow window) {
  NSWindow* ns = ToNSWindow(window);
  if (!ns) {
    return;
  }
  [ns setAlphaValue:0.0];
  [ns setIgnoresMouseEvents:YES];
}

bool IsSpaceWindowActiveOnStage(gfx::NativeWindow window) {
  NSWindow* ns = ToNSWindow(window);
  if (!ns) {
    return false;
  }
  return [ns isVisible] && [ns alphaValue] > 0.05;
}

}  // namespace browseokay
