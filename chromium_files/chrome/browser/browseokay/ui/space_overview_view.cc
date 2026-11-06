// Copyright 2026 Okayok AI
// Full-page Space overview, aligned with ego lite 0.6.2.7's user screenshot.
//
// Round 2 additions: live card thumbnails (SpaceService::CaptureThumbnail),
// scrolling grid, right-click card menu (pin / show / rename / close),
// keyboard navigation and a clickable ⌥S hint (SpaceService::CycleSpace).
//
// The overview is a separate views::Widget opened over the same window rect.
// ego replaces the window content instead; that needs BrowserView/WebUI changes
// outside chrome/browser/browseokay/ui.

#include "chrome/browser/browseokay/ui/space_overview_view.h"

#include <algorithm>
#include <map>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "base/command_line.h"
#include "base/environment.h"
#include "base/functional/bind.h"
#include "base/functional/callback_helpers.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/utf_string_conversions.h"
#include "base/task/single_thread_task_runner.h"
#include "base/time/time.h"
#include "base/timer/timer.h"
#include "cc/paint/paint_flags.h"
#include "cc/paint/paint_shader.h"
#include "chrome/browser/browseokay/browseokay_agent_service.h"
#include "chrome/browser/browseokay/shell/local_shell.h"
#include "chrome/browser/browseokay/space/space.h"
#include "chrome/browser/browseokay/space/space_service.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/dialogs/browser_dialogs.h"
#include "chrome/grit/generated_resources.h"
#include "third_party/skia/include/core/SkBitmap.h"
#include "third_party/skia/include/core/SkColor.h"
#include "third_party/skia/include/core/SkPoint.h"
#include "third_party/skia/include/core/SkRRect.h"
#include "third_party/skia/include/core/SkRect.h"
#include "third_party/skia/include/core/SkShader.h"
#include "third_party/skia/include/core/SkTileMode.h"
#include "ui/accessibility/ax_enums.mojom.h"
#include "ui/base/base_window.h"
#include "ui/base/interaction/element_identifier.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/base/models/dialog_model.h"
#include "ui/base/models/menu_model.h"
#include "ui/base/models/menu_separator_types.h"
#include "ui/base/mojom/dialog_button.mojom.h"
#include "ui/base/mojom/menu_source_type.mojom.h"
#include "ui/events/event.h"
#include "ui/events/keycodes/keyboard_codes.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/font.h"
#include "ui/gfx/font_list.h"
#include "ui/gfx/geometry/insets.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/gfx/image/image_skia.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/background.h"
#include "ui/views/border.h"
#include "ui/views/controls/button/button.h"
#include "ui/views/controls/button/label_button.h"
#include "ui/views/controls/label.h"
#include "ui/views/controls/menu/menu_runner.h"
#include "ui/views/controls/scroll_view.h"
#include "ui/views/controls/textfield/textfield.h"
#include "ui/views/layout/box_layout.h"
#include "ui/views/view.h"
#include "ui/views/widget/widget.h"
#include "ui/views/widget/widget_observer.h"
#include "ui/views/window/dialog_delegate.h"

namespace browseokay {
namespace {

// ego 0.6.2.7 overview palette, sampled from the user screenshot.
constexpr SkColor kPageFill = SkColorSetRGB(0xF5, 0xF5, 0xF7);
constexpr SkColor kThumbFillTop = SkColorSetRGB(0xDD, 0xE9, 0xFB);
constexpr SkColor kThumbFillBottom = SkColorSetRGB(0xF5, 0xF8, 0xFD);
constexpr SkColor kThumbBorder = SkColorSetRGB(0xE1, 0xE3, 0xE8);
constexpr SkColor kThumbLetter = SkColorSetRGB(0xA9, 0xC4, 0xE8);
constexpr SkColor kTextDark = SkColorSetRGB(0x1F, 0x20, 0x22);
constexpr SkColor kTextMuted = SkColorSetRGB(0x9A, 0xA0, 0xA6);
constexpr SkColor kRunningBlue = SkColorSetRGB(0x1A, 0x73, 0xE8);
constexpr SkColor kSelectBlue = SkColorSetRGB(0x1A, 0x73, 0xE8);
constexpr SkColor kNewCardFill = SkColorSetRGB(0xEC, 0xED, 0xEF);
constexpr SkColor kBadgeFill = SK_ColorWHITE;
constexpr SkColor kBadgeBorder = SkColorSetRGB(0xE8, 0xE8, 0xEA);

// 4 columns with a 24 dip gutter matches ego's 2504 px capture at 2x.
constexpr int kGridColumns = 4;
constexpr int kGridMargin = 36;
constexpr int kGridGap = 24;
constexpr int kRowGap = 24;
constexpr int kCaptionHeight = 26;
constexpr int kCardTextGap = 6;
constexpr int kHeaderHeight = 64;
constexpr int kHintHeight = 72;
constexpr int kBadgeWidth = 46;
constexpr int kBadgeHeight = 32;

// Live thumbnails: capture this many logical pixels, refresh this often while
// the overview is visible, and cap how many cards we pull per tick.
constexpr int kThumbnailWidth = 640;
constexpr int kThumbnailHeight = 400;
constexpr base::TimeDelta kThumbnailRefreshInterval = base::Seconds(3);
constexpr size_t kThumbnailMaxPerTick = 12;

// Acceptance hook: --browseokay-show-space-overview opens the full-page Space
// Manager once the first window builds its tab strip, so the capture harness
// does not need a keyboard/menu round trip.
bool g_overview_switch_fired = false;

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

SkColor StatusColor(TaskStatus status) {
  switch (status) {
    case TaskStatus::kRunning:
      return kRunningBlue;
    case TaskStatus::kNeedAction:
      return SkColorSetRGB(0xD9, 0x7A, 0x00);
    case TaskStatus::kDone:
      return SkColorSetRGB(0x1E, 0x8E, 0x3E);
    case TaskStatus::kFailed:
      return SkColorSetRGB(0xD9, 0x30, 0x25);
    case TaskStatus::kNone:
      return kTextMuted;
  }
}

// ego shows the macOS account name at the right edge of every card.
std::u16string LocalUserName() {
  auto env = base::Environment::Create();
  std::optional<std::string> user = env->GetVar("USER");
  if (!user || user->empty()) {
    return std::u16string();
  }
  return base::UTF8ToUTF16(*user);
}

// Clickable hint row: ego's floating "hold ⌥ then press S" pill. Clicking it
// cycles to the next Space window (the ⌥S accelerator itself is a browser
// command, IDC_BROWSEOKAY_NEXT_SPACE).
class HintBar : public views::Button {
  METADATA_HEADER(HintBar, views::Button)

