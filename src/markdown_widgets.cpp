#include "markdown_internal.hpp"

#include <lattice/ui/style.h>

#include <algorithm>
#include <cmath>
#include <new>
#include <string>
#include <string_view>

namespace {

using lattice::ui::mdviewer::inline_run;
using lattice::ui::mdviewer::node;
using lattice::ui::mdviewer::node_kind;

bool attach(lattice_ui_widget* parent, lattice_ui_widget* child) {
  return parent != nullptr && child != nullptr &&
      lattice_ui_widget_add_child_v1(parent, child) == LATTICE_UI_RESULT_OK;
}

lattice_ui_widget* with_classes(lattice_ui_widget* widget,
                                std::string_view classes) {
  if (widget == nullptr || lattice_ui_widget_set_style_classes_v1(
          widget, classes.data(), static_cast<uint32_t>(classes.size())) !=
          LATTICE_UI_RESULT_OK)
    return nullptr;
  return widget;
}

lattice_ui_widget* box(lattice_ui_context* context, uint32_t axis,
                       float spacing, float flex_weight = 0.0F) {
  return lattice_ui_box_create_v1(context, axis, spacing, flex_weight);
}

lattice_ui_widget* make_inline(lattice_ui_context* context,
                               const node& source,
                               const lattice_ui_mdviewer_options_v1& options,
                               uint32_t heading_level = 0,
                               bool table_header = false) {
  auto* paragraph = lattice_ui_rich_text_create_v1(context, 0.0F, 0.0F);
  if (paragraph == nullptr) return nullptr;
  for (const auto& run : source.runs) {
    uint32_t color = run.color;
    uint32_t decorations = run.decorations;
    if (!run.uri.empty()) {
      color = LATTICE_UI_COLOR_PRIMARY_V3;
      decorations |= LATTICE_UI_RICH_TEXT_UNDERLINE;
    }
    if (heading_level != 0 || table_header) {
      color = LATTICE_UI_COLOR_PRIMARY_V3;
      if (heading_level <= 2 || table_header)
        decorations |= LATTICE_UI_RICH_TEXT_UNDERLINE;
    }
    const bool interactive = !run.uri.empty() &&
                             options.link_activated != nullptr;
    const char* uri = interactive ? run.uri.data() : nullptr;
    const auto result = lattice_ui_rich_text_append_v1(
        paragraph, run.text.data(), static_cast<uint32_t>(run.text.size()),
        color, decorations, uri,
        interactive ? static_cast<uint32_t>(run.uri.size()) : 0u,
        uri == nullptr ? nullptr : options.link_activated,
        options.user_data);
    if (result != LATTICE_UI_RESULT_OK) return nullptr;
  }
  return paragraph;
}

lattice_ui_widget* build_node(lattice_ui_context* context, const node& source,
                              const lattice_ui_mdviewer_options_v1& options);

bool append_children(lattice_ui_context* context, lattice_ui_widget* parent,
                     const node& source,
                     const lattice_ui_mdviewer_options_v1& options) {
  for (const auto& child : source.children) {
    auto* widget = build_node(context, child, options);
    if (widget == nullptr || !attach(parent, widget)) return false;
  }
  return true;
}

lattice_ui_widget* build_list_item(
    lattice_ui_context* context, const node& item,
    const lattice_ui_mdviewer_options_v1& options,
    const std::string& marker) {
  auto* row = box(context, LATTICE_UI_AXIS_HORIZONTAL, 8.0F);
  auto* marker_widget = lattice_ui_label_create_v1(
      context, marker.data(), static_cast<uint32_t>(marker.size()),
      LATTICE_UI_COLOR_ON_SURFACE_VARIANT_V3, 0.0F);
  auto* body = box(context, LATTICE_UI_AXIS_VERTICAL, options.block_spacing,
                   1.0F);
  if (row == nullptr || marker_widget == nullptr || body == nullptr ||
      with_classes(row, "lattice-md-list-item") == nullptr ||
      with_classes(marker_widget, "lattice-md-list-marker") == nullptr ||
      with_classes(body, "lattice-md-list-item-content") == nullptr ||
      !attach(row, marker_widget) || !attach(row, body))
    return nullptr;
  // MD4C omits paragraph callbacks for tight lists, leaving their inline
  // content directly on the list-item node.
  if (!item.runs.empty()) {
    auto* text = make_inline(context, item, options);
    if (text == nullptr || !attach(body, text)) return nullptr;
  }
  if (!append_children(context, body, item, options)) return nullptr;
  return row;
}

lattice_ui_widget* build_table(lattice_ui_context* context,
                               const node& source,
                               const lattice_ui_mdviewer_options_v1& options) {
  const uint32_t columns = std::clamp(source.table_columns, 1u, 64u);
  auto* grid = lattice_ui_grid_create_v1(
      context, columns, options.block_spacing * 0.5F,
      options.block_spacing * 0.5F, 0.0F);
  if (with_classes(grid, "lattice-md-table") == nullptr) return nullptr;
  for (const auto& row : source.children) {
    if (row.kind != node_kind::table_row) continue;
    for (const auto& cell : row.children) {
      if (cell.kind != node_kind::table_cell) continue;
      auto* content = make_inline(context, cell, options, 0,
                                  cell.table_header);
      const auto classes = cell.table_header
          ? "lattice-md-table-cell lattice-md-table-header"
          : "lattice-md-table-cell";
      if (with_classes(content, classes) == nullptr || !attach(grid, content))
        return nullptr;
    }
  }
  return grid;
}

lattice_ui_widget* build_node(lattice_ui_context* context, const node& source,
                              const lattice_ui_mdviewer_options_v1& options) {
  switch (source.kind) {
    case node_kind::document: {
      auto* document = box(context, LATTICE_UI_AXIS_VERTICAL,
                           options.block_spacing, 1.0F);
      return with_classes(document, "lattice-md-document") != nullptr &&
                     append_children(context, document, source, options)
          ? document : nullptr;
    }
    case node_kind::paragraph:
      return with_classes(make_inline(context, source, options),
                          "lattice-md-paragraph");
    case node_kind::heading: {
      const std::string classes = "lattice-md-heading lattice-md-heading-" +
                                  std::to_string(source.level);
      return with_classes(make_inline(context, source, options, source.level),
                          classes);
    }
    case node_kind::code_block:
      return with_classes(lattice_ui_code_block_create_v1(
          context, source.literal.data(),
          static_cast<uint32_t>(source.literal.size()),
          options.code_viewport_width, options.code_visible_lines, 0.0F),
          "lattice-md-code-block");
    case node_kind::quote:
    case node_kind::admonition: {
      auto* callout = lattice_ui_callout_create_v1(
          context, LATTICE_UI_COLOR_PRIMARY_V3, 0.0F);
      const auto callout_class = source.kind == node_kind::admonition
          ? "lattice-md-admonition" : "lattice-md-quote";
      if (with_classes(callout, callout_class) == nullptr) return nullptr;
      if (source.kind == node_kind::admonition && !source.detail.empty()) {
        auto* title = lattice_ui_label_create_v1(
            context, source.detail.data(),
            static_cast<uint32_t>(source.detail.size()),
            LATTICE_UI_COLOR_PRIMARY_V3, 0.0F);
        if (with_classes(title, "lattice-md-admonition-title") == nullptr ||
            !attach(callout, title))
          return nullptr;
      }
      return append_children(context, callout, source, options)
          ? callout : nullptr;
    }
    case node_kind::unordered_list:
    case node_kind::ordered_list: {
      auto* list = box(context, LATTICE_UI_AXIS_VERTICAL,
                       options.block_spacing * 0.5F, 0.0F);
      const auto list_class = source.kind == node_kind::ordered_list
          ? "lattice-md-list lattice-md-list-ordered"
          : "lattice-md-list lattice-md-list-unordered";
      if (with_classes(list, list_class) == nullptr) return nullptr;
      uint32_t number = source.list_start;
      for (const auto& item : source.children) {
        if (item.kind != node_kind::list_item) continue;
        std::string marker;
        if (item.task_item)
          marker = item.task_checked ? "[x]" : "[ ]";
        else if (source.kind == node_kind::unordered_list)
          marker = "\xe2\x80\xa2";
        else
          marker = std::to_string(number) + ".";
        auto* widget = build_list_item(context, item, options, marker);
        if (widget == nullptr || !attach(list, widget)) return nullptr;
        ++number;
      }
      return list;
    }
    case node_kind::list_item: {
      auto* contents = box(context, LATTICE_UI_AXIS_VERTICAL,
                           options.block_spacing * 0.5F, 1.0F);
      return contents != nullptr &&
                     append_children(context, contents, source, options)
          ? contents : nullptr;
    }
    case node_kind::horizontal_rule:
      return with_classes(lattice_ui_divider_create_v1(
          context, LATTICE_UI_AXIS_HORIZONTAL,
          LATTICE_UI_COLOR_OUTLINE_VARIANT_V3, 0.0F),
          "lattice-md-horizontal-rule");
    case node_kind::table:
      return build_table(context, source, options);
    case node_kind::table_row: {
      auto* row = box(context, LATTICE_UI_AXIS_HORIZONTAL, 8.0F);
      return with_classes(row, "lattice-md-table-row") != nullptr &&
                     append_children(context, row, source, options)
          ? row : nullptr;
    }
    case node_kind::table_cell:
      return with_classes(make_inline(context, source, options, 0,
                                      source.table_header),
          source.table_header
              ? "lattice-md-table-cell lattice-md-table-header"
              : "lattice-md-table-cell");
  }
  return nullptr;
}

lattice_ui_mdviewer_options_v1 default_options() {
  lattice_ui_mdviewer_options_v1 result{};
  result.struct_size = sizeof(result);
  result.extensions = LATTICE_UI_MDVIEWER_TABLES |
                     LATTICE_UI_MDVIEWER_STRIKETHROUGH |
                     LATTICE_UI_MDVIEWER_TASK_LISTS;
  result.block_spacing = 12.0F;
  result.code_viewport_width = 640.0F;
  result.code_visible_lines = 8;
  return result;
}

bool valid_options(const lattice_ui_mdviewer_options_v1* options) {
  if (options == nullptr) return true;
  constexpr uint32_t known_extensions =
      LATTICE_UI_MDVIEWER_TABLES |
      LATTICE_UI_MDVIEWER_STRIKETHROUGH |
      LATTICE_UI_MDVIEWER_TASK_LISTS |
      LATTICE_UI_MDVIEWER_ADMONITIONS;
  return options->struct_size >= sizeof(*options) &&
         (options->extensions & ~known_extensions) == 0 &&
         std::isfinite(options->block_spacing) &&
         options->block_spacing >= 0.0F &&
         options->block_spacing <= 1.0e7F &&
         std::isfinite(options->code_viewport_width) &&
         options->code_viewport_width >= 0.0F &&
         options->code_viewport_width <= 1.0e7F &&
         options->code_visible_lines <= 100000;
}

}  // namespace

