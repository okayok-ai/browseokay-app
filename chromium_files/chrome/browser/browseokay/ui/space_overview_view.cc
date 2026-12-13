// Copyright 2026 Okayok AI
// Tab-strip Spaces button (with live running-task ring), toolbar Agent
// connection chip, and Rename Space prompt. The full-page Spaces Manager itself
// runs as the in-window chrome://browseokay-spaces/ WebUI inside SpaceOverlayView.

#include "chrome/browser/browseokay/ui/space_overview_view.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <numbers>
#include <string>
#include <utility>

#include "base/callback_list.h"
#include "base/command_line.h"
#include "base/functional/bind.h"
#include "base/memory/raw_ptr.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/utf_string_conversions.h"
#include "base/task/single_thread_task_runner.h"
#include "base/time/time.h"
#include "base/timer/timer.h"
#include "cc/paint/paint_flags.h"
#include "chrome/browser/browseokay/browseokay_agent_service.h"
#include "chrome/browser/browseokay/shell/local_shell.h"
#include "chrome/browser/browseokay/space/space.h"
#include "chrome/browser/browseokay/space/space_service.h"
#include "chrome/browser/browseokay/ui/keyline_icons.h"
#include "chrome/browser/browseokay/ui/space_overlay_view.h"
#include "chrome/browser/browseokay/ui/task_status_ring_view.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/color/chrome_color_id.h"
#include "components/prefs/pref_change_registrar.h"
#include "ui/base/base_window.h"
#include "chrome/browser/ui/dialogs/browser_dialogs.h"
#include "chrome/grit/generated_resources.h"
#include "third_party/skia/include/core/SkColor.h"
#include "third_party/skia/include/core/SkPath.h"
#include "third_party/skia/include/core/SkPathBuilder.h"
#include "third_party/skia/include/core/SkPathMeasure.h"
#include "third_party/skia/include/core/SkRRect.h"
#include "third_party/skia/include/core/SkRect.h"
#include "ui/base/interaction/element_identifier.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/base/models/dialog_model.h"
#include "ui/color/color_id.h"
#include "ui/color/color_provider.h"
#include "ui/compositor/layer.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/color_utils.h"
#include "ui/gfx/font_list.h"
#include "ui/gfx/geometry/insets.h"
#include "ui/gfx/geometry/point_f.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/gfx/geometry/skia_conversions.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/background.h"
#include "ui/views/border.h"
#include "ui/views/controls/button/button.h"
#include "ui/views/controls/button/label_button.h"
#include "ui/views/widget/widget.h"

