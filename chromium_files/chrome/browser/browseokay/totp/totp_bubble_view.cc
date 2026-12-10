// Copyright 2026 Okayok AI

#include "chrome/browser/browseokay/totp/totp_bubble_view.h"

#include <algorithm>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "base/functional/bind.h"
#include "base/functional/callback.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "base/no_destructor.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/utf_string_conversions.h"
#include "base/task/single_thread_task_runner.h"
#include "base/time/time.h"
#include "base/timer/timer.h"
#include "cc/paint/paint_flags.h"
#include "chrome/browser/browseokay/totp/totp_autofill_helper.h"
#include "chrome/browser/browseokay/totp/totp_qr_scanner.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/browser_window/public/global_browser_collection.h"
#include "chrome/browser/ui/color/chrome_color_id.h"
#include "chrome/browser/ui/layout_constants.h"
#include "chrome/browser/ui/singleton_tabs.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/browser/ui/tabs/tab_strip_model_observer.h"
#include "components/vector_icons/vector_icons.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/web_contents.h"
#include "third_party/skia/include/core/SkColor.h"
#include "ui/base/clipboard/scoped_clipboard_writer.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/base/mojom/dialog_button.mojom.h"
#include "ui/base/ui_base_types.h"
#include "ui/color/color_id.h"
#include "ui/color/color_provider.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/font_list.h"
#include "ui/gfx/geometry/insets.h"
#include "ui/gfx/geometry/point_f.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/gfx/geometry/size.h"
#include "ui/gfx/image/image_skia.h"
#include "ui/gfx/paint_vector_icon.h"
#include "ui/gfx/text_constants.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/background.h"
#include "ui/views/bubble/bubble_border.h"
#include "ui/views/bubble/bubble_dialog_delegate_view.h"
#include "ui/views/controls/button/button.h"
#include "ui/views/controls/button/md_text_button.h"
#include "ui/views/controls/highlight_path_generator.h"
#include "ui/views/controls/label.h"
#include "ui/views/controls/link.h"
#include "ui/views/layout/box_layout.h"
#include "ui/views/style/typography.h"
#include "ui/views/view.h"
#include "ui/views/widget/widget.h"
#include "url/gurl.h"

namespace browseokay::totp {
namespace {

constexpr int kBubbleWidthDip = 328;
constexpr float kCardRadiusDip = 10.f;
constexpr float kButtonRadiusDip = 8.f;
constexpr SkColor kAccentBlue = SkColorSetRGB(0x1A, 0x73, 0xE8);
constexpr SkColor kLowRed = SkColorSetRGB(0xD9, 0x30, 0x25);

class BrowseokayTotpToolbarButton;
class BrowseokayTotpBubbleDelegate;

std::map<BrowserWindowInterface*, BrowseokayTotpToolbarButton*>&
ToolbarButtonRegistry() {
  static base::NoDestructor<
      std::map<BrowserWindowInterface*, BrowseokayTotpToolbarButton*>>
      registry;
  return *registry;
}

std::string FormatOtpDigits(const std::string& code) {
  if (code.size() == 6) {
    return code.substr(0, 3) + " " + code.substr(3);
  }
  if (code.size() == 8) {
    return code.substr(0, 4) + " " + code.substr(4);
  }
  return code.empty() ? "------" : code;
}

gfx::FontList MonospaceCodeFont() {
  return gfx::FontList({"SF Mono", "Menlo", "Consolas", "monospace"},
                       gfx::Font::NORMAL, 18, gfx::Font::Weight::BOLD);
}

void CopyTextToClipboard(const std::string& text) {
  if (text.empty()) {
    return;
  }
  ui::ScopedClipboardWriter scw(ui::ClipboardBuffer::kCopyPaste);
  scw.WriteText(base::UTF8ToUTF16(text));
}

void OpenAuthenticatorSettings(content::WebContents* wc) {
  if (!wc) {
    return;
  }
  Profile* profile = Profile::FromBrowserContext(wc->GetBrowserContext());
  if (!profile) {
    return;
  }
  if (BrowserWindowInterface* browser =
          GlobalBrowserCollection::GetInstance()->FindBrowserWithTab(wc)) {
    ShowSingletonTab(browser, GURL("chrome://settings/authenticator"));
  } else {
    ShowSingletonTab(profile, GURL("chrome://settings/authenticator"));
  }
}

void FillCodeIntoWebContents(content::WebContents* wc, const std::string& code) {
  if (!wc || code.empty()) {
    return;
  }
  if (auto* helper = BrowseokayTotpTabHelper::FromWebContents(wc)) {
    helper->SuppressFocusFillForCurrentUrl();
  }
  content::RenderFrameHost* rfh = wc->GetFocusedFrame();
  if (!rfh || !rfh->IsRenderFrameLive()) {
    rfh = wc->GetPrimaryMainFrame();
  }
  if (rfh && rfh->IsRenderFrameLive()) {
    FillOtpInRenderFrame(rfh, code);
  }
}

// Neutral surface background + hairline border adapting to Light & Dark mode.
class NeutralSurfaceBackground : public views::Background {
 public:
  explicit NeutralSurfaceBackground(float radius) : radius_(radius) {}
  ~NeutralSurfaceBackground() override = default;

  void Paint(gfx::Canvas* canvas, views::View* view) const override {
    const ui::ColorProvider* cp = view->GetColorProvider();
    SkColor fg =
        cp ? cp->GetColor(ui::kColorLabelForeground) : SK_ColorBLACK;
    gfx::RectF rect(view->GetLocalBounds());
    cc::PaintFlags fill_flags;
    fill_flags.setAntiAlias(true);
    fill_flags.setStyle(cc::PaintFlags::kFill_Style);
    fill_flags.setColor(SkColorSetA(fg, 10));
    canvas->DrawRoundRect(rect, radius_, fill_flags);

    rect.Inset(0.5f);
    cc::PaintFlags stroke_flags;
    stroke_flags.setAntiAlias(true);
    stroke_flags.setStyle(cc::PaintFlags::kStroke_Style);
    stroke_flags.setStrokeWidth(1.f);
    stroke_flags.setColor(SkColorSetA(fg, 24));
    canvas->DrawRoundRect(rect, radius_ - 0.5f, stroke_flags);
  }

 private:
  float radius_;
};

// Subtle neutral pill background for domain badges.
class DomainPillBackground : public views::Background {
 public:
  void Paint(gfx::Canvas* canvas, views::View* view) const override {
    const ui::ColorProvider* cp = view->GetColorProvider();
    SkColor fg =
        cp ? cp->GetColor(ui::kColorLabelForeground) : SK_ColorBLACK;
    cc::PaintFlags flags;
    flags.setAntiAlias(true);
    flags.setColor(SkColorSetA(fg, 16));
    canvas->DrawRoundRect(gfx::RectF(view->GetLocalBounds()), 6.f, flags);
  }
};

// Thin 1px neutral divider line matching Light/Dark foreground opacity.
class NeutralHairlineView : public views::View {
  METADATA_HEADER(NeutralHairlineView, views::View)