 public:
  explicit HintBar(views::Button::PressedCallback callback)
      : Button(std::move(callback)) {
    SetBackground(views::CreateRoundedRectBackground(SK_ColorWHITE, 12));
    SetBorder(views::CreateRoundedRectBorder(1, 12, kBadgeBorder));
    SetPreferredSize(gfx::Size(420, 40));
    auto* layout = SetLayoutManager(std::make_unique<views::BoxLayout>(
        views::BoxLayout::Orientation::kHorizontal, gfx::Insets::VH(0, 18),
        8));
    layout->set_main_axis_alignment(
        views::BoxLayout::MainAxisAlignment::kCenter);
    layout->set_cross_axis_alignment(
        views::BoxLayout::CrossAxisAlignment::kCenter);
    auto* keys = AddChildView(std::make_unique<views::Label>(u"\u2328"));
    keys->SetEnabledColor(kTextMuted);
    keys->SetAutoColorReadabilityEnabled(false);
    auto* hint = AddChildView(std::make_unique<views::Label>(
        l10n_util::GetStringUTF16(IDS_BROWSEOKAY_SWITCH_SPACES_HINT)));
    hint->SetEnabledColor(SkColorSetRGB(0x5F, 0x63, 0x68));
    hint->SetAutoColorReadabilityEnabled(false);
    hint->SetFontList(gfx::FontList().DeriveWithSizeDelta(-1));
    const std::u16string tip =
        l10n_util::GetStringUTF16(IDS_BROWSEOKAY_NEXT_SPACE);
    SetTooltipText(tip);
    GetViewAccessibility().SetName(tip);
  }
};

BEGIN_METADATA(HintBar)
END_METADATA

// Live page thumbnail with the placeholder underneath. Live thumbnails come
// from SpaceService::CaptureThumbnail on the UI thread; an empty bitmap keeps
// the gradient/initial placeholder.
class ThumbnailView : public views::View {
  METADATA_HEADER(ThumbnailView, views::View)

 public:
  ThumbnailView(const std::u16string& name, bool selected)
      : selected_(selected) {
    SetCanProcessEventsWithinSubtree(false);
    auto* layout = SetLayoutManager(std::make_unique<views::BoxLayout>(
        views::BoxLayout::Orientation::kVertical));
    layout->set_main_axis_alignment(views::BoxLayout::MainAxisAlignment::kCenter);
    layout->set_cross_axis_alignment(
        views::BoxLayout::CrossAxisAlignment::kCenter);
    if (!name.empty()) {
      letter_ = AddChildView(std::make_unique<views::Label>(name.substr(0, 1)));
      letter_->SetEnabledColor(kThumbLetter);
      letter_->SetAutoColorReadabilityEnabled(false);
      letter_->SetFontList(gfx::FontList()
                              .DeriveWithSizeDelta(18)
                              .DeriveWithWeight(gfx::Font::Weight::SEMIBOLD));
    }
  }

  void SetSelected(bool selected) {
    if (selected_ == selected) {
      return;
    }
    selected_ = selected;
    SchedulePaint();
  }

  void SetThumbnail(const SkBitmap& bitmap) {
    if (bitmap.drawsNothing()) {
      return;
    }
    bitmap_ = bitmap;
    if (letter_) {
      letter_->SetVisible(false);
    }
    SchedulePaint();
  }

