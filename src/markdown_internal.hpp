#pragma once

#include <plainroot/ui/mdviewer.h>

#include <md4c.h>

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace plainroot::ui::mdviewer {

enum class node_kind {
  document,
  paragraph,
  heading,
  code_block,
  quote,
  unordered_list,
  ordered_list,
  list_item,
  horizontal_rule,
  table,
  table_row,
  table_cell,
  admonition,
};

struct inline_run {
  std::string text;
  std::string uri;
  uint32_t color = PLAINROOT_UI_COLOR_ON_SURFACE_V3;
  uint32_t decorations = 0;
  std::optional<std::string> image_source;
};

struct node {
  node_kind kind = node_kind::document;
  std::vector<node> children;
  std::vector<inline_run> runs;
  std::string literal;
  std::string detail;
  uint32_t level = 0;
  uint32_t list_start = 1;
  uint32_t table_columns = 0;
  bool task_item = false;
  bool task_checked = false;
  bool table_header = false;
};

struct span_style {
  std::string uri;
  uint32_t color = PLAINROOT_UI_COLOR_ON_SURFACE_V3;
  uint32_t decorations = 0;
};

struct viewer_options : plainroot_ui_mdviewer_options_v1 {
  plainroot_ui_mdviewer_resolve_image_fn resolve_image;
};

struct parse_state {
  size_t image_depth = 0;
  node document;
  std::vector<node*> block_stack;
  std::vector<MD_BLOCKTYPE> block_types;
  std::vector<span_style> span_stack;
  plainroot_ui_result_v1 failure = PLAINROOT_UI_RESULT_OK;
};

plainroot_ui_result_v1 parse_markdown(const char *markdown, uint32_t length,
                                    uint32_t extensions, node *document);
bool valid_utf8(std::string_view input);
std::string replacement_character();
std::string decode_entity(std::string_view text);
plainroot_ui_widget *build_widget_tree(
    plainroot_ui_context *context, const node& document,
    const viewer_options& options);

}  // namespace plainroot::ui::mdviewer
