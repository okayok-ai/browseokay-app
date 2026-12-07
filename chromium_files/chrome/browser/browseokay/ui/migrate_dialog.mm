// Copyright 2026 Okayok AI

#include "chrome/browser/browseokay/ui/migrate_dialog.h"

#import <Cocoa/Cocoa.h>

#include <memory>
#include <string>
#include <utility>

#include "base/functional/bind.h"
#include "base/location.h"
#include "base/memory/raw_ptr.h"
#include "base/no_destructor.h"
#include "base/scoped_observation.h"
#include "base/task/sequenced_task_runner.h"
#include "chrome/browser/profiles/profile.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/web_contents.h"
#include "content/public/browser/web_contents_delegate.h"
#include "content/public/common/referrer.h"
#include "ui/base/page_transition_types.h"
#include "ui/compositor/layer.h"
#include "ui/display/display.h"
#include "ui/display/screen.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/gfx/geometry/rounded_corners_f.h"
#include "ui/views/controls/webview/webview.h"
#include "ui/views/layout/fill_layout.h"
#include "ui/views/widget/widget.h"
#include "ui/views/widget/widget_delegate.h"
#include "ui/views/widget/widget_observer.h"
#include "url/gurl.h"

namespace browseokay {
namespace {

constexpr int kDialogWidth = 880;
constexpr int kDialogHeight = 560;
constexpr float kCornerRadius = 18.0f;

GURL UrlForMode(const std::string& mode) {
  if (mode == "onboarding") {
    return GURL("chrome://browseokay-spaces/migrate.html?onboarding=1");
  }
  if (mode == "export") {
    return GURL("chrome://browseokay-spaces/migrate.html?mode=export");
  }
  return GURL("chrome://browseokay-spaces/migrate.html?mode=import");
}

class MigrateDialogContentsDelegate : public content::WebContentsDelegate {
 public:
  MigrateDialogContentsDelegate() = default;
  ~MigrateDialogContentsDelegate() override = default;

  bool HandleContextMenu(content::RenderFrameHost& render_frame_host,
                         const content::ContextMenuParams& params) override {
    return true;
  }
};

class MigrateDialogController : public views::WidgetObserver {
 public:
  static MigrateDialogController* GetInstance() {
    static base::NoDestructor<MigrateDialogController> instance;
    return instance.get();
  }

  void Show(Profile* profile, const std::string& mode) {
    if (!profile) {
      return;
    }
    const GURL target_url = UrlForMode(mode);

    if (widget_ && !widget_->IsClosed()) {
      if (web_contents_ && current_mode_ != mode) {
        current_mode_ = mode;
        web_contents_->GetController().LoadURL(
            target_url, content::Referrer(),
            ui::PAGE_TRANSITION_AUTO_TOPLEVEL, std::string());
      }
      widget_->Show();
      widget_->Activate();
      if (web_view_) {
        web_view_->RequestFocus();
      }
      return;
    }

    Reset();
    current_mode_ = mode;

    delegate_ = std::make_unique<views::WidgetDelegate>();
    delegate_->SetCanResize(false);
    delegate_->SetShowTitle(false);
    delegate_->SetShowCloseButton(false);

    content::WebContents::CreateParams wc_params(profile);
    wc_params.initially_hidden = false;
    web_contents_delegate_ = std::make_unique<MigrateDialogContentsDelegate>();
    web_contents_ = content::WebContents::Create(wc_params);
    web_contents_->SetDelegate(web_contents_delegate_.get());
    web_contents_->SetSupportsDraggableRegions(true);

    auto web_view = std::make_unique<views::WebView>(profile);
    web_view->SetWebContents(web_contents_.get());
    web_view->SetPaintToLayer();
    if (ui::Layer* layer = web_view->layer()) {
      layer->SetFillsBoundsOpaquely(false);
      layer->SetMasksToBounds(true);
      layer->SetRoundedCornerRadius(gfx::RoundedCornersF(kCornerRadius));
      layer->SetIsFastRoundedCorner(true);
    }
    web_view_ = delegate_->SetContentsView(std::move(web_view));

    views::Widget::InitParams params(
        views::Widget::InitParams::CLIENT_OWNS_WIDGET,
        views::Widget::InitParams::TYPE_WINDOW_FRAMELESS);
    params.delegate = delegate_.get();
    params.opacity = views::Widget::InitParams::WindowOpacity::kTranslucent;
    params.shadow_type = views::Widget::InitParams::ShadowType::kDrop;
    params.activatable = views::Widget::InitParams::Activatable::kYes;

    gfx::Rect work_area(0, 0, 1440, 900);
    if (display::Screen* screen = display::Screen::Get()) {
      work_area = screen->GetPrimaryDisplay().work_area();
    }
    params.bounds = gfx::Rect(
        work_area.x() + (work_area.width() - kDialogWidth) / 2,
        work_area.y() + (work_area.height() - kDialogHeight) / 2, kDialogWidth,
        kDialogHeight);

    widget_ = std::make_unique<views::Widget>();
    widget_->Init(std::move(params));
    widget_observation_.Observe(widget_.get());

    if (gfx::NativeWindow native_win = widget_->GetNativeWindow()) {
      if (NSWindow* ns_win = native_win.GetNativeNSWindow()) {
        [ns_win setBackgroundColor:[NSColor clearColor]];
        [ns_win setOpaque:NO];
        [ns_win setHasShadow:YES];
        [ns_win setMovableByWindowBackground:YES];
      }
    }

    web_contents_->GetController().LoadURL(target_url, content::Referrer(),
                                           ui::PAGE_TRANSITION_AUTO_TOPLEVEL,
                                           std::string());
    widget_->Show();
    widget_->Activate();
    if (web_view_) {
      web_view_->RequestFocus();
    }
  }