  void OnPaint(gfx::Canvas* canvas) override {
    const gfx::Rect bounds = GetLocalBounds();
    if (bounds.IsEmpty()) {
      return;
    }
    cc::PaintFlags fill;
    fill.setAntiAlias(true);
    fill.setStyle(cc::PaintFlags::kFill_Style);
    fill.setColor(SK_ColorWHITE);
    canvas->DrawRoundRect(gfx::RectF(bounds), 8.f, fill);

    gfx::RectF inner(bounds);
    inner.Inset(1.f);
    const SkRect inner_rect = SkRect::MakeXYWH(
        inner.x(), inner.y(), inner.width(), inner.height());
    const SkRRect inner_rrect = SkRRect::MakeRectXY(inner_rect, 7.f, 7.f);
    if (bitmap_.drawsNothing()) {
      const SkPoint points[2] = {SkPoint::Make(inner.x(), inner.y()),
                                 SkPoint::Make(inner.x(), inner.bottom())};
      const SkColor4f colors[2] = {SkColor4f::FromColor(kThumbFillTop),
                                   SkColor4f::FromColor(kThumbFillBottom)};
      cc::PaintFlags inner_fill;
      inner_fill.setAntiAlias(true);
      inner_fill.setShader(cc::PaintShader::MakeLinearGradient(
          points, colors, /*pos=*/nullptr, 2, SkTileMode::kClamp));
      canvas->DrawRoundRect(inner, 7.f, inner_fill);
    } else {
      canvas->Save();
      canvas->sk_canvas()->clipRRect(inner_rrect, /*do_anti_alias=*/true);
      const gfx::ImageSkia image = gfx::ImageSkia::CreateFrom1xBitmap(bitmap_);
      canvas->DrawImageInt(image, 0, 0, image.width(), image.height(),
                           static_cast<int>(inner.x()),
                           static_cast<int>(inner.y()),
                           static_cast<int>(inner.width()),
                           static_cast<int>(inner.height()),
                           /*filter=*/true);
      canvas->Restore();
    }

    cc::PaintFlags border;
    border.setAntiAlias(true);
    border.setStyle(cc::PaintFlags::kStroke_Style);
    border.setStrokeWidth(selected_ ? 2.f : 1.f);
    border.setColor(selected_ ? kSelectBlue : kThumbBorder);
    canvas->DrawRoundRect(gfx::RectF(bounds), 8.f, border);
  }

 private:
  bool selected_ = false;
  SkBitmap bitmap_;
  raw_ptr<views::Label> letter_ = nullptr;
};

BEGIN_METADATA(ThumbnailView)
END_METADATA

using CardMenuCallback = base::RepeatingCallback<void(int, const gfx::Point&)>;

class SpaceCardView : public views::Button {
  METADATA_HEADER(SpaceCardView, views::Button)

 public:
  SpaceCardView(int space_id,
                const std::u16string& name,
                TaskStatus status,
                bool selected,
                const std::u16string& user,
                CardMenuCallback menu_callback,
                views::Button::PressedCallback callback)
      : Button(std::move(callback)),
        space_id_(space_id),
        menu_callback_(std::move(menu_callback)) {
    SetBackground(nullptr);
    auto* layout = SetLayoutManager(std::make_unique<views::BoxLayout>(
        views::BoxLayout::Orientation::kVertical, gfx::Insets(), kCardTextGap));
    layout->set_cross_axis_alignment(
        views::BoxLayout::CrossAxisAlignment::kStretch);

    thumb_ = AddChildView(std::make_unique<ThumbnailView>(name, selected));
    thumb_->SetPreferredSize(gfx::Size(10, 10));
    layout->SetFlexForView(thumb_, 1);

    auto* caption = AddChildView(std::make_unique<views::View>());
    caption->SetPreferredSize(gfx::Size(0, kCaptionHeight));
    auto* row = caption->SetLayoutManager(std::make_unique<views::BoxLayout>(
        views::BoxLayout::Orientation::kHorizontal, gfx::Insets::VH(0, 4), 6));
    row->set_cross_axis_alignment(
        views::BoxLayout::CrossAxisAlignment::kCenter);

    const std::u16string state = StatusText(status);
    if (!state.empty()) {
      auto* status_label =
          caption->AddChildView(std::make_unique<views::Label>(state));
      status_label->SetEnabledColor(StatusColor(status));
      status_label->SetAutoColorReadabilityEnabled(false);
      status_label->SetFontList(gfx::FontList().DeriveWithSizeDelta(-2));
    }
    auto* name_label = caption->AddChildView(
        std::make_unique<views::Label>(name.empty()
                                           ? l10n_util::GetStringUTF16(
                                                 IDS_BROWSEOKAY_UNTITLED_TASK)
                                           : name));
    name_label->SetEnabledColor(kTextDark);
    name_label->SetAutoColorReadabilityEnabled(false);
    name_label->SetHorizontalAlignment(gfx::ALIGN_LEFT);
    name_label->SetElideBehavior(gfx::ELIDE_TAIL);
    name_label->SetFontList(
        gfx::FontList().DeriveWithSizeDelta(-1).DeriveWithWeight(
            gfx::Font::Weight::MEDIUM));
    row->SetFlexForView(name_label, 1);
    if (!user.empty()) {
      auto* user_label =
          caption->AddChildView(std::make_unique<views::Label>(user));
      user_label->SetEnabledColor(kTextMuted);
      user_label->SetAutoColorReadabilityEnabled(false);
      user_label->SetFontList(gfx::FontList().DeriveWithSizeDelta(-2));
    }

    std::u16string accessible = name;
    if (!state.empty()) {
      accessible.append(u" ");
      accessible.append(state);
    }
    GetViewAccessibility().SetName(accessible);
  }

  int space_id() const { return space_id_; }

  void SetSelected(bool selected) {
    if (thumb_) {
      thumb_->SetSelected(selected);
    }
  }

  void SetThumbnail(const SkBitmap& bitmap) {
    if (thumb_) {
      thumb_->SetThumbnail(bitmap);
    }
  }

 protected:
  bool OnMousePressed(const ui::MouseEvent& event) override {
    if (event.IsOnlyRightMouseButton() && menu_callback_) {
      gfx::Point screen_point = event.location();
      views::View::ConvertPointToScreen(this, &screen_point);
      menu_callback_.Run(space_id_, screen_point);
      return true;
    }
    return Button::OnMousePressed(event);
  }

