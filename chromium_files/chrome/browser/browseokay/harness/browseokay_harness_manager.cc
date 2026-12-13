// Copyright 2026 Okayok AI

#include "chrome/browser/browseokay/harness/browseokay_harness_manager.h"

#include <array>
#include <cerrno>
#include <cstdlib>
#include <string_view>
#include <utility>
#include <vector>

#include "base/at_exit.h"
#include "base/base_paths.h"
#include "base/command_line.h"
#include "base/files/file_util.h"
#include "base/files/scoped_file.h"
#include "base/functional/bind.h"
#include "base/logging.h"
#include "base/path_service.h"
#include "base/posix/eintr_wrapper.h"
#include "base/process/kill.h"
#include "base/process/launch.h"
#include "base/process/process_handle.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "base/task/thread_pool.h"
#include "build/build_config.h"
#include "chrome/browser/browseokay/agent/agent_channel_server.h"
#include "chrome/browser/browseokay/shell/local_shell.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/common/chrome_switches.h"
#include "components/prefs/pref_service.h"
#include "content/public/browser/browser_thread.h"

#if BUILDFLAG(IS_POSIX)
#include <fcntl.h>
#include <signal.h>
#include <unistd.h>
#endif

namespace browseokay {
namespace {

constexpr char kDefaultChatModel[] = "cloud:deepseek/deepseek-v4.1-flash";
constexpr char kReadyPrefix[] = "dsh web: ";
constexpr char kInstallingPrefix[] = "dsh status: installing";
constexpr char kErrorPrefix[] = "dsh error: ";

base::FilePath BundleContentsDir() {
  base::FilePath exe_dir;
  if (!base::PathService::Get(base::DIR_EXE, &exe_dir)) {
    return base::FilePath();
  }
  // Browseokay.app/Contents/MacOS -> Contents
  return exe_dir.DirName();
}

base::FilePath AppSupportHarnessDir() {
  base::FilePath home;
  if (!base::PathService::Get(base::DIR_HOME, &home)) {
    return base::FilePath();
  }
#if BUILDFLAG(IS_MAC)
  return home.AppendASCII("Library")
      .AppendASCII("Application Support")
      .AppendASCII("Browseokay")
      .AppendASCII("harness");
#else
  return home.AppendASCII(".browseokay").AppendASCII("harness");
#endif
}

bool HasDshNodeModules(const base::FilePath& harness_dir) {
  if (!base::PathExists(harness_dir.AppendASCII("launch.mjs"))) {
    return false;
  }
  return base::PathExists(harness_dir.AppendASCII("node_modules")
                              .AppendASCII("@deepseek-ai")
                              .AppendASCII("dsh")
                              .AppendASCII("lib")
                              .AppendASCII("bin.js")) ||
         base::PathExists(harness_dir.AppendASCII("node_modules")
                              .AppendASCII(".bin")
                              .AppendASCII("dsh"));
}

base::FilePath ResolveNodeBinary() {
  const base::FilePath contents = BundleContentsDir();
  std::vector<base::FilePath> candidates;
  if (!contents.empty()) {
    candidates.push_back(contents.AppendASCII("Helpers")
                             .AppendASCII("browseokay-agent")
                             .AppendASCII("node"));
  }
  candidates.emplace_back(
      "/Volumes/Data1/workspace/okayok/.stage/browseokay-agent/Contents/"
      "Helpers/browseokay-agent/node");
  candidates.emplace_back("/opt/homebrew/bin/node");
  candidates.emplace_back("/usr/local/bin/node");

  for (const auto& candidate : candidates) {
    if (!candidate.empty() && base::PathExists(candidate)) {
      return candidate;
    }
  }
  return base::FilePath();
}

base::FilePath ResolveSkillDir() {
  const base::FilePath contents = BundleContentsDir();
  if (!contents.empty()) {
    base::FilePath bundled = contents.AppendASCII("Resources")
                                 .AppendASCII("browseokay-agent")
                                 .AppendASCII("skill-body");
    if (base::PathExists(bundled.AppendASCII("SKILL.md"))) {
      return bundled;
    }
  }
  base::FilePath stage_skill(
      "/Volumes/Data1/workspace/okayok/.stage/browseokay-agent/Contents/"
      "Resources/browseokay-agent/skill-body");
  if (base::PathExists(stage_skill.AppendASCII("SKILL.md"))) {
    return stage_skill;
  }
  return base::FilePath();
}

bool CopyTemplateFilesIfAvailable(const base::FilePath& src_dir,
                                  const base::FilePath& dst_dir) {
  static constexpr std::array<const char*, 3> kTemplateFiles = {
      "package.json",
      "browseokay.patch.yml",
      "launch.mjs",
  };
  for (const char* name : kTemplateFiles) {
    if (!base::PathExists(src_dir.AppendASCII(name))) {
      return false;
    }
  }
  if (!base::CreateDirectory(dst_dir)) {
    return false;
  }
  for (const char* name : kTemplateFiles) {
    if (!base::CopyFile(src_dir.AppendASCII(name), dst_dir.AppendASCII(name))) {
      return false;
    }
  }
  const base::FilePath skills_src = src_dir.AppendASCII("skills");
  if (base::DirectoryExists(skills_src)) {
    const base::FilePath skills_dst = dst_dir.AppendASCII("skills");
    base::DeletePathRecursively(skills_dst);
    base::CopyDirectory(skills_src, skills_dst, /*recursive=*/true);
  }
  const base::FilePath plugins_src = src_dir.AppendASCII("plugins");
  if (base::DirectoryExists(plugins_src)) {
    const base::FilePath plugins_dst = dst_dir.AppendASCII("plugins");
    base::DeletePathRecursively(plugins_dst);
    base::CopyDirectory(plugins_src, plugins_dst, /*recursive=*/true);
  }
  return true;
}

std::string ReadActiveChatModel(Profile* profile) {
  if (profile && profile->GetPrefs()) {
    std::string model = profile->GetPrefs()->GetString(kAiChatModelPref);
    if (!model.empty()) {
      return model;
    }
  }
  return kDefaultChatModel;
}

std::string SanitizeErrorLine(std::string_view line) {
  std::string out(line);
  // Defensive scrub: never retain query tokens if any leaked into an error line.
  size_t pos = out.find("?token=");
  if (pos != std::string::npos) {
    out.resize(pos);
    out.append("?token=[redacted]");
  }
  return out;
}

void ReadPipeLoop(base::ScopedFD read_fd,
                  base::WeakPtr<Profile> profile,
                  uint64_t generation,
                  base::RepeatingCallback<void(base::WeakPtr<Profile>, uint64_t)>
                      on_installing,
                  base::RepeatingCallback<void(base::WeakPtr<Profile>,
                                               uint64_t,
                                               GURL)> on_ready,
                  base::OnceCallback<void(base::WeakPtr<Profile>,
                                          uint64_t,
                                          std::string)> on_exited) {
  std::string pending;
  std::string last_error;
  std::array<char, 4096> buf;

  auto handle_line = [&](std::string_view raw_line) {
    std::string_view line =
        base::TrimWhitespaceASCII(raw_line, base::TRIM_TRAILING);
    if (line.empty()) {
      return;
    }
    if (line.starts_with(kReadyPrefix)) {
      std::string_view url_str = base::TrimWhitespaceASCII(
          line.substr(std::string_view(kReadyPrefix).size()), base::TRIM_ALL);
      GURL url(url_str);
      if (url.is_valid() && url.SchemeIs("http") && url.host() == "127.0.0.1") {
        content::GetUIThreadTaskRunner({})->PostTask(
            FROM_HERE, base::BindOnce(on_ready, profile, generation, url));
      }
      return;
    }
    if (line.starts_with(kInstallingPrefix)) {
      content::GetUIThreadTaskRunner({})->PostTask(
          FROM_HERE, base::BindOnce(on_installing, profile, generation));
      return;
    }
    if (line.starts_with(kErrorPrefix)) {
      last_error = SanitizeErrorLine(
          line.substr(std::string_view(kErrorPrefix).size()));
      return;
    }
    if (line.find("Error") != std::string_view::npos ||
        line.find("error") != std::string_view::npos ||
        line.find("ENOENT") != std::string_view::npos) {
      last_error = SanitizeErrorLine(line);
    }
  };

  while (true) {
    ssize_t n = HANDLE_EINTR(read(read_fd.get(), buf.data(), buf.size()));
    if (n <= 0) {
      break;
    }
    pending.append(buf.data(), static_cast<size_t>(n));
    size_t start = 0;
    while (true) {
      size_t nl = pending.find('\n', start);
      if (nl == std::string::npos) {
        if (start > 0) {
          pending.erase(0, start);
        }
        break;
      }
      handle_line(std::string_view(pending).substr(start, nl - start));
      start = nl + 1;
    }
  }
  if (!pending.empty()) {
    handle_line(pending);
  }

  content::GetUIThreadTaskRunner({})->PostTask(
      FROM_HERE,
      base::BindOnce(std::move(on_exited), profile, generation, last_error));
}

}  // namespace

BrowseokayHarnessManager::ProfileState::ProfileState(Profile* profile)
    : profile(profile) {}

BrowseokayHarnessManager::ProfileState::~ProfileState() = default;

// static
BrowseokayHarnessManager* BrowseokayHarnessManager::GetInstance() {
  static base::NoDestructor<BrowseokayHarnessManager> instance;
  return instance.get();
}

BrowseokayHarnessManager::BrowseokayHarnessManager() {
  BrowseokayAccountService::GetInstance()->AddObserver(this);
  base::AtExitManager::RegisterCallback(&BrowseokayHarnessManager::OnAtExit,
                                        this);
}

BrowseokayHarnessManager::~BrowseokayHarnessManager() {
  BrowseokayAccountService::GetInstance()->RemoveObserver(this);
  StopAll();
}

// static
void BrowseokayHarnessManager::OnAtExit(void* param) {
  auto* self = static_cast<BrowseokayHarnessManager*>(param);
  if (!self) {
    return;
  }
#if BUILDFLAG(IS_POSIX)
  base::AutoLock lock(self->live_pids_lock_);
  for (base::ProcessId pid : self->live_pids_) {
    if (pid > 0) {
      kill(pid, SIGTERM);
    }
  }
  self->live_pids_.clear();
#endif
}

// static
BrowseokayHarnessManager::ResolvedRuntime
BrowseokayHarnessManager::ResolveRuntimeOnWorker() {
  ResolvedRuntime result;
  result.node_path = ResolveNodeBinary();
  if (result.node_path.empty()) {
    result.error = "未找到内置 Node.js 运行时，无法启动 DeepSeek Harness。";
    return result;
  }
  result.skill_dir = ResolveSkillDir();

  if (const char* env_dir = std::getenv("BROWSEOKAY_HARNESS_DIR");
      env_dir && *env_dir) {
    base::FilePath dir(env_dir);
    if (base::PathExists(dir.AppendASCII("launch.mjs"))) {
      result.harness_dir = dir;
      return result;
    }
  }

  const base::FilePath app_support_dir = AppSupportHarnessDir();
  if (!app_support_dir.empty() && HasDshNodeModules(app_support_dir)) {
    // Keep launch.mjs / patch in sync with staged templates if bundled.
    const base::FilePath contents = BundleContentsDir();
    if (!contents.empty()) {
      CopyTemplateFilesIfAvailable(contents.AppendASCII("Resources")
                                       .AppendASCII("browseokay-agent")
                                       .AppendASCII("harness"),
                                   app_support_dir);
    }
    result.harness_dir = app_support_dir;
    return result;
  }

  // Dev workspace fallback when running from out/Dist inside the repo.
  base::FilePath exe_dir;
  if (base::PathService::Get(base::DIR_EXE, &exe_dir)) {
    base::FilePath cursor = exe_dir;
    for (int i = 0; i < 10; ++i) {
      base::FilePath candidate =
          cursor.AppendASCII("browseokay-app").AppendASCII("harness");
      if (HasDshNodeModules(candidate)) {
        result.harness_dir = candidate;
        return result;
      }
      base::FilePath parent = cursor.DirName();
      if (parent == cursor) {
        break;
      }
      cursor = parent;
    }
  }
  base::FilePath dev_ws(
      "/Volumes/Data1/workspace/okayok/browseokay-app/harness");
  if (HasDshNodeModules(dev_ws)) {
    result.harness_dir = dev_ws;
    return result;
  }

  // Packaged app path: stage template files into Application Support so
  // launch.mjs can install `@deepseek-ai/dsh` on demand.
  const base::FilePath contents = BundleContentsDir();
  if (!contents.empty() && !app_support_dir.empty()) {
    const base::FilePath staged_templates = contents.AppendASCII("Resources")
                                                .AppendASCII("browseokay-agent")
                                                .AppendASCII("harness");
    if (CopyTemplateFilesIfAvailable(staged_templates, app_support_dir)) {
      result.harness_dir = app_support_dir;
      return result;
    }
  }

  result.error =
      "未找到 DeepSeek Harness 启动模板（Resources/browseokay-agent/harness）。";
  return result;
}

void BrowseokayHarnessManager::AddObserver(Observer* observer) {
  observers_.AddObserver(observer);
}

void BrowseokayHarnessManager::RemoveObserver(Observer* observer) {
  observers_.RemoveObserver(observer);
}

HarnessSnapshot BrowseokayHarnessManager::GetSnapshot(Profile* profile) const {
  auto it = states_.find(profile);
  if (it != states_.end()) {
    return it->second->snapshot;
  }
  HarnessSnapshot s;
  s.model_id = ReadActiveChatModel(profile);
  s.signed_in = BrowseokayAccountService::GetInstance()->IsSignedIn(profile);
  return s;
}

void BrowseokayHarnessManager::EnsureStarted(Profile* profile) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  if (!profile) {
    return;
  }
  ProfileState* state = GetOrCreateState(profile);
  switch (state->snapshot.status) {
    case HarnessStatus::kReady:
      NotifyObservers(profile, state->snapshot);
      return;
    case HarnessStatus::kStarting:
    case HarnessStatus::kInstalling:
      return;
    case HarnessStatus::kIdle:
    case HarnessStatus::kError:
      StartInternal(profile);
      return;
  }
}