 public:
  NeutralHairlineView() { SetPreferredSize(gfx::Size(1, 1)); }
  ~NeutralHairlineView() override = default;

  void OnPaint(gfx::Canvas* canvas) override {
    const ui::ColorProvider* cp = GetColorProvider();
    SkColor fg =
        cp ? cp->GetColor(ui::kColorLabelForeground) : SK_ColorBLACK;
    canvas->FillRect(GetLocalBounds(), SkColorSetA(fg, 24));
  }
};

BEGIN_METADATA(NeutralHairlineView)
END_METADATA

// Slim 4px rounded progress bar showing remaining TOTP validity window.
class CountdownBarView : public views::View {
  METADATA_HEADER(CountdownBarView, views::View)

 public:
  CountdownBarView(int remaining_seconds, int period)
      : remaining_seconds_(remaining_seconds), period_(std::max(1, period)) {
    SetPreferredSize(gfx::Size(48, 4));
  }
  ~CountdownBarView() override = default;

  void Update(int remaining_seconds, int period) {
    remaining_seconds_ = remaining_seconds;
    period_ = std::max(1, period);
    SchedulePaint();
  }

  void OnPaint(gfx::Canvas* canvas) override {
    const ui::ColorProvider* cp = GetColorProvider();
    SkColor fg =
        cp ? cp->GetColor(ui::kColorLabelForeground) : SK_ColorBLACK;
    gfx::RectF track(GetLocalBounds());
    cc::PaintFlags track_flags;
    track_flags.setAntiAlias(true);
    track_flags.setColor(SkColorSetA(fg, 26));
    canvas->DrawRoundRect(track, 2.f, track_flags);

    float ratio = std::clamp(
        static_cast<float>(remaining_seconds_) / static_cast<float>(period_),
        0.f, 1.f);
    if (ratio > 0.f) {
      gfx::RectF fill = track;
      fill.set_width(std::max(4.f, track.width() * ratio));
      cc::PaintFlags fill_flags;
      fill_flags.setAntiAlias(true);
      fill_flags.setColor(remaining_seconds_ <= 5 ? kLowRed : kAccentBlue);
      canvas->DrawRoundRect(fill, 2.f, fill_flags);
    }
  }

 private:
  int remaining_seconds_ = 30;
  int period_ = 30;
};

BEGIN_METADATA(CountdownBarView)
END_METADATA

// Clickable monospace 6-digit code button with subtle rounded hover highlight.
class CodeCopyButton : public views::Button {
  METADATA_HEADER(CodeCopyButton, views::Button)

 public:
  CodeCopyButton(const std::string& formatted_code, PressedCallback callback)
      : views::Button(std::move(callback)) {
    SetLayoutManager(std::make_unique<views::BoxLayout>(
        views::BoxLayout::Orientation::kHorizontal, gfx::Insets::VH(2, 6), 0));
    views::InstallRoundRectHighlightPathGenerator(this, gfx::Insets(), 6.f);
    SetTooltipText(u"点击复制动态码");
    GetViewAccessibility().SetName(base::UTF8ToUTF16(formatted_code));

    label_ = AddChildView(
        std::make_unique<views::Label>(base::UTF8ToUTF16(formatted_code)));
    label_->SetFontList(MonospaceCodeFont());
    label_->SetEnabledColor(kAccentBlue);
    label_->SetHorizontalAlignment(gfx::ALIGN_LEFT);
  }

  ~CodeCopyButton() override = default;

  void SetCodeText(const std::string& formatted_code, bool is_low) {
    if (!label_) {
      return;
    }
    label_->SetText(base::UTF8ToUTF16(formatted_code));
    label_->SetEnabledColor(is_low ? kLowRed : kAccentBlue);
    GetViewAccessibility().SetName(base::UTF8ToUTF16(formatted_code));
  }

  void PaintButtonContents(gfx::Canvas* canvas) override {
    if (GetState() == STATE_HOVERED || GetState() == STATE_PRESSED) {
      cc::PaintFlags flags;
      flags.setAntiAlias(true);
      flags.setColor(SkColorSetA(kAccentBlue,
                                 GetState() == STATE_PRESSED ? 28 : 16));
      canvas->DrawRoundRect(gfx::RectF(GetLocalBounds()), 6.f, flags);
    }
  }