 private:
  int space_id_ = -1;
  CardMenuCallback menu_callback_;
  raw_ptr<ThumbnailView> thumb_ = nullptr;
};

BEGIN_METADATA(SpaceCardView)
END_METADATA

class NewSpaceCardView : public views::Button {
  METADATA_HEADER(NewSpaceCardView, views::Button)

 public:
  explicit NewSpaceCardView(views::Button::PressedCallback callback)
      : Button(std::move(callback)) {
    SetBackground(views::CreateRoundedRectBackground(kNewCardFill, 8));
    auto* layout = SetLayoutManager(std::make_unique<views::BoxLayout>(
        views::BoxLayout::Orientation::kVertical));
    layout->set_main_axis_alignment(views::BoxLayout::MainAxisAlignment::kCenter);
    layout->set_cross_axis_alignment(
        views::BoxLayout::CrossAxisAlignment::kCenter);
    auto* plus = AddChildView(std::make_unique<views::Label>(u"+"));
    plus->SetEnabledColor(SkColorSetRGB(0xB4, 0xB7, 0xBC));
    plus->SetFontList(gfx::FontList().DeriveWithSizeDelta(18));
    const std::u16string tip =
        l10n_util::GetStringUTF16(IDS_BROWSEOKAY_USE_PLUS);
    SetTooltipText(tip);
    GetViewAccessibility().SetName(tip);
  }
};

BEGIN_METADATA(NewSpaceCardView)
END_METADATA

// Manual 4-column grid inside a ScrollView. The grid reports its height for the
// current width so the scroll range follows the window size.
class SpaceGrid : public views::View {
  METADATA_HEADER(SpaceGrid, views::View)

 public:
  SpaceGrid() = default;

  void Rebuild(std::vector<SpaceCardSnapshot> cards,
               int selected_index,
               base::RepeatingCallback<void(int)> open_card,
               CardMenuCallback menu_callback,
               base::RepeatingCallback<void()> create_space) {
    RemoveAllChildViews();
    cards_ = std::move(cards);
    ids_.clear();
    selected_index_ = selected_index;
    const std::u16string user = LocalUserName();
    for (size_t i = 0; i < cards_.size(); ++i) {
      const SpaceCardSnapshot& card = cards_[i];
      const std::u16string name = base::UTF8ToUTF16(card.name);
      ids_.push_back(card.id);
      AddChildView(std::make_unique<SpaceCardView>(
          card.id, name, card.task_status, static_cast<int>(i) == selected_index,
          user, menu_callback, base::BindRepeating(open_card, card.id)));
    }
    AddChildView(std::make_unique<NewSpaceCardView>(std::move(create_space)));
    UpdatePreferredHeight();
    InvalidateLayout();
  }

  int card_count() const { return static_cast<int>(ids_.size()); }

  int id_at(int index) const {
    if (index < 0 || index >= static_cast<int>(ids_.size())) {
      return -1;
    }
    return ids_[index];
  }

  void SetSelectedIndex(int index) {
    if (index < 0 || index >= static_cast<int>(ids_.size())) {
      return;
    }
    if (selected_index_ == index) {
      return;
    }
    if (selected_index_ >= 0 &&
        selected_index_ < static_cast<int>(children().size())) {
      if (auto* card = static_cast<SpaceCardView*>(
              children()[selected_index_])) {
        card->SetSelected(false);
      }
    }
    selected_index_ = index;
    if (auto* card = static_cast<SpaceCardView*>(children()[selected_index_])) {
      card->SetSelected(true);
    }
  }

  int selected_index() const { return selected_index_; }

  void SetThumbnail(int space_id, const SkBitmap& bitmap) {
    for (size_t i = 0; i < ids_.size() && i < children().size(); ++i) {
      if (ids_[i] != space_id) {
        continue;
      }
      if (auto* card = static_cast<SpaceCardView*>(children()[i])) {
        card->SetThumbnail(bitmap);
      }
      return;
    }
  }

  void Layout(PassKey) override {
    const int total_width = width();
    if (total_width <= 2 * kGridMargin) {
      return;
    }
    const int available = total_width - 2 * kGridMargin;
    const int column_width =
        std::max(120, (available - (kGridColumns - 1) * kGridGap) /
                          kGridColumns);
    const int thumb_height = column_width * 10 / 16;
    const size_t count = children().size();
    for (size_t i = 0; i < count; ++i) {
      const int column = static_cast<int>(i) % kGridColumns;
      const int row_index = static_cast<int>(i) / kGridColumns;
      const int x = kGridMargin + column * (column_width + kGridGap);
      const int y = row_index * (thumb_height + kCardTextGap +
                                 kCaptionHeight + kRowGap);
      const bool is_new_card = i + 1 == count;
      const int height =
          is_new_card ? thumb_height
                      : thumb_height + kCardTextGap + kCaptionHeight;
      children()[i]->SetBounds(x, y, column_width, height);
    }
  }

  int RowHeightForWidth(int total_width) const {
    if (total_width <= 2 * kGridMargin) {
      return 0;
    }
    const int available = total_width - 2 * kGridMargin;
    const int column_width =
        std::max(120, (available - (kGridColumns - 1) * kGridGap) /
                          kGridColumns);
    const int thumb_height = column_width * 10 / 16;
    return thumb_height + kCardTextGap + kCaptionHeight + kRowGap;
  }