namespace lattice::ui::mdviewer {

lattice_ui_widget* build_widget_tree(
    lattice_ui_context* context, const node& document,
    const lattice_ui_mdviewer_options_v1& options) {
  return build_node(context, document, options);
}

}  // namespace lattice::ui::mdviewer

extern "C" uint32_t lattice_ui_mdviewer_abi_version(void) {
  return LATTICE_UI_MDVIEWER_ABI_VERSION;
}

extern "C" lattice_ui_result_v1 lattice_ui_mdviewer_create_v1(
    lattice_ui_context* context, const char* markdown_utf8,
    uint32_t markdown_length, const lattice_ui_mdviewer_options_v1* options,
    lattice_ui_widget** root) {
  if (context == nullptr ||
      (markdown_length != 0 && markdown_utf8 == nullptr) || root == nullptr ||
      !valid_options(options))
    return LATTICE_UI_RESULT_INVALID_ARGUMENT;
  try {
    auto config = options == nullptr ? default_options() : *options;
    if (config.block_spacing == 0.0F) config.block_spacing = 12.0F;
    if (config.code_viewport_width == 0.0F)
      config.code_viewport_width = 640.0F;
    if (config.code_visible_lines == 0) config.code_visible_lines = 8;

    lattice::ui::mdviewer::node document;
    const auto parsed = lattice::ui::mdviewer::parse_markdown(
        markdown_utf8 == nullptr ? "" : markdown_utf8, markdown_length,
        config.extensions, &document);
    if (parsed != LATTICE_UI_RESULT_OK) return parsed;
    auto* widget = lattice::ui::mdviewer::build_widget_tree(
        context, document, config);
    if (widget == nullptr) return LATTICE_UI_RESULT_OUT_OF_MEMORY;
    *root = widget;
    return LATTICE_UI_RESULT_OK;
  } catch (const std::bad_alloc&) {
    return LATTICE_UI_RESULT_OUT_OF_MEMORY;
  } catch (...) {
    return LATTICE_UI_RESULT_INTERNAL_ERROR;
  }
}