 private:
  raw_ptr<views::Label> label_ = nullptr;
};

BEGIN_METADATA(CodeCopyButton)
END_METADATA

std::unique_ptr<views::MdTextButton> MakeCompactButton(
    views::Button::PressedCallback callback,
    const std::u16string& text,
    ui::ButtonStyle style) {
  auto btn =
      std::make_unique<views::MdTextButton>(std::move(callback), text);
  btn->SetStyle(style);
  btn->SetCornerRadius(kButtonRadiusDip);
  btn->SetCustomPadding(gfx::Insets::VH(5, 12));
  return btn;
}

class BrowseokayTotpToolbarButton : public views::Button,
                                    public TabStripModelObserver,
                                    public BrowseokayTotpService::Observer {
  METADATA_HEADER(BrowseokayTotpToolbarButton, views::Button)

 public:
  explicit BrowseokayTotpToolbarButton(BrowserWindowInterface* browser)
      : views::Button(base::BindRepeating(&BrowseokayTotpToolbarButton::OnPressed,
                                          base::Unretained(this))),
        browser_(browser) {
    const int size = GetLayoutConstant(LayoutConstant::kToolbarButtonHeight);
    SetPreferredSize(gfx::Size(size, size));
    views::InstallCircleHighlightPathGenerator(this, gfx::Insets(3));
    const std::u16string tip = u"Browseokay 2FA 验证器";
    SetTooltipText(tip);
    GetViewAccessibility().SetName(tip);

    if (browser_) {
      ToolbarButtonRegistry()[browser_] = this;
      if (TabStripModel* model = browser_->GetTabStripModel()) {
        model->AddObserver(this);
      }
      if (Profile* profile = browser_->GetProfile()) {
        BrowseokayTotpService::GetInstance()->EnsureLoaded(
            profile,
            base::BindOnce(&BrowseokayTotpToolbarButton::RefreshMatchState,
                           weak_factory_.GetWeakPtr()));
      }
    }
    BrowseokayTotpService::GetInstance()->AddObserver(this);
    RefreshMatchState();
  }

  ~BrowseokayTotpToolbarButton() override {
    BrowseokayTotpService::GetInstance()->RemoveObserver(this);
    if (browser_) {
      if (TabStripModel* model = browser_->GetTabStripModel()) {
        model->RemoveObserver(this);
      }
      auto it = ToolbarButtonRegistry().find(browser_);
      if (it != ToolbarButtonRegistry().end() && it->second == this) {
        ToolbarButtonRegistry().erase(it);
      }
    }
  }

  void OnTabStripModelChanged(
      TabStripModel* /*tab_strip_model*/,
      const TabStripModelChange& /*change*/,
      const TabStripSelectionChange& /*selection*/) override {
    RefreshMatchState();
  }

  void OnTabChangedAt(tabs::TabInterface* /*tab*/,
                      TabChangeType /*change_type*/) override {
    RefreshMatchState();
  }

  void OnTotpVaultChanged(Profile* profile) override {
    if (!browser_ || !browser_->GetProfile() ||
        browser_->GetProfile()->GetOriginalProfile() != profile) {
      return;
    }
    RefreshMatchState();
  }

  void PaintButtonContents(gfx::Canvas* canvas) override {
    const gfx::Rect bounds = GetLocalBounds();
    const ui::ColorProvider* cp = GetColorProvider();

    if (GetState() == STATE_HOVERED || GetState() == STATE_PRESSED) {
      cc::PaintFlags bg_flags;
      bg_flags.setAntiAlias(true);
      SkColor fallback = SkColorSetA(
          cp ? cp->GetColor(ui::kColorLabelForeground) : SK_ColorBLACK,
          GetState() == STATE_PRESSED ? 28 : 16);
      SkColor ink_color =
          cp ? cp->GetColor(GetState() == STATE_PRESSED
                                ? kColorToolbarInkDropRipple
                                : kColorToolbarInkDropHover)
             : fallback;
      bg_flags.setColor(ink_color);
      const gfx::PointF center = gfx::RectF(bounds).CenterPoint();
      const float radius = std::max(10.f, (bounds.height() - 6.f) / 2.f);
      canvas->DrawCircle(center, radius, bg_flags);
    }

    SkColor icon_color;
    if (has_matches_) {
      icon_color = kAccentBlue;
    } else if (cp) {
      if (GetState() == STATE_PRESSED) {
        icon_color = cp->GetColor(kColorToolbarButtonIconPressed);
      } else if (GetState() == STATE_HOVERED) {
        icon_color = cp->GetColor(kColorToolbarButtonIconHovered);
      } else {
        icon_color = cp->GetColor(kColorToolbarButtonIcon);
      }
    } else {
      icon_color = SkColorSetRGB(0x5F, 0x63, 0x68);
    }
    const int icon_size =
        GetLayoutConstant(LayoutConstant::kToolbarButtonIconSize);
    gfx::ImageSkia icon =
        gfx::CreateVectorIcon(vector_icons::kShieldIcon, icon_size, icon_color);
    const int x = (bounds.width() - icon.width()) / 2;
    const int y = (bounds.height() - icon.height()) / 2;
    canvas->DrawImageInt(icon, x, y);

    if (has_matches_) {
      cc::PaintFlags dot_flags;
      dot_flags.setAntiAlias(true);
      dot_flags.setColor(kAccentBlue);
      canvas->DrawCircle(gfx::PointF(bounds.width() - 8.f, 8.f), 2.5f,
                         dot_flags);
    }
  }

 private:
  void OnPressed() {
    content::WebContents* wc = ActiveWebContents();
    if (!wc) {
      return;
    }
    if (IsTotpBubbleShowingForWebContents(wc)) {
      return;
    }
    ShowTotpListBubbleForWebContents(wc, /*from_autofocus=*/false);
  }

  content::WebContents* ActiveWebContents() const {
    if (!browser_ || !browser_->GetTabStripModel()) {
      return nullptr;
    }
    return browser_->GetTabStripModel()->GetActiveWebContents();
  }

  void RefreshMatchState() {
    bool next = false;
    if (content::WebContents* wc = ActiveWebContents()) {
      Profile* profile = Profile::FromBrowserContext(wc->GetBrowserContext());
      if (profile) {
        next = BrowseokayTotpService::GetInstance()->HasEntriesForUrl(
            profile, wc->GetLastCommittedURL());
      }
    }
    if (next != has_matches_) {
      has_matches_ = next;
      SchedulePaint();
    }
  }

  raw_ptr<BrowserWindowInterface> browser_ = nullptr;
  bool has_matches_ = false;
  base::WeakPtrFactory<BrowseokayTotpToolbarButton> weak_factory_{this};
};

BEGIN_METADATA(BrowseokayTotpToolbarButton)
END_METADATA

views::View* FindAnchorViewForWebContents(content::WebContents* wc) {
  if (!wc) {
    return nullptr;
  }
  BrowserWindowInterface* browser =
      GlobalBrowserCollection::GetInstance()->FindBrowserWithTab(wc);
  if (!browser) {
    return nullptr;
  }
  auto it = ToolbarButtonRegistry().find(browser);
  if (it != ToolbarButtonRegistry().end() && it->second &&
      it->second->GetWidget()) {
    return it->second;
  }
  return nullptr;
}

class BrowseokayTotpBubbleDelegate : public views::BubbleDialogDelegate {
 public:
  enum class Mode {
    kList,
    kQrImport,
    kStatus,
  };

  BrowseokayTotpBubbleDelegate(views::View* anchor_view,
                               content::WebContents* web_contents)
      : views::BubbleDialogDelegate(anchor_view,
                                    views::BubbleBorder::TOP_RIGHT),
        web_contents_(web_contents ? web_contents->GetWeakPtr()
                                   : base::WeakPtr<content::WebContents>()) {
    set_fixed_width(kBubbleWidthDip);
    set_margins(gfx::Insets::TLBR(10, 16, 14, 16));
    SetShowCloseButton(true);
    SetButtons(static_cast<int>(ui::mojom::DialogButton::kNone));
    auto root = std::make_unique<views::View>();
    root->SetLayoutManager(std::make_unique<views::BoxLayout>(
        views::BoxLayout::Orientation::kVertical, gfx::Insets(), 10));
    root_view_ = SetContentsView(std::move(root));
  }

  ~BrowseokayTotpBubbleDelegate() override { tick_timer_.Stop(); }

  base::WeakPtr<content::WebContents> target_web_contents() const {
    return web_contents_;
  }

