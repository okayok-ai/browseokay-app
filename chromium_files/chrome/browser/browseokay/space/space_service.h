// Copyright 2026 Okayok AI
// Phase 1: global Space registry — ego task-space bridge (design §5.4 / M1).

#ifndef CHROME_BROWSER_BROWSEOKAY_SPACE_SPACE_SERVICE_H_
#define CHROME_BROWSER_BROWSEOKAY_SPACE_SPACE_SERVICE_H_

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "base/functional/callback.h"
#include "base/memory/weak_ptr.h"
#include "base/no_destructor.h"
#include "base/values.h"
#include "chrome/browser/browseokay/space/space.h"
#include "ui/gfx/geometry/size.h"

class SkBitmap;

class BrowserWindowInterface;
class Profile;
struct NavigateParams;

namespace content {
class WebContents;
}

namespace views {
class View;
}

namespace browseokay {

class Space;
struct SnapshotOptions;

// One row in the Space overview. Copied so the card list does not hold
// Space pointers across a dialog or a window close.
struct SpaceCardSnapshot {
  int id = 0;
  std::string name;
  TaskStatus task_status = TaskStatus::kNone;
  std::string ownership;
  bool pinned = false;
  bool window_open = false;
};

class SpaceService {
 public:
  static SpaceService* GetInstance();

  SpaceService(const SpaceService&) = delete;
  SpaceService& operator=(const SpaceService&) = delete;

  using ValueCallback = base::OnceCallback<void(base::Value)>;

  // ego.listTaskSpaces → {taskSpaces:[...]}
  base::Value ListTaskSpaces();

  // ego.createTaskSpace(name, profileId?) → {id,taskId,name} | {error,error_code}
  base::Value CreateTaskSpace(const std::string& name,
                              const std::optional<std::string>& profile_id);

  // ego.claimTaskSpace(id, name?) → {id,taskId,name} | {error,error_code}
  base::Value ClaimTaskSpace(int id, const std::optional<std::string>& name);

  // Task-scoped ops use |selected_space_id|. Missing selection → NOT_SELECTED.
  base::Value CloseTaskSpace(std::optional<int> selected_space_id);
  base::Value CompleteTaskSpace(std::optional<int> selected_space_id);
  base::Value HandOffTaskSpace(std::optional<int> selected_space_id);
  base::Value TakeOverTaskSpace(std::optional<int> selected_space_id);
  base::Value SetAgentTaskState(std::optional<int> selected_space_id,
                                const std::string& state);
  base::Value CreateTab(std::optional<int> selected_space_id,
                        const std::string& url);
  base::Value ListTabs(std::optional<int> selected_space_id);

  // M2: async ego.snapshot — callback receives {content,refs} or __reject__.
  void TakeSnapshot(std::optional<int> selected_space_id,
                    SnapshotOptions options,
                    ValueCallback callback);

  // M3: mouse highlight at CSS viewport coords (chrome overlay preferred).
  base::Value AnimationHighlightMouseToPosition(
      std::optional<int> selected_space_id,
      double x,
      double y);

  // ego.markTaskSpaceError(message) → "task space marked as error."
  base::Value MarkTaskSpaceError(std::optional<int> selected_space_id,
                                 const std::string& message);

  // ego.deleteSpaces(options). Pinned spaces are skipped, same as batch close.
  // Running spaces are reported in skippedRunningSpaceIds and kept.
  base::Value DeleteSpaces(const base::DictValue& options);

  // ego.showAgentGesture(command). Drives on-screen feedback.
  base::Value ShowAgentGesture(std::optional<int> selected_space_id,
                               const base::DictValue& command);

  void SetSpacePinned(int id, bool pinned);
  // Overview card / context menu entry point. Persists the pin bit.
  void SetPinned(int space_id, bool pinned);
  bool RenameSpace(int id, const std::string& name);
  // task_only false: close non-task, non-pinned windows.
  // task_only true: stop active tasks and close task windows, skip pinned.
  // Windows close; Spaces stay in the registry.
  void CloseSpaces(bool task_only);
  void CycleSpace(BrowserWindowInterface* current);
  BrowserWindowInterface* EnsureSpaceWindow(Space* space, bool activate);