void BrowseokayHarnessManager::Restart(Profile* profile) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  if (!profile) {
    return;
  }
  StopProfile(profile);
  StartInternal(profile);
}

void BrowseokayHarnessManager::StopProfile(Profile* profile) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  auto it = states_.find(profile);
  if (it == states_.end()) {
    return;
  }
  ProfileState* state = it->second.get();
  ++state->generation;
  TerminateStateProcess(state);
  state->snapshot.status = HarnessStatus::kIdle;
  state->snapshot.url = GURL();
  state->snapshot.message.clear();
  NotifyObservers(profile, state->snapshot);
}

void BrowseokayHarnessManager::StopAll() {
  for (auto& [profile, state] : states_) {
    ++state->generation;
    TerminateStateProcess(state.get());
  }
}

void BrowseokayHarnessManager::OnAccountChanged(const AccountState& state) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  std::vector<Profile*> to_restart;
  for (const auto& [profile, pstate] : states_) {
    const bool now_signed_in =
        BrowseokayAccountService::GetInstance()->IsSignedIn(profile);
    if (now_signed_in != pstate->snapshot.signed_in &&
        pstate->snapshot.status != HarnessStatus::kIdle) {
      to_restart.push_back(profile);
    }
  }
  for (Profile* profile : to_restart) {
    Restart(profile);
  }
}