  void ShowListMode(bool from_autofocus) {
    mode_ = Mode::kList;
    from_autofocus_ = from_autofocus;
    SetTitle(u"2FA 验证器");
    Rebuild();
    tick_timer_.Start(FROM_HERE, base::Seconds(1),
                      base::BindRepeating(&BrowseokayTotpBubbleDelegate::OnTick,
                                          base::Unretained(this)));
  }

  void ShowQrImportMode(QrImportCandidate candidate, bool page_has_otp_input) {
    mode_ = Mode::kQrImport;
    candidate_ = std::move(candidate);
    page_has_otp_input_ = page_has_otp_input;
    if (candidate_.is_exact_duplicate) {
      SetTitle(u"已绑定此 2FA 账号");
    } else if (candidate_.is_update_existing) {
      SetTitle(u"更新 2FA 密钥");
    } else {
      SetTitle(u"保存 2FA 账号");
    }
    Rebuild();
    tick_timer_.Start(FROM_HERE, base::Seconds(1),
                      base::BindRepeating(&BrowseokayTotpBubbleDelegate::OnTick,
                                          base::Unretained(this)));
  }

  void ShowStatusMode(const std::string& title,
                      const std::string& message,
                      bool allow_rescan) {
    mode_ = Mode::kStatus;
    tick_timer_.Stop();
    status_title_ = title;
    status_message_ = message;
    status_allow_rescan_ = allow_rescan;
    SetTitle(base::UTF8ToUTF16(title));
    Rebuild();
  }

 private:
  struct EntryRowLabels {
    std::string entry_id;
    std::string code;
    int period = 30;
    raw_ptr<CodeCopyButton> code_btn = nullptr;
    raw_ptr<views::Label> meta_label = nullptr;
    raw_ptr<CountdownBarView> bar = nullptr;
  };

  void Rebuild() {
    if (!root_view_) {
      return;
    }
    tick_rows_.clear();
    preview_code_btn_ = nullptr;
    preview_meta_label_ = nullptr;
    preview_bar_ = nullptr;
    copy_feedback_label_ = nullptr;
    root_view_->RemoveAllChildViews();

    if (mode_ == Mode::kList) {
      BuildListContent();
    } else if (mode_ == Mode::kQrImport) {
      BuildQrImportContent();
    } else {
      BuildStatusContent();
    }

    root_view_->InvalidateLayout();
    if (GetWidget() && GetWidget()->IsVisible()) {
      SizeToContents();
    }
  }

  std::unique_ptr<views::View> MakeSurfaceCard() {
    auto card = std::make_unique<views::View>();
    card->SetLayoutManager(std::make_unique<views::BoxLayout>(
        views::BoxLayout::Orientation::kVertical, gfx::Insets::VH(10, 12), 6));
    card->SetBackground(
        std::make_unique<NeutralSurfaceBackground>(kCardRadiusDip));
    return card;
  }

  std::unique_ptr<views::Link> MakeManageLink() {
    auto link = std::make_unique<views::Link>(u"管理 2FA");
    link->SetForceUnderline(false);
    link->SetCallback(
        base::BindRepeating(&BrowseokayTotpBubbleDelegate::OnOpenManage,
                            weak_factory_.GetWeakPtr()));
    return link;
  }

  std::unique_ptr<views::View> MakeHeaderRowWithDomain(
      const std::string& issuer,
      const std::string& account,
      const std::string& domain) {
    auto header = std::make_unique<views::View>();
    auto* layout = header->SetLayoutManager(std::make_unique<views::BoxLayout>(
        views::BoxLayout::Orientation::kHorizontal, gfx::Insets(), 6));
    layout->set_cross_axis_alignment(
        views::BoxLayout::CrossAxisAlignment::kCenter);

    std::string title = issuer.empty() ? account : issuer;
    if (!account.empty() && account != issuer) {
      title += " · " + account;
    }
    auto* title_lbl = header->AddChildView(std::make_unique<views::Label>(
        base::UTF8ToUTF16(title), views::style::CONTEXT_LABEL,
        views::style::STYLE_EMPHASIZED));
    title_lbl->SetHorizontalAlignment(gfx::ALIGN_LEFT);
    layout->SetFlexForView(title_lbl, 1);

    if (!domain.empty()) {
      auto pill = std::make_unique<views::View>();
      pill->SetLayoutManager(std::make_unique<views::BoxLayout>(
          views::BoxLayout::Orientation::kHorizontal, gfx::Insets::VH(1, 6), 0));
      pill->SetBackground(std::make_unique<DomainPillBackground>());
      auto* dom_lbl = pill->AddChildView(std::make_unique<views::Label>(
          base::UTF8ToUTF16(domain), views::style::CONTEXT_LABEL,
          views::style::STYLE_SECONDARY));
      dom_lbl->SetFontList(gfx::FontList().Derive(-1, gfx::Font::NORMAL,
                                                  gfx::Font::Weight::MEDIUM));
      header->AddChildView(std::move(pill));
    }
    return header;
  }

