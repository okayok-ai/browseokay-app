// Copyright 2026 Okayok AI

#include "chrome/browser/browseokay/ui/space_overlay_hooks.h"

namespace browseokay {
namespace {

AttachSpaceOverlayFn g_attach_fn = nullptr;

}  // namespace

void SetAttachSpaceOverlayFn(AttachSpaceOverlayFn fn) {
  g_attach_fn = fn;
}

void RequestAttachSpaceOverlay(BrowserWindowInterface* browser) {
  if (g_attach_fn && browser) {
    g_attach_fn(browser);
  }
}

}  // namespace browseokay
