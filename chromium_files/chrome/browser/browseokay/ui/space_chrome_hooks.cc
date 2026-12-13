// Copyright 2026 Okayok AI

#include "chrome/browser/browseokay/ui/space_chrome_hooks.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <string_view>

#include "base/memory/raw_ptr.h"
#include "base/no_destructor.h"
#include "base/scoped_observation.h"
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
#include "ui/views/view_observer.h"
#include "ui/views/widget/widget.h"

namespace browseokay {
namespace {

SpaceConfirmFn g_confirm_fn = nullptr;
BrowseokayLaunchFn g_launch_fn = nullptr;
CreateGlobalAgentWebViewFn g_create_agent_webview_fn = nullptr;
GetGlobalAgentPanelTopOffsetFn g_get_panel_top_offset_fn = nullptr;
InvalidateBrowserLayoutFn g_invalidate_browser_layout_fn = nullptr;
SetSpacesOverviewModeFn g_set_spaces_overview_mode_fn = nullptr;
GetStageLeftInsetFn g_get_stage_left_inset_fn = nullptr;
SetDockedAgentPanelWidthFn g_set_docked_agent_panel_width_fn = nullptr;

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
    {0.00f, SkColorSetRGB(0x52, 0x98, 0xF6)},
    {0.20f, SkColorSetRGB(0x66, 0xA6, 0xF8)},
    {0.45f, SkColorSetRGB(0x82, 0xB8, 0xFA)},
    {0.65f, SkColorSetRGB(0x9E, 0xCA, 0xFC)},
    {0.82f, SkColorSetRGB(0xBC, 0xDB, 0xFD)},
    {0.93f, SkColorSetRGB(0xD2, 0xE7, 0xFE)},
    {1.00f, SkColorSetRGB(0xE4, 0xF1, 0xFF)},
}};
constexpr float kChromeDotSpacing = 5.5f;
constexpr float kChromeDotRadius = 1.1f;
constexpr SkColor kChromeDot = SkColorSetARGB(0x22, 0xFF, 0xFF, 0xFF);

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

// Paint-only wash for top container / tab strip / toolbar / bookmarks bar.
// Observes its parent so bounds stay synced across window resizes.
class AgentChromeOverlayView : public views::View, public views::ViewObserver {
  METADATA_HEADER(AgentChromeOverlayView, views::View)

 public:
  AgentChromeOverlayView() { SetCanProcessEventsWithinSubtree(false); }
  ~AgentChromeOverlayView() override = default;

  void SetSegment(const WashSegment& segment) {
    segment_ = segment;
    SchedulePaint();
  }

  void SetHeightCap(int height_cap) {
    height_cap_ = height_cap;
    SyncToParent();
  }

  void OnPaint(gfx::Canvas* canvas) override {
    PaintAgentChromeWash(canvas, GetLocalBounds(), segment_);
  }

  void ViewHierarchyChanged(
      const views::ViewHierarchyChangedDetails& details) override {
    if (details.child != this) {
      return;
    }
    if (details.is_add && parent()) {
      parent_observation_.Observe(parent());
      SyncToParent();
    } else if (!details.is_add) {
      parent_observation_.Reset();
    }
  }

  void OnViewBoundsChanged(views::View* observed_view) override {
    if (observed_view == parent()) {
      SyncToParent();
    }
  }

  void OnViewIsDeleting(views::View* observed_view) override {
    if (observed_view == parent()) {
      parent_observation_.Reset();
    }
  }

 private:
  void SyncToParent() {
    if (!parent()) {
      return;
    }
    gfx::Rect rect = parent()->GetLocalBounds();
    if (height_cap_ > 0 && rect.height() > height_cap_) {
      rect.set_height(height_cap_);
    }
    SetBoundsRect(rect);
    SchedulePaint();
  }

  WashSegment segment_;
  int height_cap_ = 0;
  base::ScopedObservation<views::View, views::ViewObserver> parent_observation_{
      this};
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
  raw_ptr<views::View> frame_view = nullptr;
  raw_ptr<views::View> top_container = nullptr;
  raw_ptr<views::View> tab_strip = nullptr;
  raw_ptr<views::View> vertical_tab_strip = nullptr;
  raw_ptr<views::View> toolbar = nullptr;
  raw_ptr<views::View> bookmark_bar = nullptr;
};

