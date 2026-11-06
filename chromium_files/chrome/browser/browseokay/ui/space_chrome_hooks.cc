// Copyright 2026 Okayok AI

#include "chrome/browser/browseokay/ui/space_chrome_hooks.h"

#include <string>
#include <string_view>

#include "base/memory/raw_ptr.h"
#include "base/no_destructor.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "cc/paint/paint_flags.h"
#include "cc/paint/paint_shader.h"
#include "third_party/skia/include/core/SkColor.h"
#include "third_party/skia/include/core/SkPoint.h"
#include "third_party/skia/include/core/SkTileMode.h"
#include "ui/base/base_window.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/geometry/point_f.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/views/background.h"
#include "ui/views/view.h"
#include "ui/views/view_class_properties.h"
#include "ui/views/widget/widget.h"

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

// --- ego agent-control chrome wash -----------------------------------------
// Sampled from the ego 0.6.2.7 agent-window capture: light blue at the top of
// the tab strip fading to near-white at the bottom of the toolbar, with a white
// dot matrix printed on top.
constexpr SkColor kChromeWashTop = SkColorSetRGB(0xC9, 0xDC, 0xF6);
constexpr SkColor kChromeWashBottom = SkColorSetRGB(0xEE, 0xF5, 0xFE);
constexpr SkColor kChromeDot = SkColorSetARGB(0x55, 0xFF, 0xFF, 0xFF);
constexpr float kChromeDotSpacing = 7.f;
constexpr float kChromeDotRadius = 1.f;

void PaintAgentChromeWash(gfx::Canvas* canvas, const gfx::Rect& bounds) {
  if (bounds.IsEmpty()) {
    return;
  }
  const SkPoint points[2] = {SkPoint::Make(0.f, 0.f),
                             SkPoint::Make(0.f, bounds.height())};
  const SkColor4f colors[2] = {SkColor4f::FromColor(kChromeWashTop),
                               SkColor4f::FromColor(kChromeWashBottom)};
  cc::PaintFlags gradient;
  gradient.setAntiAlias(true);
  gradient.setStyle(cc::PaintFlags::kFill_Style);
  gradient.setShader(cc::PaintShader::MakeLinearGradient(
      points, colors, /*pos=*/nullptr, 2, SkTileMode::kClamp));
  canvas->DrawRect(bounds, gradient);

  cc::PaintFlags dot;
  dot.setAntiAlias(true);
  dot.setStyle(cc::PaintFlags::kFill_Style);
  dot.setColor(kChromeDot);
  for (float y = kChromeDotSpacing / 2.f; y < bounds.height();
       y += kChromeDotSpacing) {
    for (float x = kChromeDotSpacing / 2.f; x < bounds.width();
         x += kChromeDotSpacing) {
      canvas->DrawCircle(gfx::PointF(x, y), kChromeDotRadius, dot);
    }
  }
}

class AgentChromeBackground : public views::Background {
 public:
  AgentChromeBackground() { set_color(kChromeWashTop); }

  void Paint(gfx::Canvas* canvas, views::View* view) const override {
    PaintAgentChromeWash(canvas, view->GetLocalBounds());
  }
};

// Paint-only wash for the toolbar: adding it as the first child keeps it below
// the location bar/buttons, and removing it restores the toolbar's own
// CustomCornersBackground instead of overwriting it.
class AgentChromeOverlayView : public views::View {
  METADATA_HEADER(AgentChromeOverlayView, views::View)

 public:
  AgentChromeOverlayView() { SetCanProcessEventsWithinSubtree(false); }

  void OnPaint(gfx::Canvas* canvas) override {
    PaintAgentChromeWash(canvas, GetLocalBounds());
  }
};

BEGIN_METADATA(AgentChromeOverlayView)
END_METADATA

views::View* FindByClassName(views::View* root,
                             std::string_view class_name,
                             int depth) {
  if (!root || depth > 16) {
    return nullptr;
  }
  if (class_name == root->GetClassName()) {
    return root;
  }
  for (views::View* child : root->children()) {
    if (views::View* hit = FindByClassName(child, class_name, depth + 1)) {
      return hit;
    }
  }
  return nullptr;
}

// Finds the chrome hosts for one browser window. BrowserView itself stays
// outside this target's dependency list; the view classes are resolved by
// their metadata class name, which the views layer exposes.
struct AgentChromeHosts {
  raw_ptr<views::View> tab_strip = nullptr;
  raw_ptr<views::View> toolbar = nullptr;
};

AgentChromeHosts FindAgentChromeHosts(BrowserWindowInterface* browser) {
  AgentChromeHosts hosts;
  if (!browser) {
    return hosts;
  }
  ui::BaseWindow* window = browser->GetWindow();
  gfx::NativeWindow native_window =
      window ? window->GetNativeWindow() : gfx::NativeWindow();
  views::Widget* widget = native_window
                              ? views::Widget::GetWidgetForNativeWindow(
                                    native_window)
                              : nullptr;
  if (!widget) {
    return hosts;
  }
  views::View* root = widget->GetRootView();
  hosts.tab_strip = FindByClassName(root, "TabStripRegionView", 0);
  hosts.toolbar = FindByClassName(root, "ToolbarView", 0);
  return hosts;
}

AgentChromeOverlayView* FindToolbarWash(views::View* toolbar) {
  if (!toolbar) {
    return nullptr;
  }
  for (views::View* child : toolbar->children()) {
    if (std::string_view("AgentChromeOverlayView") ==
        child->GetClassName()) {
      return static_cast<AgentChromeOverlayView*>(child);
    }
  }
  return nullptr;
}

void LayoutToolbarWash(views::View* toolbar) {
  if (!toolbar) {
    return;
  }
  if (AgentChromeOverlayView* wash = FindToolbarWash(toolbar)) {
    wash->SetBoundsRect(toolbar->GetLocalBounds());
    wash->SchedulePaint();
  }
}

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

void SetAgentChrome(BrowserWindowInterface* browser, bool enabled) {
  AgentChromeHosts hosts = FindAgentChromeHosts(browser);
  if (!hosts.tab_strip && !hosts.toolbar) {
    return;
  }
  if (hosts.tab_strip) {
    if (enabled) {
      hosts.tab_strip->SetBackground(std::make_unique<AgentChromeBackground>());
      hosts.tab_strip->SchedulePaint();
    } else {
      // TabStripRegionView paints no background of its own; null restores it.
      hosts.tab_strip->SetBackground(nullptr);
      hosts.tab_strip->SchedulePaint();
    }
  }
  if (hosts.toolbar) {
    AgentChromeOverlayView* wash = FindToolbarWash(hosts.toolbar);
    if (enabled && !wash) {
      auto overlay = std::make_unique<AgentChromeOverlayView>();
      overlay->SetProperty(views::kViewIgnoredByLayoutKey, true);
      wash = hosts.toolbar->AddChildViewAt(std::move(overlay), 0);
    } else if (!enabled && wash) {
      hosts.toolbar->RemoveChildViewT(wash);
      hosts.toolbar->SchedulePaint();
      return;
    }
    LayoutToolbarWash(hosts.toolbar);
  }
}

void SyncAgentChrome(BrowserWindowInterface* browser) {
  AgentChromeHosts hosts = FindAgentChromeHosts(browser);
  LayoutToolbarWash(hosts.toolbar);
}

}  // namespace browseokay
