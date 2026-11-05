// Copyright 2026 Okayok AI
// Space overview: one card per task space. Running cards say 运行中 and glow.

#include "chrome/browser/browseokay/ui/space_overview_view.h"

#include <memory>
#include <utility>

#include "base/functional/bind.h"
#include "base/functional/callback_helpers.h"
#include "base/memory/raw_ptr.h"
#include "base/strings/utf_string_conversions.h"
#include "cc/paint/paint_flags.h"
#include "chrome/browser/browseokay/browseokay_agent_service.h"
#include "chrome/browser/browseokay/shell/local_shell.h"
#include "chrome/browser/browseokay/space/space.h"
#include "chrome/browser/browseokay/space/space_service.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/dialogs/browser_dialogs.h"
#include "chrome/grit/generated_resources.h"
#include "third_party/skia/include/core/SkColor.h"
#include "ui/accessibility/ax_enums.mojom.h"
#include "ui/base/interaction/element_identifier.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/models/dialog_model.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/base/mojom/dialog_button.mojom.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/background.h"
#include "ui/views/bubble/bubble_dialog_delegate_view.h"
#include "ui/views/controls/button/button.h"
#include "ui/views/controls/button/label_button.h"
#include "ui/views/controls/label.h"
#include "ui/views/controls/textfield/textfield.h"
#include "ui/views/layout/box_layout.h"
#include "ui/views/widget/widget.h"
#include "ui/views/widget/widget_observer.h"
#include "ui/views/window/dialog_delegate.h"

namespace browseokay {
namespace {

constexpr SkColor kPanelFill = SkColorSetRGB(0x1C, 0x1D, 0x1F);
constexpr SkColor kCardFill = SkColorSetRGB(0x2C, 0x2D, 0x31);
constexpr SkColor kGlow = SkColorSetRGB(0x4C, 0xA8, 0xFF);
constexpr SkColor kMuted = SkColorSetRGB(0xC4, 0xC7, 0xC5);
constexpr int kPanelWidth = 320;

std::u16string StatusText(TaskStatus status) {
  switch (status) {
    case TaskStatus::kRunning:
      return l10n_util::GetStringUTF16(IDS_BROWSEOKAY_RUNNING);
    case TaskStatus::kNeedAction:
      return l10n_util::GetStringUTF16(IDS_BROWSEOKAY_NEED_YOUR_ACTION);
    case TaskStatus::kDone:
      return l10n_util::GetStringUTF16(IDS_BROWSEOKAY_DONE);
    case TaskStatus::kFailed:
      return l10n_util::GetStringUTF16(IDS_BROWSEOKAY_FAILED);
    case TaskStatus::kNone:
      return std::u16string();
  }
}

// Paints the card plate. A running card gets the blue glow ring.
void PaintCardPlate(gfx::Canvas* canvas, const gfx::Rect& bounds, bool glow) {
  cc::PaintFlags fill;
  fill.setAntiAlias(true);
  fill.setStyle(cc::PaintFlags::kFill_Style);
  fill.setColor(kCardFill);
  gfx::Rect plate = bounds;
  plate.Inset(4);
  canvas->DrawRoundRect(plate, 12, fill);
  if (!glow) {
    return;
  }
  cc::PaintFlags ring;
  ring.setAntiAlias(true);
  ring.setStyle(cc::PaintFlags::kStroke_Style);
  ring.setStrokeWidth(3.f);
  ring.setColor(SkColorSetA(kGlow, 0x88));
  gfx::RectF outer(bounds);
  outer.Inset(1.5f);
  canvas->DrawRoundRect(outer, 14.f, ring);
  ring.setStrokeWidth(1.5f);
  ring.setColor(kGlow);
  gfx::RectF inner(plate);
  inner.Inset(1.f);
  canvas->DrawRoundRect(inner, 12.f, ring);
}

}  // namespace

class SpaceCardView : public views::Button {
  METADATA_HEADER(SpaceCardView, views::Button)