namespace browseokay {
namespace {

constexpr int kSpaceButtonDip = 32;
constexpr SkColor kActiveBlue = SkColorSetRGB(0x2E, 0x77, 0xE8);

SkColor LerpSkColor(SkColor a, SkColor b, double t) {
  const double clamped = std::clamp(t, 0.0, 1.0);
  auto lerp = [clamped](U8CPU c1, U8CPU c2) -> U8CPU {
    return static_cast<U8CPU>(
        std::lround(static_cast<double>(c1) +
                    (static_cast<double>(c2) - static_cast<double>(c1)) *
                        clamped));
  };
  return SkColorSetARGB(lerp(SkColorGetA(a), SkColorGetA(b)),
                          lerp(SkColorGetR(a), SkColorGetR(b)),
                          lerp(SkColorGetG(a), SkColorGetG(b)),
                          lerp(SkColorGetB(a), SkColorGetB(b)));
}

DEFINE_LOCAL_ELEMENT_IDENTIFIER_VALUE(kSpaceNameFieldId);

bool g_overview_switch_fired = false;

struct CircularButtonPalette {
  SkColor primary = kActiveBlue;
  SkColor on_surface = SkColorSetRGB(0x1F, 0x23, 0x29);
  SkColor on_tonal = SK_ColorWHITE;
  SkColor disc_base = SK_ColorWHITE;
  SkColor disc_hover = SkColorSetRGB(0xEE, 0xF2, 0xF8);
  SkColor disc_pressed = SkColorSetRGB(0xE6, 0xEC, 0xF5);
  SkColor rim_rest = SkColorSetARGB(0x14, 0x0F, 0x17, 0x2A);
  SkColor rim_hover = SkColorSetARGB(0x52, 0x2E, 0x77, 0xE8);
  SkColor rest_icon = SkColorSetRGB(0x78, 0x7D, 0x87);
  SkColor hover_icon = SkColorSetRGB(0x3B, 0x42, 0x50);
};

double ComputeButtonHoverT(views::Button::ButtonState state,
                           const gfx::Animation& hover_anim) {
  if (state == views::Button::STATE_PRESSED) {
    return 1.0;
  }
  if (hover_anim.is_animating()) {
    return hover_anim.GetCurrentValue();
  }
  return state == views::Button::STATE_HOVERED ? 1.0 : 0.0;
}

CircularButtonPalette PaintTopRightCircularPlate(
    gfx::Canvas* canvas,
    const gfx::RectF& bounds,
    const ui::ColorProvider* cp,
    bool frame_active,
    bool active,
    bool pressed,
    double hover_t) {
  CircularButtonPalette p;
  p.rest_icon = SkColorSetRGB(0x5F, 0x63, 0x68);
  p.hover_icon = SkColorSetRGB(0x1F, 0x23, 0x29);

  if (cp) {
    p.primary = cp->GetColor(ui::kColorSysPrimary);
    p.on_surface = cp->GetColor(ui::kColorSysOnSurface);
    p.on_tonal = cp->GetColor(ui::kColorSysOnTonalContainer);

    const SkColor base_fill = cp->GetColor(
        frame_active ? kColorNewTabButtonCRBackgroundFrameActive
                     : kColorNewTabButtonCRBackgroundFrameInactive);
    const SkColor hover_overlay = cp->GetColor(
        frame_active ? kColorTabStripControlButtonInkDrop
                     : kColorTabStripControlButtonInkDropFrameInactive);
    const SkColor ripple_overlay = cp->GetColor(
        frame_active ? kColorTabStripControlButtonInkDropRipple
                     : kColorTabStripControlButtonInkDropRippleFrameInactive);

    if (active) {
      const SkColor header_hover = cp->GetColor(ui::kColorSysStateHeaderHover);
      const SkColor active_base =
          frame_active
              ? color_utils::GetResultingPaintColor(header_hover, base_fill)
              : color_utils::GetResultingPaintColor(
                    SkColorSetA(header_hover, 0xA8), base_fill);
      p.disc_base = active_base;
      p.disc_hover =
          color_utils::GetResultingPaintColor(ripple_overlay, active_base);
      p.disc_pressed =
          color_utils::GetResultingPaintColor(ripple_overlay, p.disc_hover);
      p.rest_icon = cp->GetColor(ui::kColorSysStateOnHeaderHover);
      p.hover_icon = p.on_surface;
    } else {
      p.disc_base = base_fill;
      p.disc_hover =
          color_utils::GetResultingPaintColor(hover_overlay, base_fill);
      p.disc_pressed =
          color_utils::GetResultingPaintColor(ripple_overlay, p.disc_hover);
      p.rest_icon = cp->GetColor(
          frame_active ? kColorTabSearchButtonCRForegroundFrameActive
                       : kColorTabSearchButtonCRForegroundFrameInactive);
      p.hover_icon = p.on_surface;
    }
  } else if (active) {
    p.disc_base = SkColorSetRGB(0xC7, 0xC7, 0xC7);
    p.disc_hover = SkColorSetRGB(0xBA, 0xBA, 0xBA);
    p.disc_pressed = SkColorSetRGB(0xAD, 0xAD, 0xAD);
    p.rest_icon = SkColorSetRGB(0x1F, 0x23, 0x29);
  }

  const gfx::PointF center = bounds.CenterPoint();
  const gfx::RectF plate_rect(center.x() - 14.f, center.y() - 14.f, 28.f, 28.f);
  const SkColor disc_color =
      pressed ? p.disc_pressed : LerpSkColor(p.disc_base, p.disc_hover, hover_t);
  cc::PaintFlags plate;
  plate.setAntiAlias(true);
  plate.setStyle(cc::PaintFlags::kFill_Style);
  plate.setColor(disc_color);
  canvas->DrawRoundRect(plate_rect, 10.f, plate);
  return p;
}

// Single global circular button mounted at the topmost layer of BrowserView
// (above both Agent scrim and Spaces overview):
// - One flat circle at the top-right. No offset shadow and no second plate;
//   a shifted twin circle read as a ghost on the right of the tab strip.
// - When 1+ Agent tasks are active: shows the count with a gray track and arc.
// - Otherwise: shows the crisp 2x2 rounded-square grid icon.
class GlobalSpacesButton : public views::Button {
  METADATA_HEADER(GlobalSpacesButton, views::Button)

