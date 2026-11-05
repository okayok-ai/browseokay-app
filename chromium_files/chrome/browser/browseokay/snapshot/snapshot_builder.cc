// Copyright 2026 Okayok AI
// Faithful ego snapshot text/refs from AnnotatedPageContent.

#include "chrome/browser/browseokay/snapshot/snapshot_builder.h"

#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/containers/flat_map.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "chrome/browser/browseokay/agent/ego_errors.h"
#include "content/public/browser/render_frame_host.h"
#include "components/optimization_guide/proto/features/common_quality_data.pb.h"

namespace browseokay {
namespace {

using optimization_guide::proto::AXRole;
using optimization_guide::proto::AnnotatedPageContent;
using optimization_guide::proto::ContentAttributeType;
using optimization_guide::proto::ContentAttributes;
using optimization_guide::proto::ContentNode;
using optimization_guide::proto::FormControlType;

base::Value Reject(const std::string& message, const std::string& code) {
  base::DictValue dict;
  dict.Set("__reject__", true);
  dict.Set("message", message);
  dict.Set("error_code", code);
  return base::Value(std::move(dict));
}

bool IsWhitespaceOnly(std::string_view text) {
  std::string trimmed(text);
  trimmed = std::string(base::TrimWhitespaceASCII(trimmed, base::TRIM_ALL));
  // Strip NBSP (UTF-8 C2 A0) if present as sole content.
  base::ReplaceSubstringsAfterOffset(&trimmed, 0, "\xC2\xA0", "");
  trimmed = std::string(base::TrimWhitespaceASCII(trimmed, base::TRIM_ALL));
  return trimmed.empty();
}

std::string FormControlRole(FormControlType type) {
  switch (type) {
    case FormControlType::FORM_CONTROL_TYPE_INPUT_CHECKBOX:
      return "checkbox";
    case FormControlType::FORM_CONTROL_TYPE_INPUT_RADIO:
      return "radio";
    case FormControlType::FORM_CONTROL_TYPE_SELECT_ONE:
    case FormControlType::FORM_CONTROL_TYPE_SELECT_MULTIPLE:
      return "combobox";
    case FormControlType::FORM_CONTROL_TYPE_TEXT_AREA:
    case FormControlType::FORM_CONTROL_TYPE_CONTENT_EDITABLE:
      return "textbox";
    case FormControlType::FORM_CONTROL_TYPE_BUTTON_BUTTON:
    case FormControlType::FORM_CONTROL_TYPE_BUTTON_SUBMIT:
    case FormControlType::FORM_CONTROL_TYPE_BUTTON_RESET:
    case FormControlType::FORM_CONTROL_TYPE_BUTTON_POPOVER:
    case FormControlType::FORM_CONTROL_TYPE_INPUT_BUTTON:
    case FormControlType::FORM_CONTROL_TYPE_INPUT_SUBMIT:
    case FormControlType::FORM_CONTROL_TYPE_INPUT_RESET:
    case FormControlType::FORM_CONTROL_TYPE_INPUT_IMAGE:
    case FormControlType::FORM_CONTROL_TYPE_INPUT_FILE:
      return "button";
    case FormControlType::FORM_CONTROL_TYPE_INPUT_RANGE:
      return "slider";
    default:
      return "textbox";
  }
}

std::string AxRoleName(AXRole role) {
  switch (role) {
    case AXRole::AX_ROLE_BUTTON:
      return "button";
    case AXRole::AX_ROLE_LINK:
      return "link";
    case AXRole::AX_ROLE_TEXTFIELD:
    case AXRole::AX_ROLE_TEXTFIELDWITHCOMBOBOX:
    case AXRole::AX_ROLE_SEARCHBOX:
      return "textbox";
    case AXRole::AX_ROLE_CHECKBOX:
      return "checkbox";
    case AXRole::AX_ROLE_RADIOBUTTON:
      return "radio";
    case AXRole::AX_ROLE_COMBOBOXMENUBUTTON:
    case AXRole::AX_ROLE_COMBOBOXGROUPING:
      return "combobox";
    case AXRole::AX_ROLE_HEADING:
      return "heading";
    case AXRole::AX_ROLE_IMAGE:
      return "image";
    case AXRole::AX_ROLE_IFRAME:
    case AXRole::AX_ROLE_IFRAMEPRESENTATIONAL:
      return "iframe";
    case AXRole::AX_ROLE_LISTITEM:
      return "listitem";
    case AXRole::AX_ROLE_LIST:
    case AXRole::AX_ROLE_LISTBOX:
      return "list";
    case AXRole::AX_ROLE_CELL:
    case AXRole::AX_ROLE_GRIDCELL:
      return "cell";
    case AXRole::AX_ROLE_ROW:
      return "row";
    case AXRole::AX_ROLE_TABLE:
    case AXRole::AX_ROLE_GRID:
      return "table";
    case AXRole::AX_ROLE_DIALOG:
    case AXRole::AX_ROLE_ALERTDIALOG:
      return "dialog";
    case AXRole::AX_ROLE_MENU:
      return "menu";
    case AXRole::AX_ROLE_MENUITEM:
      return "menuitem";
    case AXRole::AX_ROLE_TAB:
      return "tab";
    case AXRole::AX_ROLE_TABPANEL:
      return "tabpanel";
    case AXRole::AX_ROLE_SWITCH:
      return "switch";
    case AXRole::AX_ROLE_SLIDER:
      return "slider";
    case AXRole::AX_ROLE_PROGRESSINDICATOR:
      return "progressbar";
    case AXRole::AX_ROLE_ROOTWEBAREA:
      return "root";
    case AXRole::AX_ROLE_CANVAS:
      return "canvas";
    case AXRole::AX_ROLE_NONE:
      return {};
    default:
      return {};
  }
}

std::string AttributeTypeRole(ContentAttributeType type) {
  switch (type) {
    case ContentAttributeType::CONTENT_ATTRIBUTE_ROOT:
      return "root";
    case ContentAttributeType::CONTENT_ATTRIBUTE_CONTAINER:
      return "container";
    case ContentAttributeType::CONTENT_ATTRIBUTE_IFRAME:
      return "iframe";
    case ContentAttributeType::CONTENT_ATTRIBUTE_PARAGRAPH:
      return "paragraph";
    case ContentAttributeType::CONTENT_ATTRIBUTE_HEADING:
      return "heading";
    case ContentAttributeType::CONTENT_ATTRIBUTE_TEXT:
      return "text";
    case ContentAttributeType::CONTENT_ATTRIBUTE_ANCHOR:
      return "link";
    case ContentAttributeType::CONTENT_ATTRIBUTE_IMAGE:
      return "image";
    case ContentAttributeType::CONTENT_ATTRIBUTE_SVG_ROOT:
      return "svg_root";
    case ContentAttributeType::CONTENT_ATTRIBUTE_CANVAS:
      return "canvas";
    case ContentAttributeType::CONTENT_ATTRIBUTE_VIDEO:
      return "video";
    case ContentAttributeType::CONTENT_ATTRIBUTE_ORDERED_LIST:
    case ContentAttributeType::CONTENT_ATTRIBUTE_UNORDERED_LIST:
      return "list";
    case ContentAttributeType::CONTENT_ATTRIBUTE_LIST_ITEM:
      return "listitem";
    case ContentAttributeType::CONTENT_ATTRIBUTE_FORM:
      return "form";
    case ContentAttributeType::CONTENT_ATTRIBUTE_TABLE:
      return "table";
    case ContentAttributeType::CONTENT_ATTRIBUTE_TABLE_ROW:
      return "row";
    case ContentAttributeType::CONTENT_ATTRIBUTE_TABLE_CELL:
      return "cell";
    case ContentAttributeType::CONTENT_ATTRIBUTE_DIALOG_MODAL:
    case ContentAttributeType::CONTENT_ATTRIBUTE_DIALOG_MODELESS:
      return "dialog";
    case ContentAttributeType::CONTENT_ATTRIBUTE_FORM_CONTROL:
      return "textbox";
    default:
      return "generic";
  }
}

struct IntermediateNode {
  std::string role;
  std::string name;
  std::optional<int> backend_node_id;
  // Empty = main frame (omit frameId in refs).
  std::string frame_id;
  bool actionable = false;
  bool structural_keep = false;
  std::optional<int> ref_id;
  std::string loc;
  std::vector<std::unique_ptr<IntermediateNode>> children;
};

bool HasClickability(const ContentAttributes& attrs) {
  return !attrs.interaction_info().clickability_reasons().empty() ||
         attrs.interaction_info().is_clickable() ||
         attrs.interaction_info().is_focusable() ||
         attrs.interaction_info().is_tabbable();
}

bool IntersectsViewport(const ContentAttributes& attrs,
                        const optimization_guide::proto::BoundingRect& viewport,
                        bool filter_viewport) {
  if (!filter_viewport) {
    return true;
  }
  if (!attrs.has_geometry()) {
    return false;
  }
  const auto& box = attrs.geometry().visible_bounding_box();
  if (box.width() <= 0 || box.height() <= 0) {
    return false;
  }
  const int left = box.x();
  const int top = box.y();
  const int right = left + box.width();
  const int bottom = top + box.height();
  const int v_left = viewport.x();
  const int v_top = viewport.y();
  const int v_right = v_left + viewport.width();
  const int v_bottom = v_top + viewport.height();
  return !(right <= v_left || left >= v_right || bottom <= v_top ||
           top >= v_bottom);
}

std::string NodeName(const ContentAttributes& attrs) {
  if (attrs.has_label() && !attrs.label().empty()) {
    return attrs.label();
  }
  if (attrs.has_text_data() && !attrs.text_data().text_content().empty()) {
    return attrs.text_data().text_content();
  }
  if (attrs.has_image_data() && !attrs.image_data().image_caption().empty()) {
    return attrs.image_data().image_caption();
  }
  if (attrs.has_form_control_data()) {
    const auto& fc = attrs.form_control_data();
    if (!fc.field_name().empty()) {
      return fc.field_name();
    }
    if (!fc.placeholder().empty()) {
      return fc.placeholder();
    }
    if (!fc.field_value().empty()) {
      return fc.field_value();
    }
  }
  return {};
}

std::string NodeRole(const ContentAttributes& attrs) {
  if (attrs.has_aria_role()) {
    std::string ax = AxRoleName(attrs.aria_role());
    if (!ax.empty()) {
      return ax;
    }
  }
  if (attrs.attribute_type() ==
          ContentAttributeType::CONTENT_ATTRIBUTE_FORM_CONTROL &&
      attrs.has_form_control_data()) {
    return FormControlRole(attrs.form_control_data().form_control_type());
  }
  return AttributeTypeRole(attrs.attribute_type());
}

bool IsStructuralKeepRole(const std::string& role) {
  return role == "root" || role == "iframe" || role == "image" ||
         role == "svg_root" || role == "canvas" || role == "listitem" ||
         role == "cell" || role == "video";
}

bool IsActionableType(ContentAttributeType type) {
  return type == ContentAttributeType::CONTENT_ATTRIBUTE_ANCHOR ||
         type == ContentAttributeType::CONTENT_ATTRIBUTE_FORM_CONTROL ||
         type == ContentAttributeType::CONTENT_ATTRIBUTE_IFRAME;
}

std::string IframeDocumentToken(const ContentAttributes& attrs) {
  if (attrs.attribute_type() ==
          ContentAttributeType::CONTENT_ATTRIBUTE_IFRAME &&
      attrs.has_iframe_data() && attrs.iframe_data().has_frame_data() &&
      attrs.iframe_data().frame_data().has_document_identifier()) {
    return attrs.iframe_data()
        .frame_data()
        .document_identifier()
        .serialized_token();
  }
  return {};
}

// APC names documents with DocumentIdentifier.serialized_token, a random
// browser-process token (components/optimization_guide/content/browser/
// page_content_proto_provider.cc:702-707). CDP clients such as ego-browser's
// element-resolver key iframe sessions by CDP frame id, which is
// IdentifiersFactory::IdFromToken(RenderFrameHost::GetDevToolsFrameToken())
// (third_party/blink/renderer/core/inspector/identifiers_factory.cc:88-116).
// AIPageContentResult::document_identifiers is documented to map the
// serialized token back to a document specifically so callers can translate
// frame identifiers (page_content_proto_provider.h, "A map from a serialized
// unguessable token to the document pointer"); it is filled for every frame
// the extraction saw, including OOPIFs (page_content_proto_provider.cc:
// 471-487). Without this translation refs.frameId is a token the SDK can
// never find in its frame graph, so it skips its own backfill
// (browseokay-agent/package/ego-browser/src/snapshot-result.ts:318-327).
using CdpFrameIds = base::flat_map<std::string, std::string>;

CdpFrameIds BuildCdpFrameIds(
    const optimization_guide::AIPageContentResult& result) {
  CdpFrameIds ids;
  for (const auto& [token, weak_document] : result.document_identifiers) {
    content::RenderFrameHost* render_frame_host =
        weak_document.AsRenderFrameHostIfValid();
    if (!render_frame_host) {
      // Document went away during extraction. Omitting frameId is valid
      // (native-snapshot-ref-requirement.md: "It may be omitted for the
      // top-level document") and the SDK backfills single-owner backend ids.
      continue;
    }
    const base::UnguessableToken& frame_token =
        render_frame_host->GetDevToolsFrameToken();
    if (frame_token.is_empty()) {
      continue;
    }
    ids[token] = frame_token.ToString();
  }
  return ids;
}

std::string CdpFrameIdFor(const CdpFrameIds& cdp_frame_ids,
                          const std::string& document_token) {
  if (document_token.empty()) {
    return {};
  }
  auto it = cdp_frame_ids.find(document_token);
  return it == cdp_frame_ids.end() ? std::string() : it->second;
}

// |frame_id| is the document that contains |node|. Children of an iframe
// belong to that iframe's document token.
void FindBackendMatches(const ContentNode& node,
                        const std::string& frame_id,
                        const CdpFrameIds& cdp_frame_ids,
                        int backend_id,
                        const std::optional<std::string>& required_frame,
                        std::vector<const ContentNode*>* matches) {
  const ContentAttributes& attrs = node.content_attributes();
  if (attrs.has_common_ancestor_dom_node_id() &&
      attrs.common_ancestor_dom_node_id() == backend_id &&
      (!required_frame.has_value() ||
       *required_frame == CdpFrameIdFor(cdp_frame_ids, frame_id))) {
    matches->push_back(&node);
  }
  const std::string child_frame = [&] {
    const std::string token = IframeDocumentToken(attrs);
    return token.empty() ? frame_id : token;
  }();
  for (const auto& child : node.children_nodes()) {
    FindBackendMatches(child, child_frame, cdp_frame_ids, backend_id,
                       required_frame, matches);
  }
}

std::unique_ptr<IntermediateNode> ConvertNode(
    const ContentNode& node,
    const std::string& frame_id,
    const std::string& main_frame_token,
    const CdpFrameIds& cdp_frame_ids,
    bool filter_viewport,
    const optimization_guide::proto::BoundingRect& viewport,
    bool interactive_only) {
  const ContentAttributes& attrs = node.content_attributes();
  const ContentAttributeType type = attrs.attribute_type();

  std::string child_frame_id = frame_id;
  if (type == ContentAttributeType::CONTENT_ATTRIBUTE_IFRAME &&
      attrs.has_iframe_data() && attrs.iframe_data().has_frame_data() &&
      attrs.iframe_data().frame_data().has_document_identifier()) {
    child_frame_id = attrs.iframe_data()
                         .frame_data()
                         .document_identifier()
                         .serialized_token();
  }

  std::optional<int> backend_id;
  if (attrs.has_common_ancestor_dom_node_id()) {
    backend_id = attrs.common_ancestor_dom_node_id();
  }

  const bool keep_structural =
      type == ContentAttributeType::CONTENT_ATTRIBUTE_ROOT ||
      type == ContentAttributeType::CONTENT_ATTRIBUTE_IFRAME;

  const bool in_view =
      IntersectsViewport(attrs, viewport, filter_viewport) || keep_structural;

  std::string role = NodeRole(attrs);
  std::string name = NodeName(attrs);

  if (type == ContentAttributeType::CONTENT_ATTRIBUTE_TEXT &&
      IsWhitespaceOnly(name)) {
    return nullptr;
  }

  const bool actionable =
      IsActionableType(type) ||
      (backend_id.has_value() && HasClickability(attrs) &&
       type != ContentAttributeType::CONTENT_ATTRIBUTE_TEXT &&
       type != ContentAttributeType::CONTENT_ATTRIBUTE_CONTAINER);

  // Helper: convert children into a temporary shell (may become sole result).
  auto convert_children =
      [&](const std::string& next_frame) -> std::vector<std::unique_ptr<IntermediateNode>> {
    std::vector<std::unique_ptr<IntermediateNode>> kids;
    for (const auto& child : node.children_nodes()) {
      auto converted =
          ConvertNode(child, next_frame, main_frame_token, cdp_frame_ids,
                      filter_viewport, viewport, interactive_only);
      if (converted) {
        kids.push_back(std::move(converted));
      }
    }
    return kids;
  };

  if (interactive_only && !actionable && !keep_structural) {
    auto kids = convert_children(child_frame_id);
    if (kids.empty()) {
      return nullptr;
    }
    auto shell = std::make_unique<IntermediateNode>();
    shell->role = "container";
    shell->children = std::move(kids);
    return shell;
  }

  if (filter_viewport && !in_view && !keep_structural) {
    auto kids = convert_children(child_frame_id);
    if (kids.empty()) {
      return nullptr;
    }
    auto shell = std::make_unique<IntermediateNode>();
    shell->role = "container";
    shell->children = std::move(kids);
    return shell;
  }

  auto out = std::make_unique<IntermediateNode>();
  out->role = std::move(role);
  out->name = std::move(name);
  out->backend_node_id = backend_id;
  // Only the CDP frame id is useful to the SDK; empty means "top frame" and
  // omits the field (snapshot-result.ts backfills when unambiguous).
  if (!frame_id.empty() && frame_id != main_frame_token) {
    out->frame_id = CdpFrameIdFor(cdp_frame_ids, frame_id);
  }
  out->actionable = actionable;
  out->structural_keep = IsStructuralKeepRole(out->role) || actionable;
  out->children = convert_children(child_frame_id);
  return out;
}

// native-snapshot-ref-requirement compact rules.
void CompactTree(std::unique_ptr<IntermediateNode>& node) {
  if (!node) {
    return;
  }
  for (auto& child : node->children) {
    CompactTree(child);
  }
  std::vector<std::unique_ptr<IntermediateNode>> kept;
  kept.reserve(node->children.size());
  for (auto& child : node->children) {
    if (child) {
      kept.push_back(std::move(child));
    }
  }
  node->children = std::move(kept);

  if (node->role == "container" && node->name.empty() && !node->actionable &&
      node->children.size() == 1 && !node->structural_keep) {
    node = std::move(node->children[0]);
    return;
  }
  if (node->role == "container" && node->name.empty() && !node->actionable &&
      node->children.empty() && !node->structural_keep) {
    node.reset();
  }
}

void AssignRefs(IntermediateNode& node, int* next_ref) {
  if (node.actionable && node.backend_node_id.has_value()) {
    node.ref_id = (*next_ref)++;
  }
  for (auto& child : node.children) {
    if (child) {
      AssignRefs(*child, next_ref);
    }
  }
}

void CollectRefs(const IntermediateNode& node,
                 std::vector<const IntermediateNode*>* refs) {
  if (node.ref_id.has_value()) {
    refs->push_back(&node);
  }
  for (const auto& child : node.children) {
    if (child) {
      CollectRefs(*child, refs);
    }
  }
}

void AssignStableLocators(IntermediateNode& root, bool enabled) {
  if (!enabled) {
    return;
  }
  std::vector<const IntermediateNode*> refs;
  CollectRefs(root, &refs);
  base::flat_map<std::string, int> counts;
  for (const IntermediateNode* n : refs) {
    counts[n->role + "\n" + n->name]++;
  }
  std::function<void(IntermediateNode&)> walk = [&](IntermediateNode& n) {
    if (n.ref_id.has_value()) {
      const std::string key = n.role + "\n" + n.name;
      if (counts[key] == 1 && !n.role.empty()) {
        if (n.name.empty()) {
          n.loc = "role:" + n.role;
        } else {
          n.loc = "role:" + n.role + "[name=" + n.name + "]";
        }
      }
    }
    for (auto& c : n.children) {
      if (c) {
        walk(*c);
      }
    }
  };
  walk(root);
}

void EscapeName(const std::string& name, std::string* out) {
  out->push_back('"');
  for (char c : name) {
    if (c == '\\' || c == '"') {
      out->push_back('\\');
      out->push_back(c);
      continue;
    }
    if (c == '\n') {
      out->append("\\n");
      continue;
    }
    out->push_back(c);
  }
  out->push_back('"');
}

void Serialize(const IntermediateNode& node,
               int depth,
               bool include_action_marks,
               std::string* out) {
  for (int i = 0; i < depth; ++i) {
    out->append("  ");
  }
  out->append(node.role);
  if (!node.name.empty()) {
    out->push_back(' ');
    EscapeName(node.name, out);
  }
  if (include_action_marks && node.ref_id.has_value()) {
    out->append(" [ref=");
    out->append(base::NumberToString(*node.ref_id));
    out->push_back(']');
  }
  out->push_back('\n');
  for (const auto& child : node.children) {
    if (child) {
      Serialize(*child, depth + 1, include_action_marks, out);
    }
  }
}

base::ListValue RefsToValue(const IntermediateNode& root) {
  std::vector<const IntermediateNode*> refs;
  CollectRefs(root, &refs);
  base::ListValue list;
  for (const IntermediateNode* n : refs) {
    base::DictValue entry;
    entry.Set("refId", *n->ref_id);
    entry.Set("backendNodeId", *n->backend_node_id);
    entry.Set("role", n->role);
    if (!n->name.empty()) {
      entry.Set("name", n->name);
    }
    if (!n->frame_id.empty()) {
      entry.Set("frameId", n->frame_id);
    }
    if (!n->loc.empty()) {
      entry.Set("loc", n->loc);
    }
    list.Append(std::move(entry));
  }
  return list;
}

std::unique_ptr<IntermediateNode> EnsureRoot(
    std::unique_ptr<IntermediateNode> tree) {
  if (!tree) {
    tree = std::make_unique<IntermediateNode>();
    tree->role = "root";
    tree->structural_keep = true;
  }
  return tree;
}

}  // namespace

constexpr char kSnapshotScopeExpected[] =
    "ego.snapshot(options?) expects an options object with scope "
    "'only_within_viewport', 'full_page', or 'subtree'.";

ParsedSnapshotOptions ParseSnapshotOptions(const base::ListValue& params) {
  ParsedSnapshotOptions parsed;
  if (params.empty()) {
    parsed.ok = true;
    return parsed;
  }
  if (params.size() != 1 || !params[0].is_dict()) {
    parsed.error = kSnapshotScopeExpected;
    return parsed;
  }
  const base::DictValue& dict = params[0].GetDict();
  if (const std::string* scope = dict.FindString("scope")) {
    if (*scope != "full_page" && *scope != "only_within_viewport" &&
        *scope != "subtree") {
      parsed.error = kSnapshotScopeExpected;
      return parsed;
    }
    parsed.options.scope = *scope;
  } else if (dict.contains("scope")) {
    parsed.error = kSnapshotScopeExpected;
    return parsed;
  }

  const bool subtree = parsed.options.scope == "subtree";
  if (dict.contains("root") && !subtree) {
    parsed.error =
        "ego.snapshot() root is only valid with scope: 'subtree'.";
    return parsed;
  }
  if (dict.contains("frameId") && !subtree) {
    parsed.error =
        "ego.snapshot() frameId is only valid with scope: 'subtree'.";
    return parsed;
  }
  if (subtree) {
    const std::optional<int> root = dict.FindInt("root");
    if (!root.has_value()) {
      parsed.error = dict.contains("root")
                         ? "ego.snapshot({ scope: 'subtree' }) root must be a "
                           "backendNodeId such as 21."
                         : "ego.snapshot({ scope: 'subtree' }) requires root, "
                           "a backendNodeId such as 21.";
      return parsed;
    }
    parsed.options.root_backend_node_id = root;
    if (dict.contains("frameId")) {
      const std::string* frame_id = dict.FindString("frameId");
      if (!frame_id || frame_id->empty()) {
        parsed.error =
            "ego.snapshot({ scope: 'subtree' }) frameId must be a string.";
        return parsed;
      }
      parsed.options.frame_id = *frame_id;
    }
  }

  if (std::optional<bool> v = dict.FindBool("includeActionMarks")) {
    parsed.options.include_action_marks = *v;
  }
  if (std::optional<bool> v = dict.FindBool("interactiveOnly")) {
    parsed.options.interactive_only = *v;
  }
  if (std::optional<bool> v = dict.FindBool("includeStableLocator")) {
    parsed.options.include_stable_locator = *v;
  }
  if (dict.contains("maxResultLength")) {
    const std::optional<int> limit = dict.FindInt("maxResultLength");
    if (!limit.has_value() || *limit < 0) {
      parsed.error = "Invalid argument";
      return parsed;
    }
    parsed.options.max_result_length = *limit;
  }
  parsed.ok = true;
  return parsed;
}

base::Value BuildEgoSnapshot(
    const optimization_guide::AIPageContentResult& result,
    const SnapshotOptions& options) {
  const AnnotatedPageContent& apc = result.proto;
  if (!apc.has_root_node()) {
    return Reject("Snapshot failed: empty page content",
                  ego_errors::kSnapshotFailed);
  }

  const bool filter_viewport = options.scope == "only_within_viewport";
  optimization_guide::proto::BoundingRect viewport;
  if (apc.has_viewport_geometry()) {
    viewport = apc.viewport_geometry();
  }

  std::string main_token;
  if (apc.has_main_frame_data() &&
      apc.main_frame_data().has_document_identifier()) {
    main_token =
        apc.main_frame_data().document_identifier().serialized_token();
  }
  const CdpFrameIds cdp_frame_ids = BuildCdpFrameIds(result);

  const ContentNode* convert_root = &apc.root_node();
  if (options.scope == "subtree") {
    if (!options.root_backend_node_id.has_value()) {
      return Reject("snapshot subtree requires root",
                    ego_errors::kInvalidArgument);
    }
    std::vector<const ContentNode*> matches;
    FindBackendMatches(apc.root_node(), main_token, cdp_frame_ids,
                       *options.root_backend_node_id, options.frame_id,
                       &matches);
    if (matches.size() > 1) {
      return Reject("snapshot root is ambiguous across frames",
                    ego_errors::kSnapshotFailed);
    }
    if (matches.empty()) {
      return Reject("snapshot root not found", ego_errors::kSnapshotFailed);
    }
    convert_root = matches[0];
  }

  auto tree = ConvertNode(*convert_root, main_token, main_token,
                          cdp_frame_ids, filter_viewport, viewport,
                          options.interactive_only);
  CompactTree(tree);
  tree = EnsureRoot(std::move(tree));

  int next_ref = 1;
  AssignRefs(*tree, &next_ref);
  AssignStableLocators(*tree, options.include_stable_locator);

  std::string content;
  Serialize(*tree, /*depth=*/0, options.include_action_marks, &content);
  if (options.max_result_length > 0 &&
      static_cast<int>(content.size()) > options.max_result_length) {
    content.resize(static_cast<size_t>(options.max_result_length));
  }

  base::DictValue result_dict;
  result_dict.Set("content", std::move(content));
  result_dict.Set("refs", RefsToValue(*tree));
  return base::Value(std::move(result_dict));
}

}  // namespace browseokay