void BrowseokayHarnessManager::OnProfileWillBeDestroyed(Profile* profile) {
  auto it = states_.find(profile);
  if (it == states_.end()) {
    return;
  }
  ++it->second->generation;
  TerminateStateProcess(it->second.get());
  profile->RemoveObserver(this);
  states_.erase(it);
}

BrowseokayHarnessManager::ProfileState*
BrowseokayHarnessManager::GetOrCreateState(Profile* profile) {
  auto it = states_.find(profile);
  if (it != states_.end()) {
    return it->second.get();
  }
  auto owned = std::make_unique<ProfileState>(profile);
  ProfileState* state = owned.get();
  profile->AddObserver(this);
  if (profile->GetPrefs()) {
    state->pref_registrar = std::make_unique<PrefChangeRegistrar>();
    state->pref_registrar->Init(profile->GetPrefs());
    state->pref_registrar->Add(
        kAiChatModelPref,
        base::BindRepeating(&BrowseokayHarnessManager::OnChatModelPrefChanged,
                            weak_factory_.GetWeakPtr(), profile));
  }
  states_.emplace(profile, std::move(owned));
  return state;
}

void BrowseokayHarnessManager::OnChatModelPrefChanged(Profile* profile) {
  auto it = states_.find(profile);
  if (it == states_.end() ||
      it->second->snapshot.status == HarnessStatus::kIdle) {
    return;
  }
  Restart(profile);
}