 public:
  explicit GlobalSpacesButton(BrowserWindowInterface* browser)
      : Button(base::BindRepeating(&GlobalSpacesButton::OnPressed,
                                   base::Unretained(this))),
        browser_(browser) {
    SetPreferredSize(gfx::Size(kSpaceButtonDip, kSpaceButtonDip));
    SetPaintToLayer();
    layer()->SetFillsBoundsOpaquely(false);
    SetAnimateOnStateChange(true);
    SetAnimationDuration(base::Milliseconds(190));
    const std::u16string tip =
        l10n_util::GetStringUTF16(IDS_BROWSEOKAY_EXPLORE_SPACES);
    SetTooltipText(tip);
    GetViewAccessibility().SetName(tip);

    subscription_ = SpaceService::GetInstance()->RegisterSpacesChangedCallback(
        base::BindRepeating(&GlobalSpacesButton::SyncState,
                            base::Unretained(this)));
    if (g_browser_process && g_browser_process->local_state()) {
      pref_registrar_.Init(g_browser_process->local_state());
      pref_registrar_.Add(
          kTaskRingSpinEnabledPref,
          base::BindRepeating(&GlobalSpacesButton::SyncState,
                              base::Unretained(this)));
    }
    SyncState();
  }

  ~GlobalSpacesButton() override = default;

  void AddedToWidget() override {
    views::Button::AddedToWidget();
    if (views::Widget* widget = GetWidget()) {
      paint_as_active_subscription_ =
          widget->RegisterPaintAsActiveChangedCallback(base::BindRepeating(
              &views::View::SchedulePaint, base::Unretained(this)));
    }
  }

  void OnThemeChanged() override {
    views::Button::OnThemeChanged();
    SchedulePaint();
  }

