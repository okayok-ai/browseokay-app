// Copyright 2026 Okayok AI
// Phase 1: global Space registry — ego task-space bridge (design §5.4 / M1).

#ifndef CHROME_BROWSER_BROWSEOKAY_SPACE_SPACE_SERVICE_H_
#define CHROME_BROWSER_BROWSEOKAY_SPACE_SPACE_SERVICE_H_

#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <unordered_set>
#include <vector>

#include "base/callback_list.h"
#include "base/functional/callback.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "base/no_destructor.h"
#include "base/time/time.h"
#include "base/timer/timer.h"
#include "base/values.h"
#include "chrome/browser/browseokay/space/space.h"
#include "ui/gfx/geometry/rect.h"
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

struct ClosedSpaceSnapshot {
  ClosedSpaceSnapshot();
  ~ClosedSpaceSnapshot();
  ClosedSpaceSnapshot(const ClosedSpaceSnapshot&);
  ClosedSpaceSnapshot(ClosedSpaceSnapshot&&);
  ClosedSpaceSnapshot& operator=(ClosedSpaceSnapshot&&);

  int id = 0;
  std::string name;
  std::string ownership;
  std::string profile_id;
  bool pinned = false;
  std::vector<std::string> urls;
  int active_index = 0;
};

struct UndoCloseInfo {
  int token = 0;
  int count = 0;
  std::string label;
};

struct SpaceTabSnapshot {
  int index = 0;
  std::string title;
  std::string url;
  bool active = false;
};

struct OtherProfileRunningSummary {
  std::string profile_id;
  std::string profile_name;
  int running_count = 0;
};

// One row in the Space overview. Copied so the card list does not hold
// Space pointers across a dialog or a window close.
struct SpaceCardSnapshot {
  SpaceCardSnapshot();
  ~SpaceCardSnapshot();
  SpaceCardSnapshot(const SpaceCardSnapshot&);
  SpaceCardSnapshot(SpaceCardSnapshot&&);
  SpaceCardSnapshot& operator=(SpaceCardSnapshot&&);

  int id = 0;
  std::string name;
  TaskStatus task_status = TaskStatus::kNone;
  std::string ownership;
  bool user_in_control = false;
  std::string agent_task_state;
  bool pinned = false;
  bool detached = false;
  bool window_open = false;
  std::string profile_id;
  std::string profile_name;
  int tab_count = 0;
  std::string active_title;
  std::string active_url;
  std::vector<SpaceTabSnapshot> tabs;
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

  // Domain-locked zero-leak TOTP autofill for Agent automation.
  void FillTotpForAgent(std::optional<int> selected_space_id,
                        std::optional<std::string> account_hint,
                        ValueCallback callback);

  // Domain-locked live TOTP code read for Agent automation (opt-in setting).
  void GetTotpCodeForAgent(std::optional<int> selected_space_id,
                           std::optional<std::string> account_hint,
                           ValueCallback callback);

  // M3: mouse highlight / animated agent cursor at CSS viewport coords.
  base::Value AnimationHighlightMouseToPosition(
      std::optional<int> selected_space_id,
      double x,
      double y,
      const std::optional<std::string>& label = std::nullopt);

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
  bool ReorderSpaces(const std::vector<int>& ordered_ids);
  // task_only false: close non-task, non-pinned windows. |keep_open| (the
  // window the user clicked from) stays; other visible windows do not.
  // task_only true: stop active tasks and close task windows, skip pinned.
  void CloseSpaces(bool task_only,
                   BrowserWindowInterface* keep_open = nullptr);
  void CloseOtherSpaces(BrowserWindowInterface* host_browser,
                        int keep_space_id);
  void CloseSpaceWithUndo(int space_id);
  int UndoLastCloseSpaces(BrowserWindowInterface* host_browser);
  UndoCloseInfo GetUndoCloseInfo() const;
  UndoCloseInfo GetUndoCloseInfoForProfile(const std::string& profile_id) const;
  bool MoveTabsToSpace(BrowserWindowInterface* host_browser,
                       int source_space_id,
                       const std::vector<int>& tab_indices,
                       int target_space_id);
  // forward: next space (⌥⇥). false: previous space (⌥⇧⇥).
  void CycleSpace(BrowserWindowInterface* current, bool forward = true);
  // ⌥1–9: jump directly to visible Space |index| (0-based) in |current|'s
  // Profile.
  void SelectSpaceByIndex(BrowserWindowInterface* current, int index);
  // Toggle explicit side-by-side detached window mode for |space_id|.
  void ToggleSpaceDetached(BrowserWindowInterface* host_browser, int space_id);
  // Raise an active/open browser window belonging to |profile_id|.
  void FocusProfileWindow(const std::string& profile_id);
  BrowserWindowInterface* EnsureSpaceWindow(Space* space, bool activate);