  void BuildListContent() {
    content::WebContents* wc = web_contents_.get();
    Profile* profile =
        wc ? Profile::FromBrowserContext(wc->GetBrowserContext()) : nullptr;
    GURL url = wc ? wc->GetLastCommittedURL() : GURL();
    std::vector<TotpDisplayItem> matches =
        (profile && url.is_valid())
            ? BrowseokayTotpService::GetInstance()->GetMatchingEntriesForUrl(
                  profile, url)
            : std::vector<TotpDisplayItem>();

    if (matches.empty()) {
      auto hint = std::make_unique<views::Label>(
          u"当前网页未绑定 2FA。打开任意网站的绑定二维码界面时将自动识别，也可点击下方立即扫描。",
          views::style::CONTEXT_DIALOG_BODY_TEXT,
          views::style::STYLE_SECONDARY);
      hint->SetMultiLine(true);
      hint->SetHorizontalAlignment(gfx::ALIGN_LEFT);
      root_view_->AddChildView(std::move(hint));
    } else {
      if (from_autofocus_) {
        auto sub = std::make_unique<views::Label>(
            u"检测到验证码输入框，点击即可填入实时动态码",
            views::style::CONTEXT_LABEL, views::style::STYLE_SECONDARY);
        sub->SetMultiLine(true);
        sub->SetHorizontalAlignment(gfx::ALIGN_LEFT);
        root_view_->AddChildView(std::move(sub));
      }
      const size_t limit = std::min<size_t>(matches.size(), 4);
      for (size_t i = 0; i < limit; ++i) {
        const TotpDisplayItem& item = matches[i];
        auto card = MakeSurfaceCard();

        std::string dom =
            item.domains.empty() ? std::string() : item.domains[0];
        card->AddChildView(
            MakeHeaderRowWithDomain(item.issuer, item.account, dom));

        auto* row = card->AddChildView(std::make_unique<views::View>());
        auto* row_layout =
            row->SetLayoutManager(std::make_unique<views::BoxLayout>(
                views::BoxLayout::Orientation::kHorizontal, gfx::Insets(), 6));
        row_layout->set_cross_axis_alignment(
            views::BoxLayout::CrossAxisAlignment::kCenter);

        auto* left_col = row->AddChildView(std::make_unique<views::View>());
        left_col->SetLayoutManager(std::make_unique<views::BoxLayout>(
            views::BoxLayout::Orientation::kVertical, gfx::Insets(), 3));
        row_layout->SetFlexForView(left_col, 1);

        auto* code_btn = left_col->AddChildView(std::make_unique<CodeCopyButton>(
            FormatOtpDigits(item.code),
            base::BindRepeating(&BrowseokayTotpBubbleDelegate::OnCopyEntry,
                                weak_factory_.GetWeakPtr(), item.id)));
        code_btn->SetCodeText(FormatOtpDigits(item.code),
                              item.remaining_seconds <= 5);

        auto* timer_row = left_col->AddChildView(std::make_unique<views::View>());
        auto* timer_layout =
            timer_row->SetLayoutManager(std::make_unique<views::BoxLayout>(
                views::BoxLayout::Orientation::kHorizontal,
                gfx::Insets::TLBR(0, 6, 0, 0), 6));
        timer_layout->set_cross_axis_alignment(
            views::BoxLayout::CrossAxisAlignment::kCenter);
        auto* bar = timer_row->AddChildView(std::make_unique<CountdownBarView>(
            item.remaining_seconds, item.period));
        auto* meta_lbl = timer_row->AddChildView(std::make_unique<views::Label>(
            base::UTF8ToUTF16(
                base::NumberToString(item.remaining_seconds) + "s"),
            views::style::CONTEXT_LABEL, views::style::STYLE_SECONDARY));
        meta_lbl->SetHorizontalAlignment(gfx::ALIGN_LEFT);

        row->AddChildView(MakeCompactButton(
            base::BindRepeating(&BrowseokayTotpBubbleDelegate::OnCopyEntry,
                                weak_factory_.GetWeakPtr(), item.id),
            u"复制", ui::ButtonStyle::kDefault));

        row->AddChildView(MakeCompactButton(
            base::BindRepeating(&BrowseokayTotpBubbleDelegate::OnFillEntry,
                                weak_factory_.GetWeakPtr(), item.id),
            u"填入", ui::ButtonStyle::kProminent));

        EntryRowLabels refs;
        refs.entry_id = item.id;
        refs.code = item.code;
        refs.period = item.period;
        refs.code_btn = code_btn;
        refs.meta_label = meta_lbl;
        refs.bar = bar;
        tick_rows_.push_back(std::move(refs));

        root_view_->AddChildView(std::move(card));
      }
    }

    copy_feedback_label_ = root_view_->AddChildView(
        std::make_unique<views::Label>(std::u16string(),
                                       views::style::CONTEXT_LABEL,
                                       views::style::STYLE_SECONDARY));
    copy_feedback_label_->SetHorizontalAlignment(gfx::ALIGN_LEFT);
    copy_feedback_label_->SetVisible(false);

    root_view_->AddChildView(std::make_unique<NeutralHairlineView>());

    auto* footer = root_view_->AddChildView(std::make_unique<views::View>());
    auto* f_layout = footer->SetLayoutManager(std::make_unique<views::BoxLayout>(
        views::BoxLayout::Orientation::kHorizontal, gfx::Insets(), 8));
    f_layout->set_cross_axis_alignment(
        views::BoxLayout::CrossAxisAlignment::kCenter);
    footer->AddChildView(MakeCompactButton(
        base::BindRepeating(&BrowseokayTotpBubbleDelegate::OnScanCurrentPage,
                            weak_factory_.GetWeakPtr()),
        u"扫描当前页二维码", ui::ButtonStyle::kDefault));
    auto* spacer = footer->AddChildView(std::make_unique<views::View>());
    f_layout->SetFlexForView(spacer, 1);
    footer->AddChildView(MakeManageLink());
  }

  void BuildQrImportContent() {
    std::string desc;
    if (candidate_.is_exact_duplicate) {
      desc = "该账号已在验证器中，点击下方按钮可直接使用实时动态码。";
    } else if (candidate_.is_update_existing) {
      desc = "检测到同账号新密钥，更新后原密钥将移入回收站保留 30 天。";
    } else {
      desc = "确认保存后将加密存储并跨端同步。";
    }
    auto* desc_lbl = root_view_->AddChildView(std::make_unique<views::Label>(
        base::UTF8ToUTF16(desc), views::style::CONTEXT_DIALOG_BODY_TEXT,
        views::style::STYLE_SECONDARY));
    desc_lbl->SetMultiLine(true);
    desc_lbl->SetHorizontalAlignment(gfx::ALIGN_LEFT);

    auto card = MakeSurfaceCard();
    card->AddChildView(MakeHeaderRowWithDomain(
        candidate_.issuer, candidate_.account, candidate_.domain));

    auto* code_row = card->AddChildView(std::make_unique<views::View>());
    auto* code_layout =
        code_row->SetLayoutManager(std::make_unique<views::BoxLayout>(
            views::BoxLayout::Orientation::kHorizontal, gfx::Insets(), 8));
    code_layout->set_cross_axis_alignment(
        views::BoxLayout::CrossAxisAlignment::kCenter);

    preview_code_btn_ =
        code_row->AddChildView(std::make_unique<CodeCopyButton>(
            FormatOtpDigits(candidate_.preview_code),
            base::BindRepeating(
                &BrowseokayTotpBubbleDelegate::OnCopyPreviewCode,
                weak_factory_.GetWeakPtr())));
    preview_code_btn_->SetCodeText(FormatOtpDigits(candidate_.preview_code),
                                   candidate_.remaining_seconds <= 5);

    auto* spacer = code_row->AddChildView(std::make_unique<views::View>());
    code_layout->SetFlexForView(spacer, 1);

    preview_bar_ = code_row->AddChildView(
        std::make_unique<CountdownBarView>(candidate_.remaining_seconds, 30));
    preview_meta_label_ =
        code_row->AddChildView(std::make_unique<views::Label>(
            base::UTF8ToUTF16(
                base::NumberToString(candidate_.remaining_seconds) + "s"),
            views::style::CONTEXT_LABEL, views::style::STYLE_SECONDARY));

    root_view_->AddChildView(std::move(card));

    copy_feedback_label_ = root_view_->AddChildView(
        std::make_unique<views::Label>(std::u16string(),
                                       views::style::CONTEXT_LABEL,
                                       views::style::STYLE_SECONDARY));
    copy_feedback_label_->SetHorizontalAlignment(gfx::ALIGN_LEFT);
    copy_feedback_label_->SetVisible(false);

    std::u16string primary_label;
    if (candidate_.is_exact_duplicate) {
      primary_label = page_has_otp_input_ ? u"填入验证码" : u"确认关联";
    } else if (candidate_.is_update_existing) {
      primary_label = page_has_otp_input_ ? u"更新并填入" : u"更新密钥";
    } else {
      primary_label = page_has_otp_input_ ? u"保存并填入" : u"保存";
    }

    auto* action_row =
        root_view_->AddChildView(std::make_unique<views::View>());
    auto* a_layout =
        action_row->SetLayoutManager(std::make_unique<views::BoxLayout>(
            views::BoxLayout::Orientation::kHorizontal,
            gfx::Insets::TLBR(2, 0, 0, 0), 8));
    a_layout->set_cross_axis_alignment(
        views::BoxLayout::CrossAxisAlignment::kCenter);

    action_row->AddChildView(MakeManageLink());
    auto* a_spacer = action_row->AddChildView(std::make_unique<views::View>());
    a_layout->SetFlexForView(a_spacer, 1);

    action_row->AddChildView(MakeCompactButton(
        base::BindRepeating(&BrowseokayTotpBubbleDelegate::OnCloseBubble,
                            weak_factory_.GetWeakPtr()),
        u"取消", ui::ButtonStyle::kDefault));
    action_row->AddChildView(MakeCompactButton(
        base::BindRepeating(&BrowseokayTotpBubbleDelegate::OnConfirmQrImport,
                            weak_factory_.GetWeakPtr()),
        primary_label, ui::ButtonStyle::kProminent));
  }