  void PaintButtonContents(gfx::Canvas* canvas) override {
    const gfx::RectF bounds(GetLocalBounds());
    const gfx::PointF center = bounds.CenterPoint();
    const bool open =
        SpaceService::GetInstance()->IsSpacesManagerOpen(browser_);
    const bool pressed = GetState() == STATE_PRESSED;
    const double hover_t = ComputeButtonHoverT(GetState(), hover_animation());
    const int active_tasks =
        (browser_ && browser_->GetProfile())
            ? SpaceService::GetInstance()->ActiveAgentTaskCountForProfile(
                  browser_->GetProfile()
                      ->GetOriginalProfile()
                      ->GetPath()
                      .BaseName()
                      .AsUTF8Unsafe())
            : SpaceService::GetInstance()->ActiveAgentTaskCount();

    const ui::ColorProvider* cp = GetColorProvider();
    const bool frame_active = !GetWidget() || GetWidget()->ShouldPaintAsActive();
    const CircularButtonPalette p = PaintTopRightCircularPlate(
        canvas, bounds, cp, frame_active, open, pressed, hover_t);

    if (active_tasks > 0) {
      constexpr float kStroke = 2.4f;
      gfx::RectF track_rect(center.x() - 14.f, center.y() - 14.f, 28.f, 28.f);
      track_rect.Inset(kStroke * 0.5f);
      const float track_r = 10.f - kStroke * 0.5f;

      cc::PaintFlags track;
      track.setAntiAlias(true);
      track.setStyle(cc::PaintFlags::kStroke_Style);
      track.setStrokeWidth(kStroke);
      track.setColor(cp ? SkColorSetA(p.on_surface, 0x24)
                        : SkColorSetRGB(0xE6, 0xE8, 0xEC));
      canvas->DrawRoundRect(track_rect, track_r, track);

      const SkPath rrect_path = SkPath::RRect(SkRRect::MakeRectXY(
          gfx::RectFToSkRect(track_rect), track_r, track_r));
      SkPathMeasure measure(rrect_path, /*forceClosed=*/true);
      const SkScalar total_len = measure.getLength();
      if (total_len > 0.f) {
        const double elapsed =
            TaskRingSpinEnabled()
                ? (base::TimeTicks::Now() - anim_start_).InSecondsF()
                : 0.0;
        const SkScalar start_d =
            static_cast<SkScalar>(std::fmod(elapsed * 0.78, 1.0)) * total_len;
        const SkScalar seg_len = total_len * 0.30f;
        const SkScalar end_d = start_d + seg_len;

        SkPathBuilder arc_builder;
        if (end_d <= total_len) {
          measure.getSegment(start_d, end_d, &arc_builder, true);
        } else {
          measure.getSegment(start_d, total_len, &arc_builder, true);
          measure.getSegment(0.f, end_d - total_len, &arc_builder, true);
        }

        cc::PaintFlags arc;
        arc.setAntiAlias(true);
        arc.setStyle(cc::PaintFlags::kStroke_Style);
        arc.setStrokeWidth(kStroke);
        arc.setStrokeCap(cc::PaintFlags::kRound_Cap);
        arc.setColor(cp ? p.primary : kActiveBlue);
        canvas->DrawPath(arc_builder.detach(), arc);
      }

      const std::u16string num = base::NumberToString16(active_tasks);
      const gfx::FontList font =
          gfx::FontList()
              .DeriveWithSizeDelta(0)
              .DeriveWithWeight(gfx::Font::Weight::SEMIBOLD);
      canvas->DrawStringRectWithFlags(
          num, font, p.rest_icon, GetLocalBounds(),
          gfx::Canvas::TEXT_ALIGN_CENTER |
              gfx::Canvas::NO_SUBPIXEL_RENDERING);
      return;
    }

    // Crisp Keyline 2x2 rounded-square outline grid icon.
    const SkColor icon_color = LerpSkColor(p.rest_icon, p.hover_icon, hover_t);
    DrawKeylineIcon(canvas, center, KeylineIcon::kSpaces, 14.5f, icon_color,
                    2.05f);
  }

 private:
  void OnPressed() {
    SpaceService::GetInstance()->ToggleSpacesManager(browser_);
  }

  void SyncState() {
    const bool on_stage =
        !browser_ || !browser_->GetWindow() ||
        browser_->GetWindow()->IsVisible();
    const int active_tasks =
        (browser_ && browser_->GetProfile())
            ? SpaceService::GetInstance()->ActiveAgentTaskCountForProfile(
                  browser_->GetProfile()
                      ->GetOriginalProfile()
                      ->GetPath()
                      .BaseName()
                      .AsUTF8Unsafe())
            : SpaceService::GetInstance()->ActiveAgentTaskCount();
    const bool spin =
        on_stage && TaskRingSpinEnabled() && active_tasks > 0;
    if (spin && !anim_timer_.IsRunning()) {
      anim_start_ = base::TimeTicks::Now();
      anim_timer_.Start(FROM_HERE, base::Milliseconds(25),
                        base::BindRepeating(&views::View::SchedulePaint,
                                            base::Unretained(this)));
    } else if (!spin && anim_timer_.IsRunning()) {
      anim_timer_.Stop();
    }
    SchedulePaint();
  }

