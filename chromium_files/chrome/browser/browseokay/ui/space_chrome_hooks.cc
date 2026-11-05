// Copyright 2026 Okayok AI

#include "chrome/browser/browseokay/ui/space_chrome_hooks.h"

#include <string>

#include "base/no_destructor.h"

namespace browseokay {
namespace {

SpaceConfirmFn g_confirm_fn = nullptr;
BrowseokayLaunchFn g_launch_fn = nullptr;

// Process-wide launch tag from a browseokay:// URL handled before a window
// existed. base::NoDestructor because a global std::string is an exit-time
// destructor (build uses -Wexit-time-destructors).
std::string& PendingLaunch() {
  static base::NoDestructor<std::string> pending_launch;
  return *pending_launch;
}

void DispatchLaunch(BrowserWindowInterface* browser, std::string_view tag) {
  if (browser && g_launch_fn && !tag.empty() && tag != "settings" &&
      tag != "newtab") {
    g_launch_fn(browser, tag);
  }
}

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

void SetBrowseokayLaunchFn(BrowseokayLaunchFn fn) {
  g_launch_fn = fn;
}

void NoteBrowseokayLaunch(BrowserWindowInterface* browser,
                          std::string_view tag) {
  if (tag.empty() || tag == "settings" || tag == "newtab") {
    return;
  }
  if (browser && g_launch_fn) {
    DispatchLaunch(browser, tag);
    return;
  }
  PendingLaunch() = std::string(tag);
}

void ConsumePendingBrowseokayLaunch(BrowserWindowInterface* browser) {
  if (PendingLaunch().empty()) {
    return;
  }
  std::string tag = std::move(PendingLaunch());
  PendingLaunch().clear();
  DispatchLaunch(browser, tag);
}

}  // namespace browseokay