 public:
  SpaceCardView(int space_id, const std::u16string& name,
                const std::u16string& status, bool glow,
                views::Button::PressedCallback callback)
      : Button(std::move(callback)), glow_(glow) {
    SetBackground(views::CreateSolidBackground(kCardFill));
    SetPreferredSize(gfx::Size(kPanelWidth - 24, 68));
    auto* layout = SetLayoutManager(std::make_unique<views::BoxLayout>(
        views::BoxLayout::Orientation::kVertical,
        gfx::Insets::TLBR(16, 18, 12, 18), 2));
    layout->set_cross_axis_alignment(
        views::BoxLayout::CrossAxisAlignment::kStart);
    auto* title = AddChildView(std::make_unique<views::Label>(name));
    title->SetEnabledColor(SK_ColorWHITE);
    title->SetHorizontalAlignment(gfx::ALIGN_LEFT);
    title->SetBackgroundColor(kCardFill);
    if (!status.empty()) {
      auto* state = AddChildView(std::make_unique<views::Label>(status));
      state->SetEnabledColor(glow ? kGlow : kMuted);
      state->SetHorizontalAlignment(gfx::ALIGN_LEFT);
      state->SetBackgroundColor(kCardFill);
    }
    std::u16string accessible = name;
    if (!status.empty()) {
      accessible.push_back(u' ');
      accessible.append(status);
    }
    GetViewAccessibility().SetName(accessible);
  }

  void OnPaintBackground(gfx::Canvas* canvas) override {
    PaintCardPlate(canvas, GetLocalBounds(), glow_);
  }

 private:
  bool glow_;
};

BEGIN_METADATA(SpaceCardView)
END_METADATA

class SpaceOverviewContents : public views::View {
  METADATA_HEADER(SpaceOverviewContents, views::View)

 public:
  explicit SpaceOverviewContents(BrowserWindowInterface* browser)
      : browser_(browser) {
    SetBackground(views::CreateSolidBackground(kPanelFill));
    auto* layout = SetLayoutManager(std::make_unique<views::BoxLayout>(
        views::BoxLayout::Orientation::kVertical, gfx::Insets(12), 8));
    layout->set_cross_axis_alignment(
        views::BoxLayout::CrossAxisAlignment::kStretch);
    // A plain View has no role yet. Naming it first trips the AX DCHECK.
    GetViewAccessibility().SetRole(ax::mojom::Role::kPane);
    GetViewAccessibility().SetName(
        l10n_util::GetStringUTF16(IDS_BROWSEOKAY_EXPLORE_SPACES));
  }

  void Rebuild() {
    RemoveAllChildViews();
    auto* title = AddChildView(std::make_unique<views::Label>(
        l10n_util::GetStringUTF16(IDS_BROWSEOKAY_EXPLORE_SPACES)));
    title->SetEnabledColor(SK_ColorWHITE);
    title->SetHorizontalAlignment(gfx::ALIGN_LEFT);
    title->SetBackgroundColor(kPanelFill);
    auto* body = AddChildView(std::make_unique<views::Label>(
        l10n_util::GetStringUTF16(IDS_BROWSEOKAY_EXPLORE_SPACES_BODY)));
    body->SetEnabledColor(kMuted);
    body->SetHorizontalAlignment(gfx::ALIGN_LEFT);
    body->SetBackgroundColor(kPanelFill);
    body->SetMultiLine(true);
    body->SetPreferredSize(gfx::Size(kPanelWidth - 24, 36));

    auto* plus = AddChildView(std::make_unique<views::LabelButton>(
        base::BindRepeating(&SpaceOverviewContents::CreateSpace,
                            base::Unretained(this)),
        u"+"));
    plus->SetTooltipText(
        l10n_util::GetStringUTF16(IDS_BROWSEOKAY_USE_PLUS));
    plus->GetViewAccessibility().SetName(
        l10n_util::GetStringUTF16(IDS_BROWSEOKAY_USE_PLUS));
    plus->SetEnabledTextColors(SK_ColorWHITE);

    for (const SpaceCardSnapshot& card :
         SpaceService::GetInstance()->SpaceCardSnapshots()) {
      std::u16string name = base::UTF8ToUTF16(card.name);
      if (name.empty()) {
        name = l10n_util::GetStringUTF16(IDS_BROWSEOKAY_UNTITLED_TASK);
      }
      if (card.pinned) {
        name = u"📌 " + name;
      }
      if (!card.window_open) {
        name = u"○ " + name;
      }
      const std::u16string status = StatusText(card.task_status);
      const bool glow = card.task_status == TaskStatus::kRunning;
      const int id = card.id;
      auto* row = AddChildView(std::make_unique<views::View>());
      auto* row_layout =
          row->SetLayoutManager(std::make_unique<views::BoxLayout>(
              views::BoxLayout::Orientation::kHorizontal, gfx::Insets(), 4));
      row_layout->set_cross_axis_alignment(
          views::BoxLayout::CrossAxisAlignment::kCenter);
      auto* card_view = row->AddChildView(std::make_unique<SpaceCardView>(
          id, name, status, glow,
          base::BindRepeating(&SpaceOverviewContents::OpenCard,
                              base::Unretained(this), id)));
      row_layout->SetFlexForView(card_view, 1);
      auto* pin = row->AddChildView(std::make_unique<views::LabelButton>(
          base::BindRepeating(&SpaceOverviewContents::TogglePin,
                              base::Unretained(this), id, !card.pinned),
          card.pinned ? u"Unpin" : u"Pin"));
      pin->SetEnabledTextColors(SK_ColorWHITE);
      pin->GetViewAccessibility().SetName(card.pinned ? u"Unpin" : u"Pin");
    }
    gfx::Size size = GetPreferredSize();
    size.set_width(kPanelWidth);
    if (size.height() < 120) {
      size.set_height(120);
    }
    SetPreferredSize(size);
    if (views::Widget* widget = GetWidget()) {
      gfx::Rect bounds = widget->GetWindowBoundsInScreen();
      bounds.set_size(size);
      widget->SetBounds(bounds);
    }
  }