  void BuildStatusContent() {
    auto* msg_lbl = root_view_->AddChildView(std::make_unique<views::Label>(
        base::UTF8ToUTF16(status_message_),
        views::style::CONTEXT_DIALOG_BODY_TEXT,
        views::style::STYLE_SECONDARY));
    msg_lbl->SetMultiLine(true);
    msg_lbl->SetHorizontalAlignment(gfx::ALIGN_LEFT);

    auto* btn_row = root_view_->AddChildView(std::make_unique<views::View>());
    auto* btn_layout =
        btn_row->SetLayoutManager(std::make_unique<views::BoxLayout>(
            views::BoxLayout::Orientation::kHorizontal,
            gfx::Insets::TLBR(2, 0, 0, 0), 8));
    btn_layout->set_cross_axis_alignment(
        views::BoxLayout::CrossAxisAlignment::kCenter);

    btn_row->AddChildView(MakeManageLink());
    auto* spacer = btn_row->AddChildView(std::make_unique<views::View>());
    btn_layout->SetFlexForView(spacer, 1);

    if (status_allow_rescan_) {
      btn_row->AddChildView(MakeCompactButton(
          base::BindRepeating(&BrowseokayTotpBubbleDelegate::OnScanCurrentPage,
                              weak_factory_.GetWeakPtr()),
          u"重新扫描", ui::ButtonStyle::kDefault));
    }

    btn_row->AddChildView(MakeCompactButton(
        base::BindRepeating(&BrowseokayTotpBubbleDelegate::OnCloseBubble,
                            weak_factory_.GetWeakPtr()),
        u"关闭", ui::ButtonStyle::kProminent));
  }

  void OnTick() {
    content::WebContents* wc = web_contents_.get();
    if (!wc) {
      return;
    }
    Profile* profile = Profile::FromBrowserContext(wc->GetBrowserContext());
    if (!profile) {
      return;
    }
    if (mode_ == Mode::kList) {
      auto matches =
          BrowseokayTotpService::GetInstance()->GetMatchingEntriesForUrl(
              profile, wc->GetLastCommittedURL());
      for (EntryRowLabels& row : tick_rows_) {
        for (const auto& m : matches) {
          if (m.id == row.entry_id) {
            row.code = m.code;
            if (row.code_btn) {
              row.code_btn->SetCodeText(FormatOtpDigits(m.code),
                                        m.remaining_seconds <= 5);
            }
            if (row.meta_label) {
              row.meta_label->SetText(base::UTF8ToUTF16(
                  base::NumberToString(m.remaining_seconds) + "s"));
            }
            if (row.bar) {
              row.bar->Update(m.remaining_seconds, m.period);
            }
            break;
          }
        }
      }
    } else if (mode_ == Mode::kQrImport) {
      std::string host(wc->GetLastCommittedURL().host());
      if (auto updated = BrowseokayTotpService::GetInstance()
                             ->InspectQrUriForImport(
                                 profile, candidate_.raw_uri, host)) {
        candidate_.preview_code = updated->preview_code;
        candidate_.remaining_seconds = updated->remaining_seconds;
        if (preview_code_btn_) {
          preview_code_btn_->SetCodeText(
              FormatOtpDigits(candidate_.preview_code),
              candidate_.remaining_seconds <= 5);
        }
        if (preview_meta_label_) {
          preview_meta_label_->SetText(base::UTF8ToUTF16(
              base::NumberToString(candidate_.remaining_seconds) + "s"));
        }
        if (preview_bar_) {
          preview_bar_->Update(candidate_.remaining_seconds, 30);
        }
      }
    }
  }

  void OnFillEntry(std::string entry_id) {
    content::WebContents* wc = web_contents_.get();
    if (!wc) {
      return;
    }
    Profile* profile = Profile::FromBrowserContext(wc->GetBrowserContext());
    if (!profile) {
      return;
    }
    BrowseokayTotpService::GetInstance()->GenerateCodeForAutofill(
        profile, std::move(entry_id),
        base::BindOnce(
            [](base::WeakPtr<BrowseokayTotpBubbleDelegate> self,
               base::WeakPtr<content::WebContents> wc_cb, std::string code,
               std::string err) {
              if (!wc_cb) {
                return;
              }
              if (code.empty()) {
                if (self) {
                  self->ShowStatusMode(
                      "无法获取验证码",
                      err.empty() ? "请先解锁或检查验证器配置" : err,
                      /*allow_rescan=*/false);
                }
                return;
              }
              FillCodeIntoWebContents(wc_cb.get(), code);
              if (self && self->GetWidget()) {
                self->GetWidget()->Close();
              }
            },
            weak_factory_.GetWeakPtr(), web_contents_));
  }

  void OnCopyEntry(std::string entry_id) {
    for (const EntryRowLabels& r : tick_rows_) {
      if (r.entry_id == entry_id && !r.code.empty()) {
        CopyTextToClipboard(r.code);
        ShowCopyFeedback("已复制实时 6 位验证码");
        return;
      }
    }
  }