void BrowseokayHarnessManager::StartInternal(Profile* profile) {
  ProfileState* state = GetOrCreateState(profile);
  const uint64_t generation = ++state->generation;
  state->snapshot.status = HarnessStatus::kStarting;
  state->snapshot.url = GURL();
  state->snapshot.model_id = ReadActiveChatModel(profile);
  state->snapshot.signed_in =
      BrowseokayAccountService::GetInstance()->IsSignedIn(profile);
  state->snapshot.message = "正在准备 Browseokay AI...";
  NotifyObservers(profile, state->snapshot);

  BrowseokayAccountService::GetInstance()->GetBearerToken(
      profile,
      base::BindOnce(&BrowseokayHarnessManager::OnBearerTokenResolved,
                     weak_factory_.GetWeakPtr(), profile->GetWeakPtr(),
                     generation));
}

void BrowseokayHarnessManager::OnBearerTokenResolved(
    base::WeakPtr<Profile> profile_weak,
    uint64_t generation,
    std::string bearer_token) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  Profile* profile = profile_weak.get();
  if (!profile) {
    return;
  }
  auto it = states_.find(profile);
  if (it == states_.end() || it->second->generation != generation) {
    return;
  }
  const std::string model_id = ReadActiveChatModel(profile);
  base::ThreadPool::PostTaskAndReplyWithResult(
      FROM_HERE, {base::MayBlock(), base::TaskPriority::USER_VISIBLE},
      base::BindOnce(&BrowseokayHarnessManager::ResolveRuntimeOnWorker),
      base::BindOnce(&BrowseokayHarnessManager::OnRuntimeResolved,
                     weak_factory_.GetWeakPtr(), profile_weak, generation,
                     model_id, std::move(bearer_token)));
}