 private:
  void CreateSpace() {
    Profile* profile = browser_ ? browser_->GetProfile() : nullptr;
    if (profile) {
      profile = profile->GetOriginalProfile();
    }
    SpaceService::GetInstance()->CreateUserSpace(profile);
    Rebuild();
  }

  void OpenCard(int space_id) {
    SpaceService::GetInstance()->ShowSpace(space_id);
    if (views::Widget* widget = GetWidget()) {
      widget->Close();
    }
  }

  void TogglePin(int space_id, bool pinned) {
    SpaceService::GetInstance()->SetSpacePinned(space_id, pinned);
    Rebuild();
  }

  raw_ptr<BrowserWindowInterface> browser_;
};

BEGIN_METADATA(SpaceOverviewContents)
END_METADATA

class SpaceOverviewButton : public views::LabelButton,
                            public views::WidgetObserver {
  METADATA_HEADER(SpaceOverviewButton, views::LabelButton)

 public:
  explicit SpaceOverviewButton(BrowserWindowInterface* browser)
      : LabelButton(base::BindRepeating(&SpaceOverviewButton::Toggle,
                                        base::Unretained(this)),
                    l10n_util::GetStringUTF16(IDS_BROWSEOKAY_SPACES)),
        browser_(browser) {
    const std::u16string tip =
        l10n_util::GetStringUTF16(IDS_BROWSEOKAY_OPEN_WORKSPACE);
    SetTooltipText(tip);
    GetViewAccessibility().SetName(tip);
    // Painted on its own layer beside the new-tab button. Subpixel text
    // samples that layer and aborts unless the layer is opaque.
    SetTextSubpixelRenderingEnabled(false);
  }

  ~SpaceOverviewButton() override {
    if (panel_) {
      panel_->RemoveObserver(this);
      panel_ = nullptr;
    }
  }

  void OnWidgetDestroying(views::Widget* widget) override {
    if (widget == panel_) {
      widget->RemoveObserver(this);
      panel_ = nullptr;
    }
  }

 private:
  void Toggle() {
    if (panel_ && !panel_->IsClosed()) {
      panel_->Close();
      return;
    }
    auto contents = std::make_unique<SpaceOverviewContents>(browser_);
    SpaceOverviewContents* raw = contents.get();
    raw->Rebuild();
    const gfx::Size size = raw->GetPreferredSize();
    const gfx::Rect anchor = GetBoundsInScreen();
    auto* widget = new views::Widget();
    views::Widget::InitParams params(
        views::Widget::InitParams::NATIVE_WIDGET_OWNS_WIDGET,
        views::Widget::InitParams::TYPE_POPUP);
    params.bounds = gfx::Rect(anchor.x(), anchor.bottom() + 6, size.width(),
                              size.height());
    params.activatable = views::Widget::InitParams::Activatable::kYes;
    params.shadow_type = views::Widget::InitParams::ShadowType::kDefault;
    if (views::Widget* host = GetWidget()) {
      params.parent = host->GetNativeView();
    }
    widget->Init(std::move(params));
    widget->SetContentsView(std::move(contents));
    widget->AddObserver(this);
    panel_ = widget;
    widget->Show();
  }

  raw_ptr<BrowserWindowInterface> browser_;
  raw_ptr<views::Widget> panel_ = nullptr;
};

BEGIN_METADATA(SpaceOverviewButton)
END_METADATA

class AgentConnectionButton : public views::LabelButton {
  METADATA_HEADER(AgentConnectionButton, views::LabelButton)

