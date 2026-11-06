// Copyright 2026 Okayok AI

#include "chrome/browser/browseokay/ui/space_chrome_hooks.h"

#include <algorithm>
#include <array>
#include <cmath>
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
// Sampled from the ego 0.6.2.7 reference capture
// (review-browseokay/ego-refs/18b8f076…, 2504x1673 @2x). The wash is one
// continuous vertical gradient over tab strip -> toolbar -> bookmarks bar:
// tab strip top #8CB2E1 -> toolbar #B7CBE3 -> bookmarks bar #D6E2EC/#EAF0F6,
// with a white dot matrix (~5.5 dip spacing, ~1.4 dip radius).
struct WashStop {
  float t;
  SkColor color;
};

constexpr std::array<WashStop, 7> kWashStops = {{
    {0.00f, SkColorSetRGB(0x7B, 0xAB, 0xE4)},
    {0.20f, SkColorSetRGB(0x93, 0xBA, 0xEF)},
    {0.45f, SkColorSetRGB(0xAA, 0xC5, 0xE2)},
    {0.62f, SkColorSetRGB(0xBB, 0xCD, 0xE7)},
    {0.80f, SkColorSetRGB(0xD2, 0xDC, 0xE4)},
    {0.92f, SkColorSetRGB(0xE2, 0xEB, 0xF1)},
    {1.00f, SkColorSetRGB(0xEA, 0xF0, 0xF6)},
}};
constexpr float kChromeDotSpacing = 5.5f;
constexpr float kChromeDotRadius = 1.4f;
constexpr SkColor kChromeDot = SkColorSetARGB(0x6E, 0xFF, 0xFF, 0xFF);

SkColor WashColorAt(float t) {
  t = std::clamp(t, 0.f, 1.f);
  for (size_t i = 1; i < kWashStops.size(); ++i) {
    if (t > kWashStops.at(i).t) {
      continue;
    }
    const WashStop& a = kWashStops.at(i - 1);
    const WashStop& b = kWashStops.at(i);
    const float span = b.t - a.t;
    const float f = span <= 0.f ? 0.f : (t - a.t) / span;
    const auto mix = [f](int ca, int cb) {
      return static_cast<int>(std::lround(ca + (cb - ca) * f));
    };
    return SkColorSetRGB(
        mix(SkColorGetR(a.color), SkColorGetR(b.color)),
        mix(SkColorGetG(a.color), SkColorGetG(b.color)),
        mix(SkColorGetB(a.color), SkColorGetB(b.color)));
  }
  return kWashStops.back().color;
}

// One host's slice of the continuous wash. |top_in_wash| keeps the dot matrix
// phase-aligned so the pattern does not restart at each view boundary.
struct WashSegment {
  float t0 = 0.f;
  float t1 = 1.f;
  int top_in_wash = 0;
  bool paint_dots = true;
};

void PaintAgentChromeWash(gfx::Canvas* canvas,
                          const gfx::Rect& bounds,
                          const WashSegment& segment) {
  if (bounds.IsEmpty()) {
    return;
  }
  const SkPoint points[2] = {SkPoint::Make(0.f, 0.f),
                             SkPoint::Make(0.f, bounds.height())};
  const SkColor4f colors[2] = {
      SkColor4f::FromColor(WashColorAt(segment.t0)),
      SkColor4f::FromColor(WashColorAt(segment.t1))};
  cc::PaintFlags gradient;
  gradient.setAntiAlias(true);
  gradient.setStyle(cc::PaintFlags::kFill_Style);
  gradient.setShader(cc::PaintShader::MakeLinearGradient(
      points, colors, /*pos=*/nullptr, 2, SkTileMode::kClamp));
  canvas->DrawRect(bounds, gradient);

  if (!segment.paint_dots) {
    return;
  }
  cc::PaintFlags dot;
  dot.setAntiAlias(true);
  dot.setStyle(cc::PaintFlags::kFill_Style);
  dot.setColor(kChromeDot);
  float y = kChromeDotSpacing / 2.f -
            std::fmod(static_cast<float>(segment.top_in_wash),
                      kChromeDotSpacing);
  if (y < 0.f) {
    y += kChromeDotSpacing;
  }
  for (; y < bounds.height(); y += kChromeDotSpacing) {
    for (float x = kChromeDotSpacing / 2.f; x < bounds.width();
         x += kChromeDotSpacing) {
      canvas->DrawCircle(gfx::PointF(x, y), kChromeDotRadius, dot);
    }
  }
}

class AgentChromeBackground : public views::Background {
 public:
  explicit AgentChromeBackground(WashSegment segment)
      : segment_(segment) {
    set_color(WashColorAt(segment.t0));
  }

  void Paint(gfx::Canvas* canvas, views::View* view) const override {
    PaintAgentChromeWash(canvas, view->GetLocalBounds(), segment_);
  }

 private:
  WashSegment segment_;
};

// Paint-only wash for toolbar / bookmarks bar. Added as the first child so it
// stays below the controls, and removed on disable to restore whatever
// background those views paint themselves.
class AgentChromeOverlayView : public views::View {
  METADATA_HEADER(AgentChromeOverlayView, views::View)

 public:
  AgentChromeOverlayView() { SetCanProcessEventsWithinSubtree(false); }

  void SetSegment(const WashSegment& segment) {
    segment_ = segment;
    SchedulePaint();
  }

  void OnPaint(gfx::Canvas* canvas) override {
    PaintAgentChromeWash(canvas, GetLocalBounds(), segment_);
  }

