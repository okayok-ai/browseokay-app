// Copyright 2026 Okayok AI
// Phase 1 M2: AnnotatedPageContent → ego {content, refs} (design §5.5).

#ifndef CHROME_BROWSER_BROWSEOKAY_SNAPSHOT_SNAPSHOT_BUILDER_H_
#define CHROME_BROWSER_BROWSEOKAY_SNAPSHOT_SNAPSHOT_BUILDER_H_

#include <optional>
#include <string>

#include "base/values.h"
#include "components/optimization_guide/content/browser/page_content_proto_provider.h"

namespace browseokay {

// Options mirror ego.snapshot(options?) (native-bindings-api).
struct SnapshotOptions {
  // "full_page" | "only_within_viewport" | "subtree"
  std::string scope = "full_page";
  // backendNodeId for subtree scope.
  std::optional<int> root_backend_node_id;
  bool include_action_marks = true;
  bool interactive_only = false;
  bool include_stable_locator = false;
  // 0 = unlimited.
  int max_result_length = 0;
  // Disambiguates subtree root when the same backendNodeId exists in
  // more than one frame. Only valid with scope "subtree".
  std::optional<std::string> frame_id;
};

// ok is false when ego.snapshot would throw EGO_INVALID_ARGUMENT.
// |error| is the native message in that case.
struct ParsedSnapshotOptions {
  bool ok = false;
  SnapshotOptions options;
  std::string error;
};

ParsedSnapshotOptions ParseSnapshotOptions(const base::ListValue& params);

// Converts APC into ego snapshot payload {content, refs} or
// {"__reject__":true,"message":...,"error_code":...}.
base::Value BuildEgoSnapshot(
    const optimization_guide::AIPageContentResult& result,
    const SnapshotOptions& options);

}  // namespace browseokay

#endif  // CHROME_BROWSER_BROWSEOKAY_SNAPSHOT_SNAPSHOT_BUILDER_H_
