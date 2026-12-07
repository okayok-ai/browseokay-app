// Copyright 2026 Okayok AI

#include "chrome/browser/browseokay/download/space_download.h"

#include <utility>

#include "base/files/file_path.h"
#include "base/files/file_util.h"
#include "base/functional/bind.h"
#include "base/strings/string_number_conversions.h"
#include "base/task/thread_pool.h"
#include "base/values.h"
#include "chrome/browser/browseokay/space/space.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/browseokay/space/space_service.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/browser_window/public/global_browser_collection.h"
#include "components/download/public/common/download_interrupt_reasons.h"
#include "components/download/public/common/download_item.h"
#include "components/download/public/common/download_target_info.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/download_item_utils.h"
#include "content/public/browser/download_manager.h"
#include "content/public/browser/web_contents.h"
#include "net/base/filename_util.h"

namespace browseokay {
namespace {

Space* SpaceForWebContents(content::WebContents* contents) {
  if (!contents) {
    return nullptr;
  }
  BrowserWindowInterface* browser =
      GlobalBrowserCollection::GetInstance()->FindBrowserWithTab(contents);
  if (!browser) {
    return nullptr;
  }
  return SpaceService::GetInstance()->FindSpaceByBrowser(browser);
}

Space* SpaceForDownload(download::DownloadItem* item) {
  if (!item) {
    return nullptr;
  }
  return SpaceForWebContents(content::DownloadItemUtils::GetWebContents(item));
}

bool IsSpaceDownloadControlled(const Space* space) {
  return space && (space->IsAssignedToAgent() ||
                   space->download_behavior() != SpaceDownloadBehavior::kDefault);
}

base::FilePath DirectoryFor(const Space& space) {
  if ((space.download_behavior() == SpaceDownloadBehavior::kAllow ||
       space.download_behavior() == SpaceDownloadBehavior::kAllowAndName) &&
      !space.explicit_download_path().empty()) {
    return base::FilePath::FromUTF8Unsafe(space.explicit_download_path());
  }
  if (!space.private_download_directory().empty()) {
    return space.private_download_directory();
  }
  if (space.browser() && space.browser()->GetProfile()) {
    return space.browser()
        ->GetProfile()
        ->GetPath()
        .AppendASCII("BrowseokaySpaceDownloads")
        .AppendASCII(base::NumberToString(space.id()));
  }
  return base::FilePath();
}

base::FilePath SuggestedName(download::DownloadItem* item,
                             SpaceDownloadBehavior behavior,
                             const base::FilePath& directory) {
  if (behavior == SpaceDownloadBehavior::kAllowAndName) {
    return directory.AppendASCII(item->GetGuid());
  }
  const base::FilePath generated = net::GenerateFileName(
      item->GetURL(), item->GetContentDisposition(), std::string(),
      item->GetSuggestedFilename(), item->GetMimeType(),
      /*default_name=*/"download");
  return directory.Append(generated);
}

}  // namespace

void ApplySpaceDownloadBehavior(Space& space, const base::DictValue& message) {
  const base::DictValue* params = message.FindDict("params");
  const std::string* behavior =
      params ? params->FindString("behavior") : nullptr;
  const std::string* path =
      params ? params->FindString("downloadPath") : nullptr;
  SpaceDownloadBehavior parsed = SpaceDownloadBehavior::kDefault;
  if (behavior) {
    if (*behavior == "allow") {
      parsed = SpaceDownloadBehavior::kAllow;
    } else if (*behavior == "allowAndName") {
      parsed = SpaceDownloadBehavior::kAllowAndName;
    } else if (*behavior == "deny") {
      parsed = SpaceDownloadBehavior::kDeny;
    }
  }
  space.SetDownloadBehavior(parsed, path ? *path : std::string());
}

bool CancelSpaceDownload(Space& space, const std::string& guid) {
  if (guid.empty() || !space.browser() || !space.browser()->GetProfile()) {
    return false;
  }
  content::DownloadManager* manager =
      space.browser()->GetProfile()->GetDownloadManager();
  if (!manager) {
    return false;
  }
  download::DownloadItem* item = manager->GetDownloadByGuid(guid);
  if (!item) {
    return false;
  }
  content::WebContents* contents =
      content::DownloadItemUtils::GetWebContents(item);
  if (SpaceForWebContents(contents) != &space) {
    return false;
  }
  item->Cancel(/*user_cancel=*/true);
  return true;
}

void AssignPrivateDownloadDirectory(Space& space,
                                   const base::FilePath& profile_path) {
  if (profile_path.empty()) {
    return;
  }
  space.SetPrivateDownloadDirectory(
      profile_path.AppendASCII("BrowseokaySpaceDownloads")
          .AppendASCII(base::NumberToString(space.id())));
}

void DeletePrivateDownloadDirectory(const Space& space) {
  const base::FilePath dir = space.private_download_directory();
  if (dir.empty()) {
    return;
  }
  // Close runs on the UI thread; directory deletion is blocking IO.
  base::ThreadPool::PostTask(
      FROM_HERE, {base::MayBlock(), base::TaskPriority::BEST_EFFORT},
      base::BindOnce(
          [](base::FilePath path) { base::DeletePathRecursively(path); },
          dir));
}

bool MaybeDetermineSpaceDownloadTarget(
    download::DownloadItem* item,
    download::DownloadTargetCallback* callback) {
  Space* space = SpaceForDownload(item);
  if (!IsSpaceDownloadControlled(space) || !callback) {
    return false;
  }
  if (space->download_behavior() == SpaceDownloadBehavior::kDeny) {
    download::DownloadTargetInfo target_info;
    target_info.interrupt_reason =
        download::DOWNLOAD_INTERRUPT_REASON_USER_CANCELED;
    std::move(*callback).Run(std::move(target_info));
    return true;
  }

  const base::FilePath directory = DirectoryFor(*space);
  if (directory.empty()) {
    return false;
  }
  const base::FilePath suggested =
      SuggestedName(item, space->download_behavior(), directory);
  download::DownloadTargetCallback done = std::move(*callback);
  // CreateDirectory is blocking; the UI thread disallows it.
  base::ThreadPool::PostTaskAndReplyWithResult(
      FROM_HERE, {base::MayBlock()},
      base::BindOnce(
          [](base::FilePath dir) { return base::CreateDirectory(dir); },
          directory),
      base::BindOnce(
          [](download::DownloadTargetCallback callback, base::FilePath target,
             bool created) {
            download::DownloadTargetInfo target_info;
            if (!created) {
              target_info.interrupt_reason =
                  download::DOWNLOAD_INTERRUPT_REASON_FILE_ACCESS_DENIED;
              std::move(callback).Run(std::move(target_info));
              return;
            }
            target_info.target_path = target;
            target_info.intermediate_path =
                target.AddExtension(FILE_PATH_LITERAL(".crdownload"));
            target_info.display_name = target.BaseName();
            target_info.danger_type =
                download::DOWNLOAD_DANGER_TYPE_NOT_DANGEROUS;
            target_info.target_disposition =
                download::DownloadItem::TARGET_DISPOSITION_OVERWRITE;
            std::move(callback).Run(std::move(target_info));
          },
          std::move(done), suggested));
  return true;
}

bool SpaceDownloadCompletesWithoutPrompt(download::DownloadItem* item) {
  return IsSpaceDownloadControlled(SpaceForDownload(item));
}

}  // namespace browseokay