  void UpdatePreferredHeight() {
    const int rows = cards_.empty()
                         ? 0
                         : (static_cast<int>(cards_.size()) + kGridColumns - 1) /
                               kGridColumns;
    const int width = std::max(parent() ? parent()->width() : 0,
                               kGridColumns * 120 + 2 * kGridMargin);
    const int row_height = RowHeightForWidth(width);
    const int height = rows == 0 ? row_height : rows * row_height;
    SetPreferredSize(gfx::Size(0, std::max(height, 120)));
  }

  void EnsureSelectedVisible() {
    if (selected_index_ < 0 ||
        selected_index_ >= static_cast<int>(children().size())) {
      return;
    }
    ScrollRectToVisible(children()[selected_index_]->bounds());
  }

 private:
  std::vector<SpaceCardSnapshot> cards_;
  std::vector<int> ids_;
  int selected_index_ = -1;
};

BEGIN_METADATA(SpaceGrid)
END_METADATA

class OverviewHeader : public views::View {
  METADATA_HEADER(OverviewHeader, views::View)

 public:
  explicit OverviewHeader(views::Button::PressedCallback close_callback) {
    SetPreferredSize(gfx::Size(0, kHeaderHeight));
    title_ = AddChildView(std::make_unique<views::Label>(u""));
    title_->SetEnabledColor(kTextDark);
    title_->SetAutoColorReadabilityEnabled(false);
    title_->SetHorizontalAlignment(gfx::ALIGN_CENTER);
    title_->SetFontList(
        gfx::FontList().DeriveWithSizeDelta(2).DeriveWithWeight(
            gfx::Font::Weight::MEDIUM));

    badge_ = AddChildView(std::make_unique<views::View>());
    badge_->SetBackground(views::CreateRoundedRectBackground(kBadgeFill, 10));
    badge_->SetBorder(views::CreateRoundedRectBorder(1, 10, kBadgeBorder));
    auto* badge_layout = badge_->SetLayoutManager(
        std::make_unique<views::BoxLayout>(
            views::BoxLayout::Orientation::kHorizontal));
    badge_layout->set_main_axis_alignment(
        views::BoxLayout::MainAxisAlignment::kCenter);
    badge_layout->set_cross_axis_alignment(
        views::BoxLayout::CrossAxisAlignment::kCenter);
    badge_count_ = badge_->AddChildView(std::make_unique<views::Label>(u""));
    badge_count_->SetEnabledColor(kTextMuted);
    badge_count_->SetAutoColorReadabilityEnabled(false);
    badge_count_->SetFontList(gfx::FontList().DeriveWithSizeDelta(-1));

    // ego's capture uses the native traffic lights; this window is a frameless
    // popup, so the header carries an explicit close control instead.
    close_ = AddChildView(std::make_unique<views::LabelButton>(
        std::move(close_callback), u"\u2715"));
    close_->SetEnabledTextColors(kTextMuted);
    close_->SetBorder(views::CreateEmptyBorder(gfx::Insets::VH(0, 10)));
    close_->SetTooltipText(u"Close");
    close_->GetViewAccessibility().SetName(u"Close");
  }

  void Update(size_t space_count, int running_count) {
    // ego's title is "<N> Spaces ⌄". Chinese reads "N 空间" (no measure word
    // here); the count badge carries the running-task count, matching the
    // screenshot's "2" with two 运行中 cards.
    title_->SetText(base::NumberToString16(space_count) + u" " +
                    l10n_util::GetStringUTF16(IDS_BROWSEOKAY_SPACES) +
                    u" \u2304");
    badge_->SetVisible(running_count > 0);
    badge_count_->SetText(base::NumberToString16(running_count));
    InvalidateLayout();
  }

  void Layout(PassKey) override {
    const int total_width = width();
    const gfx::Size title_size = title_->GetPreferredSize();
    const int title_width = std::min(title_size.width(), total_width - 200);
    title_->SetBounds((total_width - title_width) / 2,
                      (height() - title_size.height()) / 2, title_width,
                      title_size.height());
    const gfx::Size close_size = close_->GetPreferredSize();
    close_->SetBounds(total_width - 20 - close_size.width(),
                      (height() - close_size.height()) / 2, close_size.width(),
                      close_size.height());
    badge_->SetBounds(total_width - 20 - close_size.width() - 10 - kBadgeWidth,
                      (height() - kBadgeHeight) / 2, kBadgeWidth, kBadgeHeight);
  }

 private:
  raw_ptr<views::Label> title_ = nullptr;
  raw_ptr<views::View> badge_ = nullptr;
  raw_ptr<views::Label> badge_count_ = nullptr;
  raw_ptr<views::LabelButton> close_ = nullptr;
};

BEGIN_METADATA(OverviewHeader)
END_METADATA

// Minimal MenuModel for one Space card's context menu. Implemented locally so
// the UI target keeps using only //ui/base + //ui/views symbols.
class CardMenuModel : public ui::MenuModel {
 public:
  enum Command {
    kPin = 1,
    kShow,
    kRename,
    kClose,
  };

  CardMenuModel(bool pinned, base::RepeatingCallback<void(int)> activated)
      : activated_(std::move(activated)) {
    items_.push_back({kPin,
                      l10n_util::GetStringUTF16(
                          pinned ? IDS_BROWSEOKAY_UNPIN_SPACE
                                 : IDS_BROWSEOKAY_PIN_SPACE),
                      TYPE_COMMAND});
    items_.push_back({kShow,
                      l10n_util::GetStringUTF16(
                          IDS_BROWSEOKAY_SHOW_IN_WINDOW),
                      TYPE_COMMAND});
    items_.push_back({kRename,
                      l10n_util::GetStringUTF16(IDS_BROWSEOKAY_NAME_SPACE),
                      TYPE_COMMAND});
    items_.push_back({0, std::u16string(), TYPE_SEPARATOR});
    items_.push_back({kClose,
                      l10n_util::GetStringUTF16(IDS_BROWSEOKAY_CLOSE),
                      TYPE_COMMAND});
  }