  Space* FindSpace(int id);
  const Space* FindSpace(int id) const;
  Space* FindSpaceByBrowser(BrowserWindowInterface* browser);
  bool is_swapping_stage() const { return swapping_stage_; }

  std::vector<SpaceCardSnapshot> SpaceCardSnapshots() const;
  std::vector<SpaceCardSnapshot> SpaceCardSnapshotsForProfile(
      const std::string& profile_id) const;
  std::vector<OtherProfileRunningSummary> OtherProfilesRunningAgents(
      const std::string& exclude_profile_id) const;

  // Show and activate the Space window for an overview card.
  void ShowSpace(int id);
  // Pre-warms |target_id| directly behind |from_browser| at the exact same
  // stage frame while the zoom animation plays so promotion is zero-flash.
  void PrepareSpaceSwitch(BrowserWindowInterface* from_browser, int target_id);
  // Single-window stage switch: atomically promotes target Space at
  // |from_browser|'s exact window frame and parks |from_browser| resident.
  void SwitchToSpaceFrom(BrowserWindowInterface* from_browser, int target_id);
  // Single-window in-place Space swap (leaves Spaces Overview open until JS
  // cross-fade calls hideSpaces so iOS zoom transition melts seamlessly).
  void SwitchSpaceInPlace(BrowserWindowInterface* from_browser, int target_id);
  // Creates a new user Space inside |from_browser|'s single stage window
  // (cross-profile falls back to CreateUserSpaceFrom).
  void CreateUserSpaceInPlace(
      BrowserWindowInterface* from_browser,
      const std::optional<std::string>& profile_id = std::nullopt);
  // Adopt a plain startup user window into the Space registry on first
  // Spaces UI interaction (never called during headless/agent smokes).
  Space* EnsureBrowserIsSpace(BrowserWindowInterface* browser);
  // Count of currently active (running / need-action) agent task spaces, shown
  // on the top-right Spaces circular badge (1, 2, ...).
  int ActiveAgentTaskCount() const;
  int ActiveAgentTaskCountForProfile(const std::string& profile_id) const;

  void ShowSpacesManager(BrowserWindowInterface* browser);
  void HideSpacesManager(BrowserWindowInterface* browser, bool animate = true);
  void ToggleSpacesManager(BrowserWindowInterface* browser);
  bool IsSpacesManagerOpen(BrowserWindowInterface* browser) const;
  void DispatchOverviewCommand(BrowserWindowInterface* browser,
                               const std::string& command,
                               int arg);
  SpaceOverlayView* FindOverlayForBrowser(BrowserWindowInterface* browser) const;
  void OnOverlayDestroyed(SpaceOverlayView* overlay);

  // Full-window snapshot (tabstrip + toolbar + page) cached on the Space.
  void CaptureWindowThumbnail(
      int space_id,
      BrowserWindowInterface* browser,
      base::OnceCallback<void(const std::string&)> callback);
  std::string GetCachedThumbnail(int space_id) const;

