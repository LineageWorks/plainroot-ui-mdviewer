#include "markdown_internal.hpp"

#include <plainroot/source/source.h>
#include <plainroot/ui/style.h>

#include <algorithm>
#include <cmath>
#include <new>
#include <string>
#include <string_view>

namespace {

using plainroot::ui::mdviewer::inline_run;
using plainroot::ui::mdviewer::viewer_options;
using plainroot::ui::mdviewer::node;
using plainroot::ui::mdviewer::node_kind;

uint32_t source_color(uint32_t role) {
  switch (role) {
    case PLAINROOT_SOURCE_COMMENT: return PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3;
    case PLAINROOT_SOURCE_KEYWORD:
    case PLAINROOT_SOURCE_DIRECTIVE: return PLAINROOT_UI_COLOR_PRIMARY_V3;
    case PLAINROOT_SOURCE_TYPE:
    case PLAINROOT_SOURCE_PROPERTY: return PLAINROOT_UI_COLOR_TERTIARY_V3;
    case PLAINROOT_SOURCE_STRING:
    case PLAINROOT_SOURCE_LITERAL: return PLAINROOT_UI_COLOR_SECONDARY_V3;
    default: return PLAINROOT_UI_COLOR_ON_SURFACE_V3;
  }
}

struct CodeSpans {
  std::string_view literal;
  std::vector<plainroot_ui_rich_text_span_v1> spans;
  size_t cursor = 0;