  // ui::MenuModel:
  base::WeakPtr<MenuModel> AsWeakPtr() override {
    return weak_factory_.GetWeakPtr();
  }
  size_t GetItemCount() const override { return items_.size(); }
  ItemType GetTypeAt(size_t index) const override {
    return items_[index].type;
  }
  ui::MenuSeparatorType GetSeparatorTypeAt(size_t index) const override {
    return ui::NORMAL_SEPARATOR;
  }
  int GetCommandIdAt(size_t index) const override {
    return items_[index].command;
  }
  std::u16string GetLabelAt(size_t index) const override {
    return items_[index].label;
  }
  bool IsItemDynamicAt(size_t index) const override { return false; }
  bool GetAcceleratorAt(size_t index,
                        ui::Accelerator* accelerator) const override {
    return false;
  }
  bool IsItemCheckedAt(size_t index) const override { return false; }
  int GetGroupIdAt(size_t index) const override { return 0; }
  ui::ImageModel GetIconAt(size_t index) const override {
    return ui::ImageModel();
  }
  ui::ButtonMenuItemModel* GetButtonMenuItemAt(size_t index) const override {
    return nullptr;
  }
  bool IsEnabledAt(size_t index) const override {
    return items_[index].type != TYPE_SEPARATOR;
  }
  MenuModel* GetSubmenuModelAt(size_t index) const override { return nullptr; }
  void ActivatedAt(size_t index) override {
    if (index < items_.size() && items_[index].type == TYPE_COMMAND &&
        activated_) {
      activated_.Run(items_[index].command);
    }
  }

 private:
  struct Item {
    int command = 0;
    std::u16string label;
    ItemType type = TYPE_COMMAND;
  };
  std::vector<Item> items_;
  base::RepeatingCallback<void(int)> activated_;
  base::WeakPtrFactory<CardMenuModel> weak_factory_{this};
};

class SpaceOverviewPage : public views::View {
  METADATA_HEADER(SpaceOverviewPage, views::View)

 public:
  explicit SpaceOverviewPage(BrowserWindowInterface* browser)
      : browser_(browser) {
    SetBackground(views::CreateSolidBackground(kPageFill));
    SetFocusBehavior(views::View::FocusBehavior::ALWAYS);
    auto* layout = SetLayoutManager(std::make_unique<views::BoxLayout>(
        views::BoxLayout::Orientation::kVertical));
    layout->set_cross_axis_alignment(
        views::BoxLayout::CrossAxisAlignment::kStretch);

    GetViewAccessibility().SetRole(ax::mojom::Role::kPane);
    GetViewAccessibility().SetName(
        l10n_util::GetStringUTF16(IDS_BROWSEOKAY_SPACE_MANAGER));

    header_ = AddChildView(std::make_unique<OverviewHeader>(
        base::BindRepeating(&SpaceOverviewPage::CloseOverview,
                            base::Unretained(this))));

    scroll_ = AddChildView(std::make_unique<views::ScrollView>());
    scroll_->SetVerticalScrollBarMode(
        views::ScrollView::ScrollBarMode::kHiddenButEnabled);
    grid_ = scroll_->SetContents(std::make_unique<SpaceGrid>());
    layout->SetFlexForView(scroll_, 1);

    auto* hint_row = AddChildView(std::make_unique<views::View>());
    hint_row->SetPreferredSize(gfx::Size(0, kHintHeight));
    auto* hint_layout =
        hint_row->SetLayoutManager(std::make_unique<views::BoxLayout>(
            views::BoxLayout::Orientation::kHorizontal,
            gfx::Insets::TLBR(0, 0, 20, 0)));
    hint_layout->set_main_axis_alignment(
        views::BoxLayout::MainAxisAlignment::kCenter);
    hint_layout->set_cross_axis_alignment(
        views::BoxLayout::CrossAxisAlignment::kCenter);
    hint_row->AddChildView(std::make_unique<HintBar>(
        base::BindRepeating(&SpaceOverviewPage::CycleToNextSpace,
                            base::Unretained(this))));

    thumbnail_timer_.Start(FROM_HERE, kThumbnailRefreshInterval,
                           base::BindRepeating(
                               &SpaceOverviewPage::RefreshThumbnails,
                               base::Unretained(this)));
  }

  ~SpaceOverviewPage() override { thumbnail_timer_.Stop(); }

  // First thumbnail pull after the window is visible; hidden-window surface
  // copies are the risky path, so the timer takes over from here.
  void ScheduleFirstThumbnails() {
    base::SingleThreadTaskRunner::GetCurrentDefault()->PostDelayedTask(
        FROM_HERE,
        base::BindOnce(&SpaceOverviewPage::RequestThumbnails,
                       weak_factory_.GetWeakPtr()),
        base::Milliseconds(400));
  }