  raw_ptr<BrowserWindowInterface> browser_ = nullptr;
  base::TimeTicks anim_start_;
  base::RepeatingTimer anim_timer_;
  base::CallbackListSubscription subscription_;
  base::CallbackListSubscription paint_as_active_subscription_;
  PrefChangeRegistrar pref_registrar_;
};

BEGIN_METADATA(GlobalSpacesButton)
END_METADATA

// Sleek global circular AI assistant toggle mounted right next to
// GlobalSpacesButton on the left, matching the same flat disc/rim chrome.
class GlobalAgentButton : public views::Button {
  METADATA_HEADER(GlobalAgentButton, views::Button)

 public:
  explicit GlobalAgentButton(BrowserWindowInterface* browser)
      : Button(base::BindRepeating(&GlobalAgentButton::OnPressed,
                                   base::Unretained(this))),
        browser_(browser) {
    SetPreferredSize(gfx::Size(kSpaceButtonDip, kSpaceButtonDip));
    SetPaintToLayer();
    layer()->SetFillsBoundsOpaquely(false);
    SetAnimateOnStateChange(true);
    SetAnimationDuration(base::Milliseconds(190));
    SetTooltipText(u"Browseokay AI");
    GetViewAccessibility().SetName(u"Browseokay AI");
  }

  ~GlobalAgentButton() override = default;

  void AddedToWidget() override {
    views::Button::AddedToWidget();
    if (views::Widget* widget = GetWidget()) {
      paint_as_active_subscription_ =
          widget->RegisterPaintAsActiveChangedCallback(base::BindRepeating(
              &views::View::SchedulePaint, base::Unretained(this)));
    }
  }

  void OnThemeChanged() override {
    views::Button::OnThemeChanged();
    SchedulePaint();
  }

  void PaintButtonContents(gfx::Canvas* canvas) override {
    const gfx::RectF bounds(GetLocalBounds());
    const gfx::PointF center = bounds.CenterPoint();
    const bool open = IsGlobalAgentPanelOpen(browser_);
    const bool pressed = GetState() == STATE_PRESSED;
    const double hover_t = ComputeButtonHoverT(GetState(), hover_animation());
    const ui::ColorProvider* cp = GetColorProvider();
    const bool frame_active = !GetWidget() || GetWidget()->ShouldPaintAsActive();
    const CircularButtonPalette p = PaintTopRightCircularPlate(
        canvas, bounds, cp, frame_active, open, pressed, hover_t);

    const SkColor icon_color = LerpSkColor(p.rest_icon, p.hover_icon, hover_t);
    DrawKeylineIcon(canvas, center, KeylineIcon::kAgent, 15.5f, icon_color,
                    2.05f);
  }

 private:
  void OnPressed() { ToggleGlobalAgentPanel(browser_); }

  raw_ptr<BrowserWindowInterface> browser_ = nullptr;
  base::CallbackListSubscription paint_as_active_subscription_;
};

BEGIN_METADATA(GlobalAgentButton)
END_METADATA

// Invisible trailing tab-strip spacer so tabs never overlap the global
// top-right [AI] [Spaces] button pair mounted on BrowserView.
class TabStripSpacesSpacer : public views::View {
  METADATA_HEADER(TabStripSpacesSpacer, views::View)

 public:
  TabStripSpacesSpacer() {
    SetPreferredSize(gfx::Size(78, 30));
    SetCanProcessEventsWithinSubtree(false);
  }
  ~TabStripSpacesSpacer() override = default;
};

BEGIN_METADATA(TabStripSpacesSpacer)
END_METADATA

// Kept as a zero-footprint placeholder in the toolbar so the toolbar stays
// visually identical to Ego Lite (running tasks surface on the top-right
// circular badge instead of adding an extra toolbar chip).
class AgentConnectionButton : public views::View {
  METADATA_HEADER(AgentConnectionButton, views::View)