  bool Close() {
    if (!widget_ || widget_->IsClosed()) {
      return false;
    }
    widget_->Close();
    return true;
  }

  void OnWidgetDestroying(views::Widget* widget) override {
    if (widget != widget_.get()) {
      return;
    }
    if (web_view_) {
      web_view_->SetWebContents(nullptr);
      web_view_ = nullptr;
    }
    if (web_contents_) {
      web_contents_->SetDelegate(nullptr);
    }
  }

  void OnWidgetDestroyed(views::Widget* widget) override {
    if (widget != widget_.get()) {
      return;
    }
    widget_observation_.Reset();
    web_view_ = nullptr;
    current_mode_.clear();

    // Defer destroying the CLIENT_OWNS_WIDGET Widget and its WebContents until
    // views::Widget::HandleWidgetDestroyed() finishes unwinding.
    auto web_contents = std::move(web_contents_);
    auto web_contents_delegate = std::move(web_contents_delegate_);
    auto retained_widget = std::move(widget_);
    auto delegate = std::move(delegate_);
    if (base::SequencedTaskRunner::HasCurrentDefault()) {
      base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
          FROM_HERE,
          base::BindOnce(
              [](std::unique_ptr<content::WebContents> wc,
                 std::unique_ptr<MigrateDialogContentsDelegate> wc_delegate,
                 std::unique_ptr<views::Widget> w,
                 std::unique_ptr<views::WidgetDelegate> d) {
                wc.reset();
                wc_delegate.reset();
                w.reset();
                d.reset();
              },
              std::move(web_contents), std::move(web_contents_delegate),
              std::move(retained_widget), std::move(delegate)));
    }
  }

 private:
  friend class base::NoDestructor<MigrateDialogController>;
  MigrateDialogController() = default;
  ~MigrateDialogController() override = default;

  void Reset() {
    widget_observation_.Reset();
    if (web_view_) {
      web_view_->SetWebContents(nullptr);
      web_view_ = nullptr;
    }
    if (web_contents_) {
      web_contents_->SetDelegate(nullptr);
    }
    web_contents_.reset();
    web_contents_delegate_.reset();
    widget_.reset();
    delegate_.reset();
    current_mode_.clear();
  }

  std::unique_ptr<views::WidgetDelegate> delegate_;
  std::unique_ptr<views::Widget> widget_;
  base::ScopedObservation<views::Widget, views::WidgetObserver>
      widget_observation_{this};
  std::unique_ptr<MigrateDialogContentsDelegate> web_contents_delegate_;
  std::unique_ptr<content::WebContents> web_contents_;
  raw_ptr<views::WebView> web_view_ = nullptr;
  std::string current_mode_;
};

}  // namespace

void ShowMigrateDialog(Profile* profile, const std::string& mode) {
  MigrateDialogController::GetInstance()->Show(profile, mode);
}

bool CloseMigrateDialog() {
  return MigrateDialogController::GetInstance()->Close();
}

}  // namespace browseokay