views::View* FindTabStripView(views::View* root) {
  if (views::View* v =
          FindByClassName(root, "HorizontalTabStripRegionViewOld", 0)) {
    return v;
  }
  if (views::View* v =
          FindByClassName(root, "HorizontalTabStripRegionViewNew", 0)) {
    return v;
  }
  return FindByClassName(root, "TabStripRegionView", 0);
}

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
  hosts.frame_view = FindByClassName(root, "BrowserFrameViewMac", 0);
  if (!hosts.frame_view) {
    hosts.frame_view = FindByClassName(root, "BrowserView", 0);
  }
  hosts.top_container = FindByClassName(root, "TopContainerView", 0);
  hosts.tab_strip = FindTabStripView(root);
  hosts.vertical_tab_strip =
      FindByClassName(root, "VerticalTabStripRegionView", 0);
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
  // Paint the full-width top titlebar behind macOS traffic lights + tab strip.
  const int tab_strip_h =
      hosts.tab_strip && hosts.tab_strip->height() > 0
          ? hosts.tab_strip->height()
          : 42;
  if (AgentChromeOverlayView* frame_wash = EnsureOverlay(hosts.frame_view)) {
    frame_wash->SetSegment(SegmentForTabStrip());
    frame_wash->SetHeightCap(tab_strip_h + 2);
  }
  if (AgentChromeOverlayView* top_wash = EnsureOverlay(hosts.top_container)) {
    top_wash->SetSegment(SegmentForTopContainer());
    top_wash->SetHeightCap(0);
  }
  if (hosts.tab_strip) {
    hosts.tab_strip->SetBackground(
        std::make_unique<AgentChromeBackground>(SegmentForTabStrip()));
    hosts.tab_strip->SchedulePaint();
  }
  if (AgentChromeOverlayView* toolbar_wash = EnsureOverlay(hosts.toolbar)) {
    toolbar_wash->SetSegment(SegmentForToolbar());
    toolbar_wash->SetHeightCap(0);
  }
  if (AgentChromeOverlayView* bookmark_wash = EnsureOverlay(hosts.bookmark_bar)) {
    bookmark_wash->SetSegment(SegmentForBookmarks());
    bookmark_wash->SetHeightCap(0);
  }
  if (AgentChromeOverlayView* vtab_wash =
          EnsureOverlay(hosts.vertical_tab_strip)) {
    vtab_wash->SetSegment(SegmentForTopContainer());
    vtab_wash->SetHeightCap(0);
  }
}

void ClearWash(const AgentChromeHosts& hosts) {
  if (hosts.tab_strip) {
    // TabStripRegionView paints no background of its own; null restores it.
    hosts.tab_strip->SetBackground(nullptr);
    hosts.tab_strip->SchedulePaint();
  }
  for (views::View* host :
       {hosts.frame_view.get(), hosts.top_container.get(),
        hosts.vertical_tab_strip.get(), hosts.toolbar.get(),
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
  return FindOverlay(hosts.frame_view) != nullptr ||
         FindOverlay(hosts.top_container) != nullptr ||
         FindOverlay(hosts.vertical_tab_strip) != nullptr ||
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

void SetCreateGlobalAgentWebViewFn(CreateGlobalAgentWebViewFn fn) {
  g_create_agent_webview_fn = fn;
}

std::unique_ptr<views::View> CreateGlobalAgentWebView(Profile* profile) {
  if (!g_create_agent_webview_fn || !profile) {
    return nullptr;
  }
  return g_create_agent_webview_fn(profile);
}

void SetGetGlobalAgentPanelTopOffsetFn(GetGlobalAgentPanelTopOffsetFn fn) {
  g_get_panel_top_offset_fn = fn;
}

int GetGlobalAgentPanelTopOffset(BrowserWindowInterface* browser) {
  if (!g_get_panel_top_offset_fn || !browser) {
    return 42;
  }
  return g_get_panel_top_offset_fn(browser);
}

void SetInvalidateBrowserLayoutFn(InvalidateBrowserLayoutFn fn) {
  g_invalidate_browser_layout_fn = fn;
}

void InvalidateBrowserLayout(BrowserWindowInterface* browser) {
  if (g_invalidate_browser_layout_fn && browser) {
    g_invalidate_browser_layout_fn(browser);
  }
}

void SetSetSpacesOverviewModeFn(SetSpacesOverviewModeFn fn) {
  g_set_spaces_overview_mode_fn = fn;
}

void NotifySpacesOverviewModeChanged(BrowserWindowInterface* browser,
                                     bool active) {
  if (g_set_spaces_overview_mode_fn && browser) {
    g_set_spaces_overview_mode_fn(browser, active);
  }
}

void SetGetStageLeftInsetFn(GetStageLeftInsetFn fn) {
  g_get_stage_left_inset_fn = fn;
}

int GetStageLeftInset(BrowserWindowInterface* browser) {
  if (!g_get_stage_left_inset_fn || !browser) {
    return 0;
  }
  return g_get_stage_left_inset_fn(browser);
}

void SetSetDockedAgentPanelWidthFn(SetDockedAgentPanelWidthFn fn) {
  g_set_docked_agent_panel_width_fn = fn;
}

void NotifyDockedAgentPanelWidthChanged(BrowserWindowInterface* browser,
                                        int docked_width) {
  if (g_set_docked_agent_panel_width_fn && browser) {
    g_set_docked_agent_panel_width_fn(browser, docked_width);
  }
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