 public:
  AgentConnectionButton() { SetVisible(false); }
  ~AgentConnectionButton() override = default;
};

BEGIN_METADATA(AgentConnectionButton)
END_METADATA

}  // namespace

std::unique_ptr<views::View> CreateSpaceOverviewButton(
    BrowserWindowInterface* browser) {
  if (!g_overview_switch_fired &&
      base::CommandLine::ForCurrentProcess()->HasSwitch(
          "browseokay-show-space-overview")) {
    g_overview_switch_fired = true;
    // Open the in-window Spaces Manager once the first window finishes init.
    base::SingleThreadTaskRunner::GetCurrentDefault()->PostDelayedTask(
        FROM_HERE,
        base::BindOnce(
            [](BrowserWindowInterface* target) {
              SpaceService* service = SpaceService::GetInstance();
              if (service->FindOverlayForBrowser(target)) {
                service->ShowSpacesManager(target);
              } else {
                for (const SpaceCardSnapshot& card :
                     service->SpaceCardSnapshots()) {
                  if (Space* space = service->FindSpace(card.id);
                      space && space->browser()) {
                    service->ShowSpacesManager(space->browser());
                    return;
                  }
                }
              }
            },
            browser),
        base::Milliseconds(700));
  }
  return std::make_unique<TabStripSpacesSpacer>();
}

std::unique_ptr<views::View> CreateGlobalSpacesButton(
    BrowserWindowInterface* browser) {
  return std::make_unique<GlobalSpacesButton>(browser);
}

std::unique_ptr<views::View> CreateGlobalAgentButton(
    BrowserWindowInterface* browser) {
  return std::make_unique<GlobalAgentButton>(browser);
}

std::unique_ptr<views::View> CreateAgentConnectionButton() {
  return std::make_unique<AgentConnectionButton>();
}

void ShowSpaceOverview(BrowserWindowInterface* browser) {
  if (!browser) {
    return;
  }
  SpaceService::GetInstance()->ToggleSpacesManager(browser);
}

namespace {

class NameSpaceDialogDelegate : public ui::DialogModelDelegate {
 public:
  explicit NameSpaceDialogDelegate(int space_id) : space_id_(space_id) {}
  ~NameSpaceDialogDelegate() override = default;

  void OnAccept() {
    const std::u16string value =
        dialog_model()->GetTextfieldByUniqueId(kSpaceNameFieldId)->text();
    SpaceService::GetInstance()->RenameSpace(space_id_,
                                             base::UTF16ToUTF8(value));
  }

 private:
  int space_id_;
};

}  // namespace

void ShowNameSpacePrompt(BrowserWindowInterface* browser) {
  if (!browser) {
    return;
  }
  Space* space = SpaceService::GetInstance()->FindSpaceByBrowser(browser);
  if (!space) {
    return;
  }
  auto delegate = std::make_unique<NameSpaceDialogDelegate>(space->id());
  NameSpaceDialogDelegate* raw_delegate = delegate.get();
  const std::u16string current = base::UTF8ToUTF16(space->name());

  ui::DialogModel::Builder builder(std::move(delegate));
  builder.SetTitle(
      l10n_util::GetStringUTF16(IDS_BROWSEOKAY_NAME_THIS_SPACE));
  builder.AddTextfield(
      kSpaceNameFieldId,
      l10n_util::GetStringUTF16(IDS_BROWSEOKAY_NAME_THIS_SPACE), current);
  builder.AddOkButton(base::BindOnce(&NameSpaceDialogDelegate::OnAccept,
                                     base::Unretained(raw_delegate)));
  builder.AddCancelButton(base::DoNothing());
  chrome::ShowBrowserModal(browser, builder.Build());
}

}  // namespace browseokay