  void Rebuild() {
    std::vector<SpaceCardSnapshot> cards =
        SpaceService::GetInstance()->SpaceCardSnapshots();
    int running = 0;
    for (const SpaceCardSnapshot& card : cards) {
      if (card.task_status == TaskStatus::kRunning ||
          card.task_status == TaskStatus::kNeedAction) {
        ++running;
      }
    }
    Space* current =
        browser_ ? SpaceService::GetInstance()->FindSpaceByBrowser(browser_)
                 : nullptr;
    int selected_index = -1;
    for (size_t i = 0; i < cards.size(); ++i) {
      if (current && cards[i].id == current->id()) {
        selected_index = static_cast<int>(i);
        break;
      }
    }
    if (selected_index < 0) {
      // The window that owns the tab strip is not itself a Space (e.g. the
      // regular window). Fall back to the first running card so the blue
      // selection border still shows, like the ego capture.
      for (size_t i = 0; i < cards.size(); ++i) {
        if (cards[i].task_status == TaskStatus::kRunning) {
          selected_index = static_cast<int>(i);
          break;
        }
      }
    }
    cards_ = cards;
    header_->Update(cards.size(), running);
    grid_->Rebuild(std::move(cards), selected_index,
                   base::BindRepeating(&SpaceOverviewPage::OpenCard,
                                       base::Unretained(this)),
                   base::BindRepeating(&SpaceOverviewPage::ShowCardMenu,
                                       base::Unretained(this)),
                   base::BindRepeating(&SpaceOverviewPage::CreateSpace,
                                       base::Unretained(this)));
    InvalidateLayout();
  }

  void ExecuteCardCommand(int command_id) {
    const int space_id = menu_space_id_;
    Space* space = SpaceService::GetInstance()->FindSpace(space_id);
    if (!space) {
      Rebuild();
      return;
    }
    switch (command_id) {
      case CardMenuModel::kPin:
        SpaceService::GetInstance()->SetPinned(space_id, !space->is_pinned());
        Rebuild();
        break;
      case CardMenuModel::kShow:
        SpaceService::GetInstance()->ShowSpace(space_id);
        CloseOverview();
        break;
      case CardMenuModel::kRename:
        ShowNameSpacePrompt(space->browser());
        break;
      case CardMenuModel::kClose:
        if (space->browser() && space->browser()->GetWindow()) {
          space->browser()->GetWindow()->Close();
        }
        Rebuild();
        break;
      default:
        break;
    }
  }

  bool OnKeyPressed(const ui::KeyEvent& event) override {
    const int count = grid_ ? grid_->card_count() : 0;
    if (count == 0) {
      return false;
    }
    switch (event.key_code()) {
      case ui::VKEY_LEFT:
        MoveSelection(-1);
        return true;
      case ui::VKEY_RIGHT:
        MoveSelection(1);
        return true;
      case ui::VKEY_UP:
        MoveSelection(-kGridColumns);
        return true;
      case ui::VKEY_DOWN:
        MoveSelection(kGridColumns);
        return true;
      case ui::VKEY_RETURN:
        OpenCard(grid_->id_at(grid_->selected_index()));
        return true;
      case ui::VKEY_ESCAPE:
        CloseOverview();
        return true;
      default:
        return false;
    }
  }

 private:
  void CloseOverview() {
    if (views::Widget* widget = GetWidget()) {
      widget->Close();
    }
  }

  void CycleToNextSpace() {
    if (browser_) {
      SpaceService::GetInstance()->CycleSpace(browser_);
    }
  }

  void CreateSpace() {
    Profile* profile = browser_ ? browser_->GetProfile() : nullptr;
    if (profile) {
      profile = profile->GetOriginalProfile();
    }
    SpaceService::GetInstance()->CreateUserSpace(profile);
    Rebuild();
  }

  void OpenCard(int space_id) {
    if (space_id < 0) {
      return;
    }
    SpaceService::GetInstance()->ShowSpace(space_id);
    CloseOverview();
  }

  void MoveSelection(int delta) {
    if (!grid_) {
      return;
    }
    const int count = grid_->card_count();
    if (count == 0) {
      return;
    }
    int next = grid_->selected_index() + delta;
    next = std::clamp(next, 0, count - 1);
    grid_->SetSelectedIndex(next);
    grid_->EnsureSelectedVisible();
  }

  void ShowCardMenu(int space_id, const gfx::Point& screen_point) {
    menu_space_id_ = space_id;
    Space* space = SpaceService::GetInstance()->FindSpace(space_id);
    if (!space) {
      return;
    }
    context_menu_ = std::make_unique<CardMenuModel>(
        space->is_pinned(),
        base::BindRepeating(&SpaceOverviewPage::ExecuteCardCommand,
                            base::Unretained(this)));
    menu_runner_ = std::make_unique<views::MenuRunner>(
        context_menu_.get(), views::MenuRunner::HAS_MNEMONICS);
    menu_runner_->RunMenuAt(GetWidget(), nullptr,
                            gfx::Rect(screen_point, gfx::Size()),
                            views::MenuAnchorPosition::kTopLeft,
                            ui::mojom::MenuSourceType::kMouse);
  }

  void RequestThumbnails() {
    if (!grid_) {
      return;
    }
    const gfx::Size size(kThumbnailWidth, kThumbnailHeight);
    const size_t limit =
        std::min(static_cast<size_t>(grid_->card_count()), kThumbnailMaxPerTick);
    for (size_t i = 0; i < limit; ++i) {
      const int id = grid_->id_at(static_cast<int>(i));
      if (id < 0) {
        continue;
      }
      SpaceService::GetInstance()->CaptureThumbnail(
          id, size,
          base::BindOnce(&SpaceOverviewPage::OnThumbnail,
                         weak_factory_.GetWeakPtr(), id));
    }
  }

  void RefreshThumbnails() {
    views::Widget* widget = GetWidget();
    if (!widget || !widget->IsVisible()) {
      // Hidden overview: do not burn CPU on surface copies.
      return;
    }
    RequestThumbnails();
  }