  void OnCopyPreviewCode() {
    if (!candidate_.preview_code.empty()) {
      CopyTextToClipboard(candidate_.preview_code);
      ShowCopyFeedback("已复制实时 6 位验证码");
    }
  }

  void ShowCopyFeedback(const std::string& msg) {
    if (!copy_feedback_label_) {
      return;
    }
    copy_feedback_label_->SetText(base::UTF8ToUTF16(msg));
    copy_feedback_label_->SetVisible(true);
    if (root_view_) {
      root_view_->InvalidateLayout();
    }
    if (GetWidget() && GetWidget()->IsVisible()) {
      SizeToContents();
    }
  }

  void OnConfirmQrImport() {
    content::WebContents* wc = web_contents_.get();
    if (!wc) {
      return;
    }
    Profile* profile = Profile::FromBrowserContext(wc->GetBrowserContext());
    if (!profile) {
      return;
    }
    const std::string host(wc->GetLastCommittedURL().host());
    const std::string raw_uri = candidate_.raw_uri;
    BrowseokayTotpService::GetInstance()->SaveOrUpdateFromUri(
        profile, raw_uri, host, /*replace_existing=*/true,
        base::BindOnce(
            [](base::WeakPtr<BrowseokayTotpBubbleDelegate> self,
               base::WeakPtr<content::WebContents> wc_cb, std::string uri,
               bool ok, std::string entry_id, std::string summary) {
              if (!wc_cb) {
                return;
              }
              if (!ok || entry_id.empty()) {
                if (self) {
                  self->ShowStatusMode("保存失败", summary,
                                       /*allow_rescan=*/true);
                }
                return;
              }
              if (auto* helper =
                      BrowseokayTotpTabHelper::FromWebContents(wc_cb.get())) {
                helper->SuppressFocusFillForCurrentUrl();
              }
              Profile* p =
                  Profile::FromBrowserContext(wc_cb->GetBrowserContext());
              if (!p) {
                if (auto* helper =
                        BrowseokayTotpTabHelper::FromWebContents(wc_cb.get())) {
                  helper->OnUserHandledSetupQr(uri, /*filled_now=*/false);
                }
                if (self && self->GetWidget()) {
                  self->GetWidget()->Close();
                }
                return;
              }
              BrowseokayTotpService::GetInstance()->GenerateFreshCodeNoAuth(
                  p, entry_id,
                  base::BindOnce(
                      [](base::WeakPtr<BrowseokayTotpBubbleDelegate> s2,
                         base::WeakPtr<content::WebContents> wc2,
                         std::string uri2, std::string code,
                         std::string /*err*/) {
                        if (!wc2) {
                          if (s2 && s2->GetWidget()) {
                            s2->GetWidget()->Close();
                          }
                          return;
                        }
                        content::RenderFrameHost* rfh = wc2->GetFocusedFrame();
                        if (!rfh || !rfh->IsRenderFrameLive()) {
                          rfh = wc2->GetPrimaryMainFrame();
                        }
                        if (rfh && rfh->IsRenderFrameLive() && !code.empty()) {
                          FillOtpInRenderFrameWithResult(
                              rfh, code,
                              base::BindOnce(
                                  [](base::WeakPtr<BrowseokayTotpBubbleDelegate>
                                         s3,
                                     base::WeakPtr<content::WebContents> wc3,
                                     std::string uri3, bool filled,
                                     std::string /*kind*/) {
                                    if (wc3) {
                                      if (auto* helper =
                                              BrowseokayTotpTabHelper::
                                                  FromWebContents(wc3.get())) {
                                        helper->OnUserHandledSetupQr(
                                            uri3, /*filled_now=*/filled);
                                      }
                                    }
                                    if (s3 && s3->GetWidget()) {
                                      s3->GetWidget()->Close();
                                    }
                                  },
                                  s2, wc2, std::move(uri2)));
                          return;
                        }
                        if (auto* helper =
                                BrowseokayTotpTabHelper::FromWebContents(
                                    wc2.get())) {
                          helper->OnUserHandledSetupQr(uri2,
                                                       /*filled_now=*/false);
                        }
                        if (s2 && s2->GetWidget()) {
                          s2->GetWidget()->Close();
                        }
                      },
                      self, wc_cb, std::move(uri)));
            },
            weak_factory_.GetWeakPtr(), web_contents_, raw_uri));
  }

  void OnScanCurrentPage() {
    content::WebContents* wc = web_contents_.get();
    if (!wc) {
      return;
    }
    ShowStatusMode("正在扫描当前页面", "正在离线识别可见区域内的 2FA 二维码...",
                   /*allow_rescan=*/false);
    CaptureAndScanQrFromWebContents(
        wc, std::nullopt,
        base::BindOnce(
            [](base::WeakPtr<BrowseokayTotpBubbleDelegate> self,
               base::WeakPtr<content::WebContents> wc_cb, QrScanResult res) {
              if (!self || !wc_cb) {
                return;
              }
              if (res.otpauth_uri.empty()) {
                std::string msg =
                    !res.error.empty()
                        ? res.error
                        : (res.found_non_otp_qr
                               ? "识别到了二维码，但内容不是 2FA 绑定信息（otpauth://）"
                               : "当前画面未检测到清晰可见的 2FA 二维码。请确认二维码已完整显示在屏幕上，或点网页的“手动输入密钥”复制到设置页添加。");
                self->ShowStatusMode("未发现 2FA 二维码", msg,
                                     /*allow_rescan=*/true);
                return;
              }
              Profile* profile =
                  Profile::FromBrowserContext(wc_cb->GetBrowserContext());
              if (!profile) {
                return;
              }
              BrowseokayTotpService::GetInstance()->EnsureLoaded(
                  profile,
                  base::BindOnce(
                      [](base::WeakPtr<BrowseokayTotpBubbleDelegate> s2,
                         base::WeakPtr<content::WebContents> wc2,
                         std::string uri) {
                        if (!s2 || !wc2) {
                          return;
                        }
                        Profile* p = Profile::FromBrowserContext(
                            wc2->GetBrowserContext());
                        if (!p) {
                          return;
                        }
                        auto cand = BrowseokayTotpService::GetInstance()
                                        ->InspectQrUriForImport(
                                            p, uri,
                                            wc2->GetLastCommittedURL().host());
                        if (!cand) {
                          s2->ShowStatusMode("二维码无效",
                                             "无法解析此 otpauth:// 2FA 内容",
                                             /*allow_rescan=*/true);
                          return;
                        }
                        if (cand->is_exact_duplicate) {
                          auto finish_list = base::BindOnce(
                              [](base::WeakPtr<BrowseokayTotpBubbleDelegate>
                                     s3) {
                                if (s3) {
                                  s3->ShowListMode(/*from_autofocus=*/false);
                                }
                              },
                              s2);
                          if (!cand->domain_already_bound) {
                            BrowseokayTotpService::GetInstance()
                                ->SaveOrUpdateFromUri(
                                    p, uri, wc2->GetLastCommittedURL().host(),
                                    /*replace_existing=*/false,
                                    base::BindOnce(
                                        [](base::OnceClosure cb, bool /*ok*/,
                                           std::string /*id*/,
                                           std::string /*msg*/) {
                                          std::move(cb).Run();
                                        },
                                        std::move(finish_list)));
                          } else {
                            std::move(finish_list).Run();
                          }
                          return;
                        }
                        content::RenderFrameHost* rfh = wc2->GetFocusedFrame();
                        if (!rfh || !rfh->IsRenderFrameLive()) {
                          rfh = wc2->GetPrimaryMainFrame();
                        }
                        CheckHasVisibleOtpInput(
                            rfh,
                            base::BindOnce(
                                [](base::WeakPtr<BrowseokayTotpBubbleDelegate>
                                       s3,
                                   QrImportCandidate c, bool has_input) {
                                  if (s3) {
                                    s3->ShowQrImportMode(std::move(c),
                                                         has_input);
                                  }
                                },
                                s2, std::move(*cand)));
                      },
                      self, wc_cb, std::move(res.otpauth_uri)));
            },
            weak_factory_.GetWeakPtr(), web_contents_));
  }