  // Multi-account support: switch a Space to another Profile (carrying over
  // its open tabs into that account's isolated session) or create a new
  // Chromium Profile and assign/open a Space in it.
  void SwitchSpaceProfile(BrowserWindowInterface* host_browser,
                          int space_id,
                          const std::string& target_profile_id,
                          bool reopen_overview = true);
  void CreateAccountAndApply(BrowserWindowInterface* host_browser,
                             std::optional<int> target_space_id,
                             const std::string& account_name,
                             bool reopen_overview = true);

  // Subscribe to Space lifecycle / status / pin / rename changes.
  base::CallbackListSubscription RegisterSpacesChangedCallback(
      base::RepeatingClosure callback);
  void RefreshAllOverlays();
  void NotifySpacesChanged();

  // Asynchronous thumbnail of the Space's active tab surface (UI thread,
  // exactly once; empty bitmap on failure/closed window). Used by the overview
  // cards. The Space may be erased while the copy is in flight.
  void CaptureThumbnail(int space_id,
                        gfx::Size size,
                        base::OnceCallback<void(const SkBitmap&)> callback);

  // Space cards close immediately; there is no second confirmation.
  bool ConfirmSpaceWindowClose(BrowserWindowInterface* browser);

  // Called when a BrowserWindowInterface registered to a Space is destroyed.
  void OnSpaceBrowserClosed(int id);

  // File > New Space / Spaces WebUI "+". User-owned window, shown & activated.
  BrowserWindowInterface* CreateUserSpace(
      Profile* profile,
      const std::optional<std::string>& profile_id = std::nullopt);
  // Single-window stage creation: creates a new user Space inside
  // |from_browser|'s exact frame and hides |from_browser| cleanly.
  void CreateUserSpaceFrom(
      BrowserWindowInterface* from_browser,
      const std::optional<std::string>& profile_id = std::nullopt);
  // Two-phase zero-flash user Space creation for the Spaces "+" card:
  // PrepareNewUserSpace creates & pre-warms the new window directly behind
  // |from_browser| at t=0 of the zoom animation; CommitNewUserSpace atomically
  // promotes it on landing.
  void PrepareNewUserSpace(
      BrowserWindowInterface* from_browser,
      const std::optional<std::string>& profile_id = std::nullopt);
  void CommitNewUserSpace(BrowserWindowInterface* from_browser);
  void DuplicateSpace(BrowserWindowInterface* host_browser, int space_id);

  // Tab context menu: "Move to new Space".
  void CreateUserSpaceWithTabs(BrowserWindowInterface* source_browser,
                               const std::vector<int>& indices);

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

  // Explicit Agent control overlay lifecycle for user Spaces and workspace
  // operations (NTP organization, bookmarks, preferences).
  base::Value BeginAgentControl(std::optional<int> selected_space_id,
                                const base::DictValue& options);
  base::Value EndAgentControl(std::optional<int> selected_space_id,
                              const base::DictValue& options);
  // Non-blocking user recording observer hook so CDP recording attaches
  // without activating the takeover scrim.
  base::Value BeginUserRecording(std::optional<int> selected_space_id,
                                 const base::DictValue& options);
  base::Value EndUserRecording(std::optional<int> selected_space_id,
                               const base::DictValue& options);
  base::Value GetActiveBrowserContext(std::optional<int> selected_space_id,
                                      const base::DictValue& options);
  Space* GetActiveContextSpace(
      const std::optional<std::string>& profile_id = std::nullopt);
  bool AcquireWorkspaceAgentControl(
      std::optional<int> selected_space_id,
      const std::optional<std::string>& profile_id,
      const std::string& title,
      const std::string& status,
      base::Value* error_out);

 private:
  friend class base::NoDestructor<SpaceService>;
  SpaceService();
  ~SpaceService();

  base::Value ErrorResult(const std::string& message,
                          const std::string& error_code) const;
  base::Value RejectResult(const std::string& message,
                           const std::string& error_code) const;
  base::Value SuccessTask(const Space& space) const;

  struct TemporaryControlLease;

  void MarkBrowserRetiring(BrowserWindowInterface* browser);