  Space* FindSpace(int id);
  const Space* FindSpace(int id) const;
  Space* FindSpaceByBrowser(BrowserWindowInterface* browser);

  std::vector<SpaceCardSnapshot> SpaceCardSnapshots() const;

  // Show and activate the Space window for an overview card.
  void ShowSpace(int id);

  // Asynchronous thumbnail of the Space's active tab surface (UI thread,
  // exactly once; empty bitmap on failure/closed window). Used by the overview
  // cards. The Space may be erased while the copy is in flight.
  void CaptureThumbnail(int space_id,
                        gfx::Size size,
                        base::OnceCallback<void(const SkBitmap&)> callback);

  // Ego close copy, before the Space window is allowed to close.
  // True when this browser is not a Space, or the user accepted.
  bool ConfirmSpaceWindowClose(BrowserWindowInterface* browser);

  // Called when a BrowserWindowInterface registered to a Space is destroyed.
  void OnSpaceBrowserClosed(int id);

  // File > New Space. User-owned window, shown and activated.
  BrowserWindowInterface* CreateUserSpace(Profile* profile);

  // Keep window.open / new-window navigations inside the Space window.
  void ContainSpaceNavigation(NavigateParams* params);

  // Persist / restore Space ids via SessionService window extra_data (§5.4).
  void PersistSpace(const Space& space);
  void AdoptRestoredBrowser(
      BrowserWindowInterface* browser,
      const std::map<std::string, std::string>& extra_data);

  // browser_view InitViews hook: parent overlay under contents region.
  void MaybeAttachOverlayViews(BrowserWindowInterface* browser,
                               views::View* contents_parent);

  // Overlay takeover button → manual_takeover / takeOver / claim.
  void HandleOverlayTakeOverPressed(int space_id);

  // Overlay Stop button. Ends the task as Failed and returns the Space
  // to the user. There is no separate ego.* stop command.
  void HandleOverlayStopPressed(int space_id);

  // UserControlTracker / state mutations that need session + overlay sync.
  void OnSpaceControlChanged(Space& space);

  // Device chooser UI hook (bluetooth/usb/serial/hid).
  void NotifyDeviceChooserShown(content::WebContents* contents,
                                const std::string& reason);

 private:
  friend class base::NoDestructor<SpaceService>;
  SpaceService();
  ~SpaceService();

  base::Value ErrorResult(const std::string& message,
                          const std::string& error_code) const;
  base::Value RejectResult(const std::string& message,
                           const std::string& error_code) const;
  base::Value SuccessTask(const Space& space) const;

  Space* RequireSelectedSpace(std::optional<int> selected_space_id,
                              base::Value* error_out);
  bool EnsureAgentControl(Space& space, base::Value* error_out);

  // Resolves profileId: omitted / "" / "default" → last-used profile.
  Profile* ResolveProfile(const std::optional<std::string>& profile_id,
                          base::Value* error_out);
  bool IsNameInUse(const std::string& name, std::optional<int> except_id) const;

  Space* RegisterSpace(int id,
                       std::string name,
                       std::string created_by,
                       std::string ownership,
                       std::string profile_basename,
                       std::string profile_display_name,
                       BrowserWindowInterface* browser);

  void EnsureClosedSpacesLoaded();
  void RememberClosedSpace(const Space& space);
  void RemoveClosedRecord(const Space& space);
  Profile* ProfileForSpace(const Space& space);

  int next_id_ = 1;
  bool close_prompt_open_ = false;
  bool closed_loaded_ = false;
  std::map<int, std::unique_ptr<Space>> spaces_;
  base::WeakPtrFactory<SpaceService> weak_factory_{this};
};

}  // namespace browseokay

#endif  // CHROME_BROWSER_BROWSEOKAY_SPACE_SPACE_SERVICE_H_
