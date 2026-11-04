// Copyright 2026 Okayok AI
// Per-Space download directory (design §5.3 / §5.4). One Space does not
// override another Space's Page.setDownloadBehavior.

#ifndef CHROME_BROWSER_BROWSEOKAY_DOWNLOAD_SPACE_DOWNLOAD_H_
#define CHROME_BROWSER_BROWSEOKAY_DOWNLOAD_SPACE_DOWNLOAD_H_

#include <string>

#include "components/download/public/common/download_target_info.h"

namespace base {
class DictValue;
class FilePath;
}  // namespace base

namespace download {
class DownloadItem;
}  // namespace download

namespace browseokay {

class Space;

// CDP Browser.setDownloadBehavior / Page.setDownloadBehavior for this Space.
// |message| is the CDP request object (method + params).
void ApplySpaceDownloadBehavior(Space& space, const base::DictValue& message);

// Browser.cancelDownload. True when a matching in-progress item was canceled.
bool CancelSpaceDownload(Space& space, const std::string& guid);

// Profile-path directory removed on close. Not the CDP allowAndName path.
void AssignPrivateDownloadDirectory(Space& space, const base::FilePath& profile_path);
void DeletePrivateDownloadDirectory(const Space& space);

// ChromeDownloadManagerDelegate hook. True when |callback| was consumed.
bool MaybeDetermineSpaceDownloadTarget(
    download::DownloadItem* item,
    download::DownloadTargetCallback* callback);

// Space downloads finish without a save prompt so the Space directory stays
// the only destination.
bool SpaceDownloadCompletesWithoutPrompt(download::DownloadItem* item);

}  // namespace browseokay

#endif  // CHROME_BROWSER_BROWSEOKAY_DOWNLOAD_SPACE_DOWNLOAD_H_