  Space* RequireSelectedSpace(std::optional<int> selected_space_id,
                              base::Value* error_out);
  bool EnsureAgentControl(Space& space, base::Value* error_out);
  Space* ResolveWorkspaceControlSpace(
      std::optional<int> preferred_space_id,
      const std::optional<std::string>& profile_id);
  void ReleaseTemporaryControlLease(int space_id, bool clear_stop_guard);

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
  void EnsureSpaceOrderLoaded();
  void PersistSpaceOrder();
  void AppendSpaceToOrder(int id);
  void EraseSpaceFromOrder(int id);
  std::vector<int> OrderedVisibleSpaceIds() const;
  std::vector<int> OrderedVisibleSpaceIdsForProfile(
      const std::string& profile_id) const;
  bool HasVisibleStageSpaceForProfile(
      const std::string& profile_id,
      BrowserWindowInterface* exclude_browser = nullptr) const;
  BrowserWindowInterface* FindStageBrowserForProfile(
      const std::string& profile_id) const;
  bool SwapStageSpace(BrowserWindowInterface* stage_browser,
                      Space* from_space,
                      Space* to_space,
                      bool ensure_ntp_if_empty = true);
  void SwitchToSpaceInternal(BrowserWindowInterface* from_browser,
                             int target_id,
                             bool keep_overview_open);
  // Single source of truth reconciler for staged OS window visibility per
  // profile: ensures at most/least one non-detached open Space is visible on
  // stage and natively hides all others via ui::BaseWindow::Hide().
  void SyncStageForProfile(const std::string& profile_id,
                           int preferred_space_id = 0,
                           bool activate_active = true,
                           int keep_prewarmed_space_id = 0);
  void AdoptOpenBrowsersForProfile(const std::string& profile_id);
  gfx::Rect StageBoundsForProfile(const std::string& profile_id) const;
  void SetStageBoundsForProfile(const std::string& profile_id,
                                const gfx::Rect& bounds);
  void RememberClosedSpace(const Space& space);
  void RemoveClosedRecord(const Space& space);
  Profile* ProfileForSpace(const Space& space);

  void LoadProfileByIdAsync(const std::string& profile_id,
                            base::OnceCallback<void(Profile*)> callback);
  void FinishCreateUserSpaceFrom(
      base::WeakPtr<BrowserWindowInterface> from_browser,
      gfx::Rect stage_bounds,
      Profile* profile);
  void FinishSwitchSpaceProfile(int space_id,
                                gfx::Rect stage_bounds,
                                bool was_visible,
                                bool reopen_overview,
                                Profile* target_profile);

  void FinishPrepareNewUserSpace(
      base::WeakPtr<BrowserWindowInterface> from_browser,
      gfx::Rect stage_bounds,
      Profile* profile);

  int next_id_ = 1;
  int undo_token_ = 0;
  uint64_t overview_show_gen_ = 0;
  bool close_prompt_open_ = false;
  bool swapping_stage_ = false;
  std::map<const BrowserWindowInterface*, base::CallbackListSubscription>
      retiring_browsers_;
  std::unordered_set<std::string> closed_loaded_profiles_;
  bool space_order_loaded_ = false;
  int prepared_new_space_id_ = 0;
  bool commit_new_space_pending_ = false;
  base::WeakPtr<BrowserWindowInterface> prepared_new_space_from_;
  std::map<std::string, int> active_stage_space_id_by_profile_;
  std::map<std::string, gfx::Rect> active_stage_bounds_by_profile_;
  std::vector<int> space_order_;
  std::vector<ClosedSpaceSnapshot> last_closed_spaces_;
  std::map<int, std::unique_ptr<Space>> spaces_;
  std::map<int, std::unique_ptr<TemporaryControlLease>> temporary_control_leases_;
  std::map<raw_ptr<BrowserWindowInterface>, raw_ptr<SpaceOverlayView>>
      browser_overlays_;
  base::RepeatingClosureList spaces_changed_callbacks_;
  base::WeakPtrFactory<SpaceService> weak_factory_{this};
};

}  // namespace browseokay

#endif  // CHROME_BROWSER_BROWSEOKAY_SPACE_SPACE_SERVICE_H_