 private:
  WashSegment segment_;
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
  raw_ptr<views::View> top_container = nullptr;
  raw_ptr<views::View> tab_strip = nullptr;
  raw_ptr<views::View> toolbar = nullptr;
  raw_ptr<views::View> bookmark_bar = nullptr;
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
  hosts.top_container = FindByClassName(root, "TopContainerView", 0);
  hosts.tab_strip = FindByClassName(root, "TabStripRegionView", 0);
  hosts.toolbar = FindByClassName(root, "ToolbarView", 0);
  hosts.bookmark_bar = FindByClassName(root, "BookmarkBarView", 0);
  return hosts;
}

AgentChromeOverlayView* FindOverlay(views::View* host) {
  if (!host) {
    return nullptr;
  }
  for (views::View* child : host->children()) {
    if (std::string_view("AgentChromeOverlayView") == child->GetClassName()) {
      return static_cast<AgentChromeOverlayView*>(child);
    }
  }
  return nullptr;
}

AgentChromeOverlayView* EnsureOverlay(views::View* host) {
  if (!host) {
    return nullptr;
  }
  if (AgentChromeOverlayView* existing = FindOverlay(host)) {
    return existing;
  }
  auto overlay = std::make_unique<AgentChromeOverlayView>();
  overlay->SetProperty(views::kViewIgnoredByLayoutKey, true);
  AgentChromeOverlayView* raw =
      host->AddChildViewAt(std::move(overlay), 0);
  raw->SetBoundsRect(host->GetLocalBounds());
  return raw;
}

// Wash fractions, taken from the ego capture: the tab strip owns the top
// third of the sheet, the toolbar the middle, the bookmarks bar the tail.
// Using fixed fractions instead of measured screen geometry keeps the
// gradient continuous even before the chrome has been laid out.
constexpr float kWashTabEnd = 0.32f;
constexpr float kWashToolbarEnd = 0.72f;

WashSegment SegmentForTabStrip() {
  return WashSegment{0.f, kWashTabEnd, 0, true};
}

WashSegment SegmentForToolbar() {
  return WashSegment{kWashTabEnd, kWashToolbarEnd, 0, true};
}

WashSegment SegmentForBookmarks() {
  return WashSegment{kWashToolbarEnd, 1.f, 0, true};
}

WashSegment SegmentForTopContainer() {
  return WashSegment{0.f, 1.f, 0, true};
}

void ApplyWash(const AgentChromeHosts& hosts) {
  // Base sheet across the whole top container. It must be an overlay child,
  // not SetBackground(): TopContainerView owns a CustomCornersBackground that
  // has to survive the disable path. The overlay paints above that theme
  // background and below the tab strip/toolbar children, so it fills the gaps
  // (the white seam) and provides dots where no child covers.
  if (AgentChromeOverlayView* top_wash = EnsureOverlay(hosts.top_container)) {
    top_wash->SetSegment(SegmentForTopContainer());
    top_wash->SetBoundsRect(hosts.top_container->GetLocalBounds());
    top_wash->SchedulePaint();
  }
  if (hosts.tab_strip) {
    hosts.tab_strip->SetBackground(
        std::make_unique<AgentChromeBackground>(SegmentForTabStrip()));
    hosts.tab_strip->SchedulePaint();
  }
  if (AgentChromeOverlayView* toolbar_wash = EnsureOverlay(hosts.toolbar)) {
    toolbar_wash->SetSegment(SegmentForToolbar());
    toolbar_wash->SetBoundsRect(hosts.toolbar->GetLocalBounds());
    toolbar_wash->SchedulePaint();
  }
  if (AgentChromeOverlayView* bookmark_wash = EnsureOverlay(hosts.bookmark_bar)) {
    bookmark_wash->SetSegment(SegmentForBookmarks());
    bookmark_wash->SetBoundsRect(hosts.bookmark_bar->GetLocalBounds());
    bookmark_wash->SchedulePaint();
  }
}

void ClearWash(const AgentChromeHosts& hosts) {
  if (hosts.tab_strip) {
    // TabStripRegionView paints no background of its own; null restores it.
    hosts.tab_strip->SetBackground(nullptr);
    hosts.tab_strip->SchedulePaint();
  }
  for (views::View* host : {hosts.top_container.get(), hosts.toolbar.get(),
                           hosts.bookmark_bar.get()}) {
    if (!host) {
      continue;
    }
    if (AgentChromeOverlayView* wash = FindOverlay(host)) {
      host->RemoveChildViewT(wash);
      host->SchedulePaint();
    }
  }
}

bool IsWashApplied(const AgentChromeHosts& hosts) {
  return FindOverlay(hosts.top_container) != nullptr ||
         FindOverlay(hosts.toolbar) != nullptr ||
         FindOverlay(hosts.bookmark_bar) != nullptr;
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
  const AgentChromeHosts hosts = FindAgentChromeHosts(browser);
  if (!hosts.top_container && !hosts.tab_strip && !hosts.toolbar) {
    return;
  }
  if (enabled) {
    ApplyWash(hosts);
    return;
  }
  ClearWash(hosts);
}

void SyncAgentChrome(BrowserWindowInterface* browser) {
  const AgentChromeHosts hosts = FindAgentChromeHosts(browser);
  if (!IsWashApplied(hosts)) {
    return;
  }
  ApplyWash(hosts);
}

}  // namespace browseokay