  void OnThumbnail(int space_id, const SkBitmap& bitmap) {
    if (bitmap.drawsNothing()) {
      // Placeholder stays; the next tick retries.
      return;
    }
    if (grid_) {
      grid_->SetThumbnail(space_id, bitmap);
    }
  }

  raw_ptr<BrowserWindowInterface> browser_ = nullptr;
  raw_ptr<OverviewHeader> header_ = nullptr;
  raw_ptr<views::ScrollView> scroll_ = nullptr;
  raw_ptr<SpaceGrid> grid_ = nullptr;
  std::vector<SpaceCardSnapshot> cards_;
  int menu_space_id_ = -1;
  std::unique_ptr<ui::MenuModel> context_menu_;
  std::unique_ptr<views::MenuRunner> menu_runner_;
  base::RepeatingTimer thumbnail_timer_;
  base::WeakPtrFactory<SpaceOverviewPage> weak_factory_{this};
};

BEGIN_METADATA(SpaceOverviewPage)
END_METADATA

views::Widget* ShowSpaceManagerWindow(BrowserWindowInterface* browser) {
  if (!browser) {
    return nullptr;
  }
  auto page = std::make_unique<SpaceOverviewPage>(browser);
  SpaceOverviewPage* raw_page = page.get();
  gfx::Rect bounds(120, 120, 1100, 760);
  if (browser) {
    if (ui::BaseWindow* window = browser->GetWindow()) {
      bounds = window->GetBounds();
    }
  }
  bounds.set_width(std::max(bounds.width(), 900));
  bounds.set_height(std::max(bounds.height(), 620));

  // TYPE_POPUP because a framed views::Widget cannot take SetContentsView
  // (widget.cc DCHECK !non_client_view_) and a Browser/WebUI host is outside
  // this slice. The popup is frameless; the header carries a close control.
  auto* widget = new views::Widget();
  views::Widget::InitParams params(
      views::Widget::InitParams::NATIVE_WIDGET_OWNS_WIDGET,
      views::Widget::InitParams::TYPE_POPUP);
  params.bounds = bounds;
  params.activatable = views::Widget::InitParams::Activatable::kYes;
  params.shadow_type = views::Widget::InitParams::ShadowType::kDefault;
  widget->Init(std::move(params));
  widget->SetContentsView(std::move(page));
  raw_page->Rebuild();
  // SetContentsView resizes a fresh widget to the contents' preferred size;
  // restore the window rect afterwards so this is a full-page surface.
  widget->SetBounds(bounds);
  widget->Show();
  widget->SetBounds(bounds);
  widget->Activate();
  raw_page->RequestFocus();
  raw_page->ScheduleFirstThumbnails();
  return widget;
}

}  // namespace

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
    panel_ = ShowSpaceManagerWindow(browser_);
    panel_->AddObserver(this);
  }

  raw_ptr<BrowserWindowInterface> browser_ = nullptr;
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
    SetEnabledTextColors(kRunningBlue);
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
  if (browser && !g_overview_switch_fired &&
      base::CommandLine::ForCurrentProcess()->HasSwitch(
          "browseokay-show-space-overview")) {
    g_overview_switch_fired = true;
    // Minimal re-resolve: prefer an existing Space window, then fall back to
    // the window that built this tab strip. Avoids BrowserCollection's
    // protected GetBrowsers() without widening the dependency surface.
    // Do not capture |browser|: the window can be destroyed before the delay
    // fires, and BrowserWindowInterface has no safe cross-task handle. Resolve
    // a live Space's window at fire time instead (Space::OnBrowserDidClose
    // clears Space::browser(), so this can never be dangling).
    base::SingleThreadTaskRunner::GetCurrentDefault()->PostDelayedTask(
        FROM_HERE, base::BindOnce([] {
          for (const SpaceCardSnapshot& card :
               SpaceService::GetInstance()->SpaceCardSnapshots()) {
            Space* space = SpaceService::GetInstance()->FindSpace(card.id);
            if (space && space->browser()) {
              ShowSpaceOverview(space->browser());
              return;
            }
          }
          VLOG(1) << "browseokay: --browseokay-show-space-overview found no "
                     "live Space window";
        }),
        base::Seconds(3));
  }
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
  void Toggle() {
    ToggleAskSidebar(browser_);
    ApplyVisible();
  }

  void ApplyVisible() {
    SetEnabledTextColors(AskSidebarVisible() ? kRunningBlue : SK_ColorWHITE);
  }

  raw_ptr<BrowserWindowInterface> browser_ = nullptr;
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
  ShowSpaceManagerWindow(browser);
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
  body->SetBackground(views::CreateSolidBackground(kPageFill));
  auto* layout = body->SetLayoutManager(std::make_unique<views::BoxLayout>(
      views::BoxLayout::Orientation::kVertical, gfx::Insets(16), 8));
  layout->set_cross_axis_alignment(
      views::BoxLayout::CrossAxisAlignment::kStretch);
  auto* title = body->AddChildView(std::make_unique<views::Label>(
      l10n_util::GetStringUTF16(IDS_BROWSEOKAY_ASK)));
  title->SetEnabledColor(kTextDark);
  auto* hint = body->AddChildView(std::make_unique<views::Label>(
      l10n_util::GetStringUTF16(IDS_BROWSEOKAY_ASK_SIDEBAR_BODY)));
  hint->SetEnabledColor(kTextMuted);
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