void BrowseokayHarnessManager::OnRuntimeResolved(
    base::WeakPtr<Profile> profile_weak,
    uint64_t generation,
    std::string model_id,
    std::string bearer_token,
    ResolvedRuntime runtime) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  Profile* profile = profile_weak.get();
  if (!profile) {
    return;
  }
  auto it = states_.find(profile);
  if (it == states_.end() || it->second->generation != generation) {
    return;
  }
  ProfileState* state = it->second.get();
  if (!runtime.error.empty() || runtime.node_path.empty() ||
      runtime.harness_dir.empty()) {
    state->snapshot.status = HarnessStatus::kError;
    state->snapshot.message =
        runtime.error.empty() ? "DeepSeek Harness 运行时不可用。" : runtime.error;
    NotifyObservers(profile, state->snapshot);
    return;
  }

#if BUILDFLAG(IS_POSIX)
  std::array<int, 2> pipe_fds = {-1, -1};
  if (pipe(pipe_fds.data()) != 0) {
    state->snapshot.status = HarnessStatus::kError;
    state->snapshot.message = "无法创建 DeepSeek Harness 输出管道。";
    NotifyObservers(profile, state->snapshot);
    return;
  }
  base::ScopedFD read_fd(pipe_fds[0]);
  base::ScopedFD write_fd(pipe_fds[1]);
  fcntl(read_fd.get(), F_SETFD, FD_CLOEXEC);

  base::CommandLine cmd(runtime.node_path);
  cmd.AppendArgPath(runtime.harness_dir.AppendASCII("launch.mjs"));
  cmd.AppendArg("--port");
  cmd.AppendArg("0");
  cmd.AppendArg("--parent-pid");
  cmd.AppendArg(base::NumberToString(base::GetCurrentProcId()));
  cmd.AppendArg("--data-dir");
  cmd.AppendArgPath(profile->GetPath().AppendASCII("browseokay_harness_data"));

  base::LaunchOptions options;
  options.current_directory = runtime.harness_dir;
  options.clear_environment = false;
  options.fds_to_remap.emplace_back(write_fd.get(), STDOUT_FILENO);
  options.fds_to_remap.emplace_back(write_fd.get(), STDERR_FILENO);

  options.environment["BROWSEOKAY_AI_CHAT_MODEL"] = model_id;
  if (!bearer_token.empty()) {
    options.environment["BROWSEOKAY_AUTH_TOKEN"] = bearer_token;
  }
  if (!runtime.skill_dir.empty()) {
    options.environment["BROWSEOKAY_EGO_SKILL_DIR"] =
        runtime.skill_dir.value();
  }
  base::FilePath sock_path =
      base::CommandLine::ForCurrentProcess()->GetSwitchValuePath(
          switches::kBrowseokayAgentSock);
  if (sock_path.empty()) {
    sock_path = AgentChannelServer::DefaultSocketPath();
  }
  if (!sock_path.empty()) {
    options.environment["BROWSEOKAY_AGENT_SOCK"] = sock_path.value();
  }

  base::Process proc = base::LaunchProcess(cmd, options);
  write_fd.reset();  // Close parent's write end so child exit yields EOF.

  if (!proc.IsValid()) {
    state->snapshot.status = HarnessStatus::kError;
    state->snapshot.message = "无法拉起 DeepSeek Harness 子进程。";
    NotifyObservers(profile, state->snapshot);
    return;
  }

  TrackPid(proc.Pid());
  state->process = std::move(proc);

  base::ThreadPool::PostTask(
      FROM_HERE,
      {base::MayBlock(), base::TaskShutdownBehavior::CONTINUE_ON_SHUTDOWN},
      base::BindOnce(
          &ReadPipeLoop, std::move(read_fd), profile_weak, generation,
          base::BindRepeating(&BrowseokayHarnessManager::OnHarnessInstalling,
                              weak_factory_.GetWeakPtr()),
          base::BindRepeating(&BrowseokayHarnessManager::OnHarnessReady,
                              weak_factory_.GetWeakPtr()),
          base::BindOnce(&BrowseokayHarnessManager::OnHarnessExited,
                         weak_factory_.GetWeakPtr())));
