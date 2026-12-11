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
#include "chrome/browser/browseokay/ui/space_window_mac.h"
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
#include "ui/gfx/geometry/rect.h"
#include "ui/gfx/geometry/rect_f.h"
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
    constexpr float kRadius = 14.f;
    const bool open =
        SpaceService::GetInstance()->IsSpacesManagerOpen(browser_);
    const bool pressed = GetState() == STATE_PRESSED;
    double hover_t = 0.0;
    if (pressed) {
      hover_t = 1.0;
    } else if (hover_animation().is_animating()) {
      hover_t = hover_animation().GetCurrentValue();
    } else if (GetState() == STATE_HOVERED) {
      hover_t = 1.0;
    }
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

    SkColor primary = kActiveBlue;
    SkColor on_surface = SkColorSetRGB(0x1F, 0x23, 0x29);
    SkColor on_tonal = SK_ColorWHITE;
    SkColor disc_base = SK_ColorWHITE;
    SkColor disc_hover = SkColorSetRGB(0xEE, 0xF2, 0xF8);
    SkColor disc_pressed = SkColorSetRGB(0xE6, 0xEC, 0xF5);
    SkColor rim_rest = SkColorSetARGB(0x14, 0x0F, 0x17, 0x2A);
    SkColor rim_hover = SkColorSetARGB(0x52, 0x2E, 0x77, 0xE8);
    SkColor rest_icon =
        open ? kActiveBlue : SkColorSetRGB(0x78, 0x7D, 0x87);
    SkColor hover_icon =
        open ? SkColorSetRGB(0x1D, 0x64, 0xD8) : SkColorSetRGB(0x3B, 0x42, 0x50);

    if (cp) {
      primary = cp->GetColor(ui::kColorSysPrimary);
      on_surface = cp->GetColor(ui::kColorSysOnSurface);
      on_tonal = cp->GetColor(ui::kColorSysOnTonalContainer);
      const SkColor divider = cp->GetColor(ui::kColorSysDivider);

      if (open) {
        disc_base = cp->GetColor(ui::kColorSysTonalContainer);
        disc_hover = color_utils::GetResultingPaintColor(
            cp->GetColor(ui::kColorSysStateHoverOnSubtle), disc_base);
        disc_pressed = color_utils::GetResultingPaintColor(
            cp->GetColor(ui::kColorSysStateRippleNeutralOnSubtle), disc_base);
        rim_rest = SkColorSetA(primary, 0x58);
        rim_hover = SkColorSetA(primary, 0xA8);
        rest_icon =
            color_utils::GetContrastRatio(primary, disc_base) >= 3.0f
                ? primary
                : on_tonal;
        hover_icon = on_tonal;
      } else {
        disc_base = cp->GetColor(
            frame_active ? kColorNewTabButtonCRBackgroundFrameActive
                         : kColorNewTabButtonCRBackgroundFrameInactive);
        disc_hover = color_utils::GetResultingPaintColor(
            cp->GetColor(kColorTabStripControlButtonInkDrop), disc_base);
        disc_pressed = color_utils::GetResultingPaintColor(
            cp->GetColor(kColorTabStripControlButtonInkDropRipple), disc_base);
        rim_rest = SkColorSetA(divider, 0x70);
        rim_hover = SkColorSetA(primary, 0x88);
        rest_icon = cp->GetColor(
            frame_active ? kColorTabSearchButtonCRForegroundFrameActive
                         : kColorTabSearchButtonCRForegroundFrameInactive);
        hover_icon = on_surface;
      }
    }

    // One flat disc with smooth animated hover/press fill & subtle rim.
    const SkColor disc_color =
        pressed ? disc_pressed : LerpSkColor(disc_base, disc_hover, hover_t);
    cc::PaintFlags plate;
    plate.setAntiAlias(true);
    plate.setStyle(cc::PaintFlags::kFill_Style);
    plate.setColor(disc_color);
    canvas->DrawCircle(center, kRadius, plate);

    cc::PaintFlags rim;
    rim.setAntiAlias(true);
    rim.setStyle(cc::PaintFlags::kStroke_Style);
    rim.setStrokeWidth(1.1f);
    rim.setColor(LerpSkColor(rim_rest, rim_hover, hover_t));
    canvas->DrawCircle(center, kRadius - 0.55f, rim);

    if (active_tasks > 0) {
      // Ego Lite: subtle circular track + rotating loading arc around the
      // live task count ("1", "2", ...), persistent across both browser and
      // Spaces overview so the global top-right button never jumps.
      constexpr float kStroke = 2.6f;
      const float ring_r = kRadius - kStroke * 0.5f;
      cc::PaintFlags track;
      track.setAntiAlias(true);
      track.setStyle(cc::PaintFlags::kStroke_Style);
      track.setStrokeWidth(kStroke);
      track.setColor(cp ? SkColorSetA(on_surface, 0x28)
                        : SkColorSetRGB(0xE6, 0xE8, 0xEC));
      canvas->DrawCircle(center, ring_r, track);

      const double elapsed =
          TaskRingSpinEnabled()
              ? (base::TimeTicks::Now() - anim_start_).InSecondsF()
              : 0.0;
      const float start_deg =
          TaskRingSpinEnabled()
              ? static_cast<float>(std::fmod(elapsed * 260.0, 360.0))
              : -90.f;
      const SkRect arc_rect =
          SkRect::MakeLTRB(center.x() - ring_r, center.y() - ring_r,
                           center.x() + ring_r, center.y() + ring_r);
      SkPathBuilder arc_builder;
      arc_builder.addArc(arc_rect, start_deg, 115.f);
      cc::PaintFlags arc;
      arc.setAntiAlias(true);
      arc.setStyle(cc::PaintFlags::kStroke_Style);
      arc.setStrokeWidth(kStroke);
      arc.setStrokeCap(cc::PaintFlags::kRound_Cap);
      arc.setColor(cp ? primary : SkColorSetRGB(0xB2, 0xB7, 0xC0));
      canvas->DrawPath(arc_builder.detach(), arc);

      const std::u16string num = base::NumberToString16(active_tasks);
      const gfx::FontList font =
          gfx::FontList()
              .DeriveWithSizeDelta(0)
              .DeriveWithWeight(gfx::Font::Weight::SEMIBOLD);
      canvas->DrawStringRectWithFlags(
          num, font, open ? on_tonal : rest_icon, GetLocalBounds(),
          gfx::Canvas::TEXT_ALIGN_CENTER |
              gfx::Canvas::NO_SUBPIXEL_RENDERING);
      return;
    }

    // Crisp 2x2 rounded-square grid icon.
    const SkColor icon_color = LerpSkColor(rest_icon, hover_icon, hover_t);
    cc::PaintFlags tile;
    tile.setAntiAlias(true);
    tile.setStyle(cc::PaintFlags::kFill_Style);
    tile.setColor(icon_color);

    constexpr float kTile = 4.6f;
    constexpr float kGap = 2.4f;
    const float left = center.x() - kTile - kGap * 0.5f;
    const float right = center.x() + kGap * 0.5f;
    const float top = center.y() - kTile - kGap * 0.5f;
    const float bottom = center.y() + kGap * 0.5f;

    canvas->DrawRoundRect(gfx::RectF(left, top, kTile, kTile), 1.3f, tile);
    canvas->DrawRoundRect(gfx::RectF(right, top, kTile, kTile), 1.3f, tile);
    canvas->DrawRoundRect(gfx::RectF(left, bottom, kTile, kTile), 1.3f, tile);
    canvas->DrawRoundRect(gfx::RectF(right, bottom, kTile, kTile), 1.3f, tile);
  }

 private:
  void OnPressed() {
    SpaceService::GetInstance()->ToggleSpacesManager(browser_);
  }

  void SyncState() {
    const bool on_stage =
        !browser_ || !browser_->GetWindow() ||
        IsSpaceWindowActiveOnStage(browser_->GetWindow()->GetNativeWindow());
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

// Invisible trailing tab-strip spacer so tabs never overlap the single global
// top-right Spaces button mounted on BrowserView.
class TabStripSpacesSpacer : public views::View {
  METADATA_HEADER(TabStripSpacesSpacer, views::View)

 public:
  TabStripSpacesSpacer() {
    SetPreferredSize(gfx::Size(38, 30));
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
