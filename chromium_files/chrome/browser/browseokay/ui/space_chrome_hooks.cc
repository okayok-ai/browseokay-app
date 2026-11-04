// Copyright 2026 Okayok AI

#include "chrome/browser/browseokay/ui/space_chrome_hooks.h"

namespace browseokay {
namespace {

SpaceConfirmFn g_confirm_fn = nullptr;

}  // namespace

void SetSpaceConfirmFn(SpaceConfirmFn fn) {
  g_confirm_fn = fn;
}

bool AskSpaceConfirm(BrowserWindowInterface* browser,
                     std::u16string_view title,
                     std::u16string_view message,
                     std::u16string_view accept_label,
                     std::u16string_view cancel_label) {
  if (!g_confirm_fn) {
    return false;
  }
  return g_confirm_fn(browser, title, message, accept_label, cancel_label);
}

}  // namespace browseokay
