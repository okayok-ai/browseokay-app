// Copyright 2026 Okayok AI
// Phase 1: global Space registry — ego task-space bridge (design §5.4 / M1).

#ifndef CHROME_BROWSER_BROWSEOKAY_SPACE_SPACE_SERVICE_H_
#define CHROME_BROWSER_BROWSEOKAY_SPACE_SPACE_SERVICE_H_

#include <map>
#include <memory>
#include <optional>
#include <string>

#include "base/functional/callback.h"
#include "base/memory/weak_ptr.h"
#include "base/no_destructor.h"
#include "base/values.h"

class Profile;

namespace browseokay {

class Space;
struct SnapshotOptions;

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

  // M3: mouse highlight at CSS viewport coords (page overlay via JS).
  base::Value AnimationHighlightMouseToPosition(
      std::optional<int> selected_space_id,
      double x,
      double y);

  Space* FindSpace(int id);
  const Space* FindSpace(int id) const;

  // Called when a BrowserWindowInterface registered to a Space is destroyed.
  void OnSpaceBrowserClosed(int id);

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

  int next_id_ = 1;
  std::map<int, std::unique_ptr<Space>> spaces_;
  base::WeakPtrFactory<SpaceService> weak_factory_{this};
};

}  // namespace browseokay

#endif  // CHROME_BROWSER_BROWSEOKAY_SPACE_SPACE_SERVICE_H_