 public:
  AgentConnectionButton()
      : LabelButton(
            base::BindRepeating([] {
              BrowseokayAgentService::GetInstance()->DisconnectAllAgents();
            }),
            l10n_util::GetStringUTF16(IDS_BROWSEOKAY_AGENT_CONNECTED)) {
    const std::u16string name =
        l10n_util::GetStringUTF16(IDS_BROWSEOKAY_AGENT_CONNECTED);
    SetTooltipText(
        l10n_util::GetStringUTF16(IDS_BROWSEOKAY_DISCONNECT_AGENTS));
    GetViewAccessibility().SetName(name);
    SetEnabledTextColors(kGlow);
    subscription_ =
        BrowseokayAgentService::GetInstance()->AddConnectionCountCallback(
            base::BindRepeating(&AgentConnectionButton::ApplyCount,
                                base::Unretained(this)));
    ApplyCount(BrowseokayAgentService::GetInstance()->connection_count());
  }

 private:
  void ApplyCount(int count) {
    SetVisible(count > 0);
    if (parent()) {
      parent()->InvalidateLayout();
    }
  }

  base::CallbackListSubscription subscription_;
};

BEGIN_METADATA(AgentConnectionButton)
END_METADATA

std::unique_ptr<views::View> CreateSpaceOverviewButton(
    BrowserWindowInterface* browser) {
  return std::make_unique<SpaceOverviewButton>(browser);
}

std::unique_ptr<views::View> CreateAgentConnectionButton() {
  return std::make_unique<AgentConnectionButton>();
}

namespace {

DEFINE_LOCAL_ELEMENT_IDENTIFIER_VALUE(kSpaceNameFieldId);

class AskSidebarButton : public views::LabelButton {
  METADATA_HEADER(AskSidebarButton, views::LabelButton)

 public:
  explicit AskSidebarButton(BrowserWindowInterface* browser)
      : LabelButton(base::BindRepeating(&AskSidebarButton::Toggle,
                                        base::Unretained(this)),
                    l10n_util::GetStringUTF16(IDS_BROWSEOKAY_ASK)),
        browser_(browser) {
    GetViewAccessibility().SetName(
        l10n_util::GetStringUTF16(IDS_BROWSEOKAY_ASK));
    SetTextSubpixelRenderingEnabled(false);
    ApplyVisible();
  }

 private:
  void Toggle() { ToggleAskSidebar(browser_); ApplyVisible(); }

  void ApplyVisible() {
    SetEnabledTextColors(AskSidebarVisible() ? kGlow : SK_ColorWHITE);
  }