#else
  state->snapshot.status = HarnessStatus::kError;
  state->snapshot.message = "当前平台暂未实现 DeepSeek Harness 进程托管。";
  NotifyObservers(profile, state->snapshot);
#endif
}

void BrowseokayHarnessManager::OnHarnessInstalling(
    base::WeakPtr<Profile> profile_weak,
    uint64_t generation) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  Profile* profile = profile_weak.get();
  if (!profile) {
    return;
  }
  auto it = states_.find(profile);
  if (it == states_.end() || it->second->generation != generation) {
    return;
  }
  it->second->snapshot.status = HarnessStatus::kInstalling;
  it->second->snapshot.message =
      "首次启动正在安装 @deepseek-ai/dsh 运行时依赖...";
  NotifyObservers(profile, it->second->snapshot);
}

void BrowseokayHarnessManager::OnHarnessReady(
    base::WeakPtr<Profile> profile_weak,
    uint64_t generation,
    GURL url) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  Profile* profile = profile_weak.get();
  if (!profile) {
    return;
  }
  auto it = states_.find(profile);
  if (it == states_.end() || it->second->generation != generation) {
    return;
  }
  it->second->snapshot.status = HarnessStatus::kReady;
  it->second->snapshot.url = std::move(url);
  it->second->snapshot.message.clear();
  NotifyObservers(profile, it->second->snapshot);
}

void BrowseokayHarnessManager::OnHarnessExited(
    base::WeakPtr<Profile> profile_weak,
    uint64_t generation,
    std::string error_message) {
  DCHECK_CURRENTLY_ON(content::BrowserThread::UI);
  Profile* profile = profile_weak.get();
  if (!profile) {
    return;
  }
  auto it = states_.find(profile);
  if (it == states_.end() || it->second->generation != generation) {
    return;
  }
  ProfileState* state = it->second.get();
  if (state->process.IsValid()) {
    UntrackPid(state->process.Pid());
    base::EnsureProcessTerminated(std::move(state->process));
  }
  state->snapshot.status = HarnessStatus::kError;
  state->snapshot.url = GURL();
  state->snapshot.message = error_message.empty()
                                ? "DeepSeek Harness 进程已退出，请点击重试。"
                                : std::move(error_message);
  NotifyObservers(profile, state->snapshot);
}

void BrowseokayHarnessManager::TrackPid(base::ProcessId pid) {
  if (pid <= 0) {
    return;
  }
  base::AutoLock lock(live_pids_lock_);
  live_pids_.insert(pid);
}

void BrowseokayHarnessManager::UntrackPid(base::ProcessId pid) {
  if (pid <= 0) {
    return;
  }
  base::AutoLock lock(live_pids_lock_);
  live_pids_.erase(pid);
}

void BrowseokayHarnessManager::TerminateStateProcess(ProfileState* state) {
  if (!state || !state->process.IsValid()) {
    return;
  }
  const base::ProcessId pid = state->process.Pid();
  UntrackPid(pid);
#if BUILDFLAG(IS_POSIX)
  if (pid > 0) {
    kill(pid, SIGTERM);
  }
#endif
  base::EnsureProcessTerminated(std::move(state->process));
}

void BrowseokayHarnessManager::NotifyObservers(
    Profile* profile,
    const HarnessSnapshot& snapshot) {
  for (Observer& observer : observers_) {
    observer.OnHarnessStateChanged(profile, snapshot);
  }
}

}  // namespace browseokay