  void OnOpenManage() {
    content::WebContents* wc = web_contents_.get();
    if (GetWidget()) {
      GetWidget()->Close();
    }
    if (wc) {
      OpenAuthenticatorSettings(wc);
    }
  }

  void OnCloseBubble() {
    if (mode_ == Mode::kQrImport && !candidate_.raw_uri.empty() &&
        web_contents_) {
      if (auto* helper =
              BrowseokayTotpTabHelper::FromWebContents(web_contents_.get())) {
        helper->OnUserHandledSetupQr(candidate_.raw_uri,
                                     /*filled_now=*/false);
      }
    }
    if (GetWidget()) {
      GetWidget()->Close();
    }
  }

  raw_ptr<views::View> root_view_ = nullptr;
  base::WeakPtr<content::WebContents> web_contents_;
  Mode mode_ = Mode::kList;
  bool from_autofocus_ = false;
  QrImportCandidate candidate_;
  bool page_has_otp_input_ = false;
  std::string status_title_;
  std::string status_message_;
  bool status_allow_rescan_ = false;

  std::vector<EntryRowLabels> tick_rows_;
  raw_ptr<CodeCopyButton> preview_code_btn_ = nullptr;
  raw_ptr<views::Label> preview_meta_label_ = nullptr;
  raw_ptr<CountdownBarView> preview_bar_ = nullptr;
  raw_ptr<views::Label> copy_feedback_label_ = nullptr;
  base::RepeatingTimer tick_timer_;
  base::WeakPtrFactory<BrowseokayTotpBubbleDelegate> weak_factory_{this};
};

class TotpBubbleHost {
 public:
  static TotpBubbleHost* GetInstance() {
    static base::NoDestructor<TotpBubbleHost> instance;
    return instance.get();
  }

  BrowseokayTotpBubbleDelegate* GetOrCreate(content::WebContents* wc) {
    if (!wc) {
      return nullptr;
    }
    views::View* anchor = FindAnchorViewForWebContents(wc);
    if (!anchor) {
      return nullptr;
    }
    if (delegate_ && delegate_->target_web_contents().get() == wc &&
        widget_ && !widget_->IsClosed()) {
      return delegate_.get();
    }
    CloseImmediately();
    delegate_ =
        std::make_unique<BrowseokayTotpBubbleDelegate>(anchor, wc);
    widget_ = views::BubbleDialogDelegate::CreateBubble(
        delegate_.get(), base::BindOnce(&TotpBubbleHost::OnBubbleClosed,
                                        weak_factory_.GetWeakPtr()));
    widget_->Show();
    return delegate_.get();
  }

  bool IsShowingFor(content::WebContents* wc) const {
    return wc && delegate_ && delegate_->target_web_contents().get() == wc &&
           widget_ && !widget_->IsClosed();
  }

 private:
  friend class base::NoDestructor<TotpBubbleHost>;
  TotpBubbleHost() = default;

  void CloseImmediately() {
    if (widget_ && !widget_->IsClosed()) {
      widget_->CloseNow();
    }
    widget_.reset();
    delegate_.reset();
  }

  void OnBubbleClosed(views::Widget::ClosedReason /*reason*/) {
    if (widget_) {
      base::SingleThreadTaskRunner::GetCurrentDefault()->DeleteSoon(
          FROM_HERE, std::move(widget_));
    }
    if (delegate_) {
      base::SingleThreadTaskRunner::GetCurrentDefault()->DeleteSoon(
          FROM_HERE, std::move(delegate_));
    }
  }

  std::unique_ptr<BrowseokayTotpBubbleDelegate> delegate_;
  std::unique_ptr<views::Widget> widget_;
  base::WeakPtrFactory<TotpBubbleHost> weak_factory_{this};
};

}  // namespace

std::unique_ptr<views::View> CreateTotpToolbarButton(
    BrowserWindowInterface* browser) {
  return std::make_unique<BrowseokayTotpToolbarButton>(browser);
}

void ShowTotpListBubbleForWebContents(content::WebContents* web_contents,
                                      bool from_autofocus) {
  if (auto* bubble = TotpBubbleHost::GetInstance()->GetOrCreate(web_contents)) {
    bubble->ShowListMode(from_autofocus);
  }
}

void ShowTotpQrImportBubbleForWebContents(content::WebContents* web_contents,
                                          QrImportCandidate candidate,
                                          bool page_has_otp_input) {
  if (auto* bubble = TotpBubbleHost::GetInstance()->GetOrCreate(web_contents)) {
    bubble->ShowQrImportMode(std::move(candidate), page_has_otp_input);
  }
}

void ShowTotpStatusBubbleForWebContents(content::WebContents* web_contents,
                                        const std::string& title,
                                        const std::string& message,
                                        bool allow_rescan) {
  if (auto* bubble = TotpBubbleHost::GetInstance()->GetOrCreate(web_contents)) {
    bubble->ShowStatusMode(title, message, allow_rescan);
  }
}

bool IsTotpBubbleShowingForWebContents(content::WebContents* web_contents) {
  return TotpBubbleHost::GetInstance()->IsShowingFor(web_contents);
}

}  // namespace browseokay::totp