  raw_ptr<BrowserWindowInterface> browser_;
};

BEGIN_METADATA(AskSidebarButton)
END_METADATA

views::Widget* g_ask_panel = nullptr;

void CloseAskPanel() {
  if (g_ask_panel && !g_ask_panel->IsClosed()) {
    g_ask_panel->Close();
  }
  g_ask_panel = nullptr;
}

}  // namespace

void ShowSpaceOverview(BrowserWindowInterface* browser) {
  if (!browser) {
    return;
  }
  // Reuse the same popup the toolbar Spaces button builds.
  auto contents = std::make_unique<SpaceOverviewContents>(browser);
  SpaceOverviewContents* raw = contents.get();
  raw->Rebuild();
  const gfx::Size size = raw->GetPreferredSize();
  auto* widget = new views::Widget();
  views::Widget::InitParams params(
      views::Widget::InitParams::NATIVE_WIDGET_OWNS_WIDGET,
      views::Widget::InitParams::TYPE_POPUP);
  params.bounds = gfx::Rect(80, 80, size.width(), size.height());
  params.activatable = views::Widget::InitParams::Activatable::kYes;
  params.shadow_type = views::Widget::InitParams::ShadowType::kDefault;
  widget->Init(std::move(params));
  widget->SetContentsView(std::move(contents));
  widget->Show();
}

void ShowNameSpacePrompt(BrowserWindowInterface* browser) {
  Space* space =
      browser ? SpaceService::GetInstance()->FindSpaceByBrowser(browser)
              : nullptr;
  if (!space) {
    return;
  }
  const int space_id = space->id();
  ui::DialogModel::Builder dialog_builder;
  std::unique_ptr<ui::DialogModel> dialog =
      dialog_builder.SetInternalName("BrowseokayNameSpace")
          .SetTitle(l10n_util::GetStringUTF16(IDS_BROWSEOKAY_NAME_THIS_SPACE))
          .AddOkButton(base::BindOnce(
              [](int space_id, ui::DialogModel* model) {
                SpaceService::GetInstance()->RenameSpace(
                    space_id,
                    base::UTF16ToUTF8(
                        model->GetTextfieldByUniqueId(kSpaceNameFieldId)
                            ->text()));
              },
              space_id, dialog_builder.model()))
          .AddCancelButton(base::DoNothing())
          .AddTextfield(
              kSpaceNameFieldId, std::u16string(),
              base::UTF8ToUTF16(space->name()),
              ui::DialogModelTextfield::Params().SetAccessibleName(
                  l10n_util::GetStringUTF16(IDS_BROWSEOKAY_NAME_THIS_SPACE)))
          .SetInitiallyFocusedField(kSpaceNameFieldId)
          .Build();
  chrome::ShowBrowserModal(browser, std::move(dialog));
}

void ToggleAskSidebar(BrowserWindowInterface* browser) {
  const bool next = !AskSidebarVisible();
  SetAskSidebarVisible(next);
  if (!next) {
    CloseAskPanel();
    return;
  }
  if (!browser) {
    return;
  }
  CloseAskPanel();
  auto* body = new views::View();
  body->SetBackground(views::CreateSolidBackground(kPanelFill));
  auto* layout = body->SetLayoutManager(std::make_unique<views::BoxLayout>(
      views::BoxLayout::Orientation::kVertical, gfx::Insets(16), 8));
  layout->set_cross_axis_alignment(
      views::BoxLayout::CrossAxisAlignment::kStretch);
  auto* title = body->AddChildView(std::make_unique<views::Label>(
      l10n_util::GetStringUTF16(IDS_BROWSEOKAY_ASK)));
  title->SetEnabledColor(SK_ColorWHITE);
  title->SetBackgroundColor(kPanelFill);
  auto* hint = body->AddChildView(std::make_unique<views::Label>(
      l10n_util::GetStringUTF16(IDS_BROWSEOKAY_ASK_SIDEBAR_BODY)));
  hint->SetEnabledColor(kMuted);
  hint->SetBackgroundColor(kPanelFill);
  hint->SetMultiLine(true);
  hint->SetPreferredSize(gfx::Size(260, 64));
  body->SetPreferredSize(gfx::Size(280, 140));

  auto* widget = new views::Widget();
  views::Widget::InitParams params(
      views::Widget::InitParams::NATIVE_WIDGET_OWNS_WIDGET,
      views::Widget::InitParams::TYPE_POPUP);
  params.bounds = gfx::Rect(40, 120, 280, 140);
  params.activatable = views::Widget::InitParams::Activatable::kYes;
  params.shadow_type = views::Widget::InitParams::ShadowType::kDefault;
  widget->Init(std::move(params));
  widget->SetContentsView(body);
  g_ask_panel = widget;
  widget->Show();
}

std::unique_ptr<views::View> CreateAskSidebarButton(
    BrowserWindowInterface* browser) {
  return std::make_unique<AskSidebarButton>(browser);
}

}  // namespace browseokay