  void append(size_t end, uint32_t color) {
    if (end <= cursor) return;
    plainroot_ui_rich_text_span_v1 span{};
    span.struct_size = sizeof(span);
    span.utf8 = literal.data() + cursor;
    span.utf8_length = static_cast<uint32_t>(end - cursor);
    span.color_role = color;
    span.decorations = PLAINROOT_UI_RICH_TEXT_CODE;
    spans.push_back(span);
    cursor = end;
  }
};

plainroot_ui_widget* make_code_block(plainroot_ui_context* context, std::string_view literal,
                                    std::string_view language_label,
                                    float width, uint32_t visible_lines) {
  auto* block = visible_lines == 0
      ? plainroot_ui_rich_text_create_v1(context, width, 0.0F)
      : plainroot_ui_code_block_create_v1(
            context, literal.data(), static_cast<uint32_t>(literal.size()),
            width, visible_lines, 0.0F);
  if (block == nullptr ||
      plainroot_ui_widget_set_text_direction_v1(block, PLAINROOT_UI_TEXT_LTR) != PLAINROOT_UI_RESULT_OK)
    return nullptr;
  plainroot_ui_widget* content = block;
  if (visible_lines == 0) {
    if (plainroot_ui_rich_text_append_v1(
            content, literal.data(), static_cast<uint32_t>(literal.size()),
            PLAINROOT_UI_COLOR_ON_SURFACE_V3, PLAINROOT_UI_RICH_TEXT_CODE,
            nullptr, 0, nullptr, nullptr) != PLAINROOT_UI_RESULT_OK)
      return nullptr;
  } else if (plainroot_ui_code_block_get_text_widget_v1(block, &content) !=
             PLAINROOT_UI_RESULT_OK) {
    return nullptr;
  }
  const auto language = plainroot_source_language_from_label_v1(language_label.data(), language_label.size());
  if (!plainroot_source_supports_highlighting_v1(language)) return block;
  CodeSpans styled{literal, {}};
  const auto result = plainroot_source_highlight_v1(language, literal.data(), literal.size(),
      [](const plainroot_source_token_v1* token, void* data) -> int {
        auto& code = *static_cast<CodeSpans*>(data);
        if (code.spans.size() >= 8192) return 0;
        try {
          code.append(token->offset, PLAINROOT_UI_COLOR_ON_SURFACE_V3);
          code.append(token->offset + token->length, source_color(token->role));
        } catch (const std::bad_alloc&) {
          return 0;
        }
        return 1;
      }, &styled);
  if (result != PLAINROOT_SOURCE_OK || styled.spans.empty()) return block;
  styled.append(literal.size(), PLAINROOT_UI_COLOR_ON_SURFACE_V3);
  if (plainroot_ui_rich_text_clear_v1(content) != PLAINROOT_UI_RESULT_OK ||
      plainroot_ui_rich_text_append_spans_v1(content, styled.spans.data(), styled.spans.size()) !=
          PLAINROOT_UI_RESULT_OK)
    return nullptr;
  return block;
}

bool attach(plainroot_ui_widget* parent, plainroot_ui_widget* child) {
  return parent != nullptr && child != nullptr &&
      plainroot_ui_widget_add_child_v1(parent, child) == PLAINROOT_UI_RESULT_OK;
}

plainroot_ui_widget* with_classes(plainroot_ui_widget* widget,
                                std::string_view classes) {
  if (widget == nullptr || plainroot_ui_widget_set_style_classes_v1(
          widget, classes.data(), static_cast<uint32_t>(classes.size())) !=
          PLAINROOT_UI_RESULT_OK)
    return nullptr;
  return widget;
}

plainroot_ui_widget* box(plainroot_ui_context* context, uint32_t axis,
                       float spacing, float flex_weight = 0.0F) {
  return plainroot_ui_box_create_v1(context, axis, spacing, flex_weight);
}

plainroot_ui_widget* make_inline(plainroot_ui_context* context,
                               const node& source,
                               const viewer_options& options,
                               uint32_t heading_level = 0,
                               bool table_header = false) {
  // Scrollable tables need a nonzero starting width for wrapped text cells.
  const float preferred_width = source.kind == node_kind::table_cell ? 96.0F : 0.0F;
  auto* paragraph = plainroot_ui_rich_text_create_v1(context, preferred_width, 0.0F);
  if (paragraph == nullptr) return nullptr;
  if (options.extensions & PLAINROOT_UI_MDVIEWER_AUTO_PARAGRAPH_DIRECTION)
    (void)plainroot_ui_widget_set_text_direction_v1(paragraph, PLAINROOT_UI_TEXT_DIRECTION_AUTO);
  std::vector<plainroot_ui_rich_text_span_v2> spans;
  spans.reserve(source.runs.size());
  for (const auto& run : source.runs) {
    uint32_t color = run.color;
    uint32_t decorations = run.decorations;
    if (!run.uri.empty()) {
      color = PLAINROOT_UI_COLOR_PRIMARY_V3;
      decorations |= PLAINROOT_UI_RICH_TEXT_UNDERLINE;
    }
    if (heading_level != 0 || table_header) {
      color = PLAINROOT_UI_COLOR_PRIMARY_V3;
      if (heading_level <= 2 || table_header)
        decorations |= PLAINROOT_UI_RICH_TEXT_UNDERLINE;
    }
    const bool interactive = !run.uri.empty() &&
                             options.link_activated != nullptr;
    const char* uri = interactive ? run.uri.data() : nullptr;
    plainroot_ui_rich_text_span_v2 span{};
    span.struct_size = sizeof(span);
    span.base = {sizeof(span.base), run.text.data(), static_cast<uint32_t>(run.text.size()),
                 color, decorations, uri, interactive ? static_cast<uint32_t>(run.uri.size()) : 0u,
                 interactive ? options.link_activated : nullptr, options.user_data};
    if (run.image_source && options.resolve_image) {
      plainroot_render_image_id image = 0;
      float width = 0, height = 0;
      const auto& destination = *run.image_source;
      if (options.resolve_image(options.user_data, destination.data(), destination.size(),
                                &image, &width, &height) && image &&
          std::isfinite(width) && width > 0 && width <= 16384 &&
          std::isfinite(height) && height > 0 && height <= 16384) {
        span.image_id = image;
        span.image_width = width;
        span.image_height = height;
      }
    }
    spans.push_back(span);
  }
  if (!spans.empty() && plainroot_ui_rich_text_append_spans_v2(
          paragraph, spans.data(), spans.size()) != PLAINROOT_UI_RESULT_OK)
    return nullptr;
  return paragraph;
}

plainroot_ui_widget* build_node(plainroot_ui_context* context, const node& source,
                              const viewer_options& options);

bool append_children(plainroot_ui_context* context, plainroot_ui_widget* parent,
                     const node& source,
                     const viewer_options& options) {
  for (const auto& child : source.children) {
    auto* widget = build_node(context, child, options);
    if (widget == nullptr || !attach(parent, widget)) return false;
  }
  return true;
}

plainroot_ui_widget* build_list_item(
    plainroot_ui_context* context, const node& item,
    const viewer_options& options,
    const std::string& marker) {
  auto* row = box(context, PLAINROOT_UI_AXIS_HORIZONTAL, 8.0F);
  auto* marker_widget = plainroot_ui_label_create_v1(
      context, marker.data(), static_cast<uint32_t>(marker.size()),
      PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3, 0.0F);
  auto* body = box(context, PLAINROOT_UI_AXIS_VERTICAL, options.block_spacing,
                   1.0F);
  if (row == nullptr || marker_widget == nullptr || body == nullptr ||
      with_classes(row, "plainroot-md-list-item") == nullptr ||
      with_classes(marker_widget, "plainroot-md-list-marker") == nullptr ||
      with_classes(body, "plainroot-md-list-item-content") == nullptr ||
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

plainroot_ui_widget* build_table(plainroot_ui_context* context,
                               const node& source,
                               const viewer_options& options) {
  const bool use_grid = source.table_columns <= 256;
  auto* table = use_grid
      ? plainroot_ui_grid_create_v1(context, source.table_columns,
            options.block_spacing * 0.5F, options.block_spacing * 0.5F, 0.0F)
      : box(context, PLAINROOT_UI_AXIS_VERTICAL, options.block_spacing * 0.5F);
  if (with_classes(table, "plainroot-md-table") == nullptr) return nullptr;
  for (const auto& row : source.children) {
    if (row.kind != node_kind::table_row) continue;
    if (!use_grid) {
      if (!attach(table, build_node(context, row, options))) return nullptr;
      continue;
    }
    for (const auto& cell : row.children) {
      if (cell.kind != node_kind::table_cell) continue;
      if (!attach(table, build_node(context, cell, options))) return nullptr;
    }
  }
  auto* scroll_area = plainroot_ui_horizontal_scroll_area_create_v1(
      context, 0.0F, 0.0F);
  if (scroll_area == nullptr || !attach(scroll_area, table)) return nullptr;
  return scroll_area;
}

plainroot_ui_widget* build_node(plainroot_ui_context* context, const node& source,
                              const viewer_options& options) {
  switch (source.kind) {
    case node_kind::document: {
      auto* document = box(context, PLAINROOT_UI_AXIS_VERTICAL,
                           options.block_spacing, 1.0F);
      return with_classes(document, "plainroot-md-document") != nullptr &&
                     append_children(context, document, source, options)
          ? document : nullptr;
    }
    case node_kind::paragraph:
      return with_classes(make_inline(context, source, options),
                          "plainroot-md-paragraph");
    case node_kind::heading: {
      const std::string classes = "plainroot-md-heading plainroot-md-heading-" +
                                  std::to_string(source.level);
      return with_classes(make_inline(context, source, options, source.level),
                          classes);
    }
    case node_kind::code_block:
      return with_classes(make_code_block(context, source.literal, source.detail,
                                          options.code_viewport_width, options.code_visible_lines),
          "plainroot-md-code-block");
    case node_kind::quote:
    case node_kind::admonition: {
      auto* callout = plainroot_ui_callout_create_v1(
          context, PLAINROOT_UI_COLOR_PRIMARY_V3, 0.0F);
      const auto callout_class = source.kind == node_kind::admonition
          ? "plainroot-md-admonition" : "plainroot-md-quote";
      if (with_classes(callout, callout_class) == nullptr) return nullptr;
      if (source.kind == node_kind::admonition && !source.detail.empty()) {
        auto* title = plainroot_ui_label_create_v1(
            context, source.detail.data(),
            static_cast<uint32_t>(source.detail.size()),
            PLAINROOT_UI_COLOR_PRIMARY_V3, 0.0F);
        if (with_classes(title, "plainroot-md-admonition-title") == nullptr ||
            !attach(callout, title))
          return nullptr;
      }
      return append_children(context, callout, source, options)
          ? callout : nullptr;
    }
    case node_kind::unordered_list:
    case node_kind::ordered_list: {
      auto* list = box(context, PLAINROOT_UI_AXIS_VERTICAL,
                       options.block_spacing * 0.5F, 0.0F);
      const auto list_class = source.kind == node_kind::ordered_list
          ? "plainroot-md-list plainroot-md-list-ordered"
          : "plainroot-md-list plainroot-md-list-unordered";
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
      auto* contents = box(context, PLAINROOT_UI_AXIS_VERTICAL,
                           options.block_spacing * 0.5F, 1.0F);
      return contents != nullptr &&
                     append_children(context, contents, source, options)
          ? contents : nullptr;
    }
    case node_kind::horizontal_rule:
      return with_classes(plainroot_ui_divider_create_v1(
          context, PLAINROOT_UI_AXIS_HORIZONTAL,
          PLAINROOT_UI_COLOR_OUTLINE_VARIANT_V3, 0.0F),
          "plainroot-md-horizontal-rule");
    case node_kind::table:
      return build_table(context, source, options);
    case node_kind::table_row: {
      auto* row = box(context, PLAINROOT_UI_AXIS_HORIZONTAL, 8.0F);
      return with_classes(row, "plainroot-md-table-row") != nullptr &&
                     append_children(context, row, source, options)
          ? row : nullptr;
    }
    case node_kind::table_cell:
      return with_classes(make_inline(context, source, options, 0,
                                      source.table_header),
          source.table_header
              ? "plainroot-md-table-cell plainroot-md-table-header"
              : "plainroot-md-table-cell");
  }
  return nullptr;
}

plainroot_ui_mdviewer_options_v1 default_options() {
  plainroot_ui_mdviewer_options_v1 result{};
  result.struct_size = sizeof(result);
  result.extensions = PLAINROOT_UI_MDVIEWER_TABLES |
                     PLAINROOT_UI_MDVIEWER_STRIKETHROUGH |
                     PLAINROOT_UI_MDVIEWER_TASK_LISTS;
  result.block_spacing = 12.0F;
  result.code_viewport_width = 640.0F;
  result.code_visible_lines = 8;
  return result;
}

bool valid_options(const plainroot_ui_mdviewer_options_v1* options) {
  if (options == nullptr) return true;
  constexpr uint32_t known_extensions =
      PLAINROOT_UI_MDVIEWER_TABLES |
      PLAINROOT_UI_MDVIEWER_STRIKETHROUGH |
      PLAINROOT_UI_MDVIEWER_TASK_LISTS |
      PLAINROOT_UI_MDVIEWER_ADMONITIONS |
      PLAINROOT_UI_MDVIEWER_AUTO_PARAGRAPH_DIRECTION;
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

namespace plainroot::ui::mdviewer {

plainroot_ui_widget* build_widget_tree(
    plainroot_ui_context* context, const node& document,
    const viewer_options& options) {
  return build_node(context, document, options);
}

}  // namespace plainroot::ui::mdviewer

extern "C" uint32_t plainroot_ui_mdviewer_abi_version(void) {
  return PLAINROOT_UI_MDVIEWER_ABI_VERSION;
}

static plainroot_ui_result_v1 create_document(
    plainroot_ui_context* context, const char* markdown_utf8,
    uint32_t markdown_length, const plainroot_ui_mdviewer_options_v1* options,
    plainroot_ui_mdviewer_resolve_image_fn resolve, plainroot_ui_widget** root) {
  if (context == nullptr ||
      (markdown_length != 0 && markdown_utf8 == nullptr) || root == nullptr ||
      !valid_options(options))
    return PLAINROOT_UI_RESULT_INVALID_ARGUMENT;
  try {
    viewer_options config{options == nullptr ? default_options() : *options, resolve};
    if (config.block_spacing == 0.0F) config.block_spacing = 12.0F;
    if (config.code_viewport_width == 0.0F)
      config.code_viewport_width = 640.0F;
    if (config.code_visible_lines == 0) config.code_visible_lines = 8;

    plainroot::ui::mdviewer::node document;
    const auto parsed = plainroot::ui::mdviewer::parse_markdown(
        markdown_utf8 == nullptr ? "" : markdown_utf8, markdown_length,
        config.extensions, &document);
    if (parsed != PLAINROOT_UI_RESULT_OK) return parsed;
    auto* widget = plainroot::ui::mdviewer::build_widget_tree(
        context, document, config);
    if (widget == nullptr) return PLAINROOT_UI_RESULT_OUT_OF_MEMORY;
    *root = widget;
    return PLAINROOT_UI_RESULT_OK;
  } catch (const std::bad_alloc&) {
    return PLAINROOT_UI_RESULT_OUT_OF_MEMORY;
  } catch (...) {
    return PLAINROOT_UI_RESULT_INTERNAL_ERROR;
  }
}

extern "C" plainroot_ui_result_v1 plainroot_ui_mdviewer_create_v1(
    plainroot_ui_context* context, const char* markdown, uint32_t length,
    const plainroot_ui_mdviewer_options_v1* options, plainroot_ui_widget** root) {
  return create_document(context, markdown, length, options, nullptr, root);
}

extern "C" plainroot_ui_result_v1 plainroot_ui_mdviewer_create_v2(
    plainroot_ui_context* context, const char* markdown, uint32_t length,
    const plainroot_ui_mdviewer_options_v2* options, plainroot_ui_widget** root) {
  if (options && options->struct_size < sizeof(*options))
    return PLAINROOT_UI_RESULT_INVALID_ARGUMENT;
  return create_document(context, markdown, length, options ? &options->base : nullptr,
                         options ? options->resolve_image : nullptr, root);
}


extern "C" plainroot_ui_widget* plainroot_ui_mdviewer_code_block_create_v1(
    plainroot_ui_context* context, const char* utf8, uint32_t length,
    const char* language, float viewport_width, uint32_t visible_lines) {
  if (!context || !utf8 || !language || !std::isfinite(viewport_width) ||
      viewport_width <= 0)
    return nullptr;
  try {
    return with_classes(make_code_block(context, {utf8, length}, language,
                                        viewport_width, visible_lines),
                        "plainroot-md-code-block");
  } catch (const std::bad_alloc&) {
    return nullptr;
  }
}
