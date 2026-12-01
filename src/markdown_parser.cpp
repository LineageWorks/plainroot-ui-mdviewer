#include "markdown_internal.hpp"

#include <algorithm>
#include <new>
#include <string_view>

namespace {

using plainroot::ui::mdviewer::inline_run;
using plainroot::ui::mdviewer::node;
using plainroot::ui::mdviewer::node_kind;
using plainroot::ui::mdviewer::parse_state;
using plainroot::ui::mdviewer::span_style;
using plainroot::ui::mdviewer::decode_entity;
using plainroot::ui::mdviewer::replacement_character;

std::string attribute_text(const MD_ATTRIBUTE& attribute) {
  std::string result;
  if (!attribute.text || !attribute.size) return result;
  for (size_t i = 0; attribute.substr_offsets[i] < attribute.size; ++i) {
    const auto begin = attribute.substr_offsets[i];
    const auto end = attribute.substr_offsets[i + 1];
    std::string_view part(attribute.text + begin, end - begin);
    switch (attribute.substr_types[i]) {
      case MD_TEXT_ENTITY: result += decode_entity(part); break;
      case MD_TEXT_NULLCHAR: result += replacement_character(); break;
      default: result += part; break;
    }
  }
  return result;
}

void record_failure(parse_state* state, plainroot_ui_result_v1 failure) {
  if (state->failure == PLAINROOT_UI_RESULT_OK) state->failure = failure;
}

template <typename Callback>
int safely(parse_state* state, Callback callback) noexcept {
  try {
    callback();
    return 0;
  } catch (const std::bad_alloc&) {
    record_failure(state, PLAINROOT_UI_RESULT_OUT_OF_MEMORY);
  } catch (...) {
    record_failure(state, PLAINROOT_UI_RESULT_INTERNAL_ERROR);
  }
  return 1;
}

node* current_text_node(parse_state* state) {
  if (state->block_stack.empty()) return nullptr;
  node* current = state->block_stack.back();
  if (current->kind == node_kind::paragraph ||
      current->kind == node_kind::heading ||
      current->kind == node_kind::table_cell ||
      current->kind == node_kind::list_item)
    return current;
  return nullptr;
}

void append_run(parse_state* state, std::string_view text,
                uint32_t color, uint32_t decorations,
                const std::string& uri) {
  node* target = current_text_node(state);
  if (target == nullptr || text.empty()) return;
  if (state->image_depth) {
    target->runs.back().text.append(text);
    return;
  }
  if (!target->runs.empty()) {
    auto& last = target->runs.back();
    if (last.color == color && last.decorations == decorations &&
        last.uri == uri && !last.image_source) {
      last.text.append(text);
      return;
    }
  }
  target->runs.push_back({std::string(text), uri, color, decorations, std::nullopt});
}

bool block_node(MD_BLOCKTYPE type, void* detail, node* result) {
  switch (type) {
    case MD_BLOCK_DOC: result->kind = node_kind::document; return true;
    case MD_BLOCK_P: result->kind = node_kind::paragraph; return true;
    case MD_BLOCK_H:
      result->kind = node_kind::heading;
      result->level = static_cast<const MD_BLOCK_H_DETAIL*>(detail)->level;
      return true;
    case MD_BLOCK_CODE:
      result->kind = node_kind::code_block;
      if (detail != nullptr)
        result->detail = attribute_text(static_cast<const MD_BLOCK_CODE_DETAIL*>(detail)->lang);
      return true;
    case MD_BLOCK_QUOTE: result->kind = node_kind::quote; return true;
    case MD_BLOCK_UL: result->kind = node_kind::unordered_list; return true;
    case MD_BLOCK_OL:
      result->kind = node_kind::ordered_list;
      result->list_start = static_cast<const MD_BLOCK_OL_DETAIL*>(detail)->start;
      return true;
    case MD_BLOCK_LI: {
      result->kind = node_kind::list_item;
      const auto* info = static_cast<const MD_BLOCK_LI_DETAIL*>(detail);
      result->task_item = info != nullptr && info->is_task != 0;
      result->task_checked = result->task_item &&
          (info->task_mark == 'x' || info->task_mark == 'X');
      return true;
    }
    case MD_BLOCK_HR: result->kind = node_kind::horizontal_rule; return true;
    case MD_BLOCK_TABLE:
      result->kind = node_kind::table;
      result->table_columns = static_cast<const MD_BLOCK_TABLE_DETAIL*>(detail)
                                  ->col_count;
      return true;
    case MD_BLOCK_TR: result->kind = node_kind::table_row; return true;
    case MD_BLOCK_TH:
      result->kind = node_kind::table_cell;
      result->table_header = true;
      return true;
    case MD_BLOCK_TD: result->kind = node_kind::table_cell; return true;
    case MD_BLOCK_ADMONITION:
      result->kind = node_kind::admonition;
      result->detail = attribute_text(
          static_cast<const MD_BLOCK_ADMONITION_DETAIL*>(detail)->type);
      return true;
    case MD_BLOCK_THEAD:
    case MD_BLOCK_TBODY:
    case MD_BLOCK_FOOTNOTE_DEF_SECTION:
    case MD_BLOCK_FOOTNOTE_DEF:
    case MD_BLOCK_BLANK:
      return false;
    case MD_BLOCK_HTML:
      result->kind = node_kind::paragraph;
      return true;
  }
  return false;
}

int enter_block(MD_BLOCKTYPE type, void* detail, void* userdata) {
  auto* state = static_cast<parse_state*>(userdata);
  return safely(state, [&] {
    if (type == MD_BLOCK_DOC) {
      state->document.kind = node_kind::document;
      state->block_stack.push_back(&state->document);
      state->block_types.push_back(type);
      return;
    }
    node next;
    if (!block_node(type, detail, &next)) return;
    if (type == MD_BLOCK_HR) {
      if (!state->block_stack.empty())
        state->block_stack.back()->children.push_back(std::move(next));
      return;
    }
    if (state->block_stack.empty()) {
      record_failure(state, PLAINROOT_UI_RESULT_INTERNAL_ERROR);
      throw 1;
    }
    node* parent = state->block_stack.back();
    parent->children.push_back(std::move(next));
    node* added = &parent->children.back();
    state->block_stack.push_back(added);
    state->block_types.push_back(type);
  });
}

int leave_block(MD_BLOCKTYPE type, void* detail, void* userdata) {
  (void)detail;
  auto* state = static_cast<parse_state*>(userdata);
  return safely(state, [&] {
    if (type == MD_BLOCK_THEAD || type == MD_BLOCK_TBODY ||
        type == MD_BLOCK_BLANK || type == MD_BLOCK_HR)
      return;
    if (state->block_types.empty() || state->block_types.back() != type) {
      record_failure(state, PLAINROOT_UI_RESULT_INTERNAL_ERROR);
      throw 1;
    }
    state->block_types.pop_back();
    state->block_stack.pop_back();
  });
}

int enter_span(MD_SPANTYPE type, void* detail, void* userdata) {
  auto* state = static_cast<parse_state*>(userdata);
  return safely(state, [&] {
    span_style style = state->span_stack.empty()
        ? span_style{} : state->span_stack.back();
    switch (type) {
      case MD_SPAN_EM:
      case MD_SPAN_U:
        style.decorations |= PLAINROOT_UI_RICH_TEXT_UNDERLINE;
        break;
      case MD_SPAN_STRONG:
        style.color = PLAINROOT_UI_COLOR_PRIMARY_V3;
        break;
      case MD_SPAN_CODE:
        style.decorations |= PLAINROOT_UI_RICH_TEXT_CODE;
        break;
      case MD_SPAN_DEL:
        style.decorations |= PLAINROOT_UI_RICH_TEXT_STRIKETHROUGH;
        break;
      case MD_SPAN_A:
        style.uri = attribute_text(
            static_cast<const MD_SPAN_A_DETAIL*>(detail)->href);
        break;
      case MD_SPAN_IMG:
        style.color = PLAINROOT_UI_COLOR_ON_SURFACE_VARIANT_V3;
        if (state->image_depth++ == 0) {
          if (auto* target = current_text_node(state))
            target->runs.push_back({{}, style.uri, style.color, style.decorations,
                attribute_text(static_cast<const MD_SPAN_IMG_DETAIL*>(detail)->src)});
        }
        break;
      default:
        break;
    }
    state->span_stack.push_back(std::move(style));
  });
}

int leave_span(MD_SPANTYPE type, void* detail, void* userdata) {
  (void)detail;
  auto* state = static_cast<parse_state*>(userdata);
  return safely(state, [&] {
    if (state->span_stack.empty()) {
      record_failure(state, PLAINROOT_UI_RESULT_INTERNAL_ERROR);
      throw 1;
    }
    if (type == MD_SPAN_IMG) --state->image_depth;
    state->span_stack.pop_back();
  });
}

int text(MD_TEXTTYPE type, const MD_CHAR* value, MD_SIZE length,
         void* userdata) {
  auto* state = static_cast<parse_state*>(userdata);
  return safely(state, [&] {
    std::string_view source(value == nullptr ? "" : value, length);
    if (type == MD_TEXT_CODE) {
      if (!state->block_stack.empty() &&
          state->block_stack.back()->kind == node_kind::code_block) {
        state->block_stack.back()->literal.append(source);
      } else {
        span_style style = state->span_stack.empty()
            ? span_style{} : state->span_stack.back();
        style.decorations |= PLAINROOT_UI_RICH_TEXT_CODE;
        append_run(state, source, style.color, style.decorations, style.uri);
      }
      return;
    }
    if (type == MD_TEXT_NULLCHAR && !state->block_stack.empty() &&
        state->block_stack.back()->kind == node_kind::code_block) {
      state->block_stack.back()->literal += replacement_character();
      return;
    }
    if (type == MD_TEXT_BR) {
      span_style style = state->span_stack.empty()
          ? span_style{} : state->span_stack.back();
      append_run(state, "\n", style.color, style.decorations, style.uri);
      return;
    }
    if (type == MD_TEXT_SOFTBR) {
      span_style style = state->span_stack.empty()
          ? span_style{} : state->span_stack.back();
      append_run(state, " ", style.color, style.decorations, style.uri);
      return;
    }
    if (type == MD_TEXT_NULLCHAR) {
      const auto replacement = replacement_character();
      span_style style = state->span_stack.empty()
          ? span_style{} : state->span_stack.back();
      append_run(state, replacement, style.color, style.decorations, style.uri);
      return;
    }
    if (type == MD_TEXT_ENTITY) {
      const auto decoded = decode_entity(source);
      span_style style = state->span_stack.empty()
          ? span_style{} : state->span_stack.back();
      append_run(state, decoded, style.color, style.decorations, style.uri);
      return;
    }
    span_style style = state->span_stack.empty()
        ? span_style{} : state->span_stack.back();
    append_run(state, source, style.color, style.decorations, style.uri);
  });
}

}  // namespace

namespace plainroot::ui::mdviewer {

plainroot_ui_result_v1 parse_markdown(const char* markdown, uint32_t length,
                                    uint32_t extensions, node* document) {
  if ((length != 0 && markdown == nullptr) || document == nullptr)
    return PLAINROOT_UI_RESULT_INVALID_ARGUMENT;
  if (!valid_utf8(std::string_view(markdown == nullptr ? "" : markdown,
                                   length)))
    return PLAINROOT_UI_RESULT_INVALID_ARGUMENT;
  try {
    parse_state state;
    state.span_stack.emplace_back();
    MD_PARSER parser{};
    parser.abi_version = 0;
    parser.flags = MD_FLAG_NOHTML;
    if ((extensions & PLAINROOT_UI_MDVIEWER_TABLES) != 0)
      parser.flags |= MD_FLAG_TABLES;
    if ((extensions & PLAINROOT_UI_MDVIEWER_STRIKETHROUGH) != 0)
      parser.flags |= MD_FLAG_STRIKETHROUGH;
    if ((extensions & PLAINROOT_UI_MDVIEWER_TASK_LISTS) != 0)
      parser.flags |= MD_FLAG_TASKLISTS;
    if ((extensions & PLAINROOT_UI_MDVIEWER_ADMONITIONS) != 0)
      parser.flags |= MD_FLAG_ADMONITIONS;
    parser.enter_block = enter_block;
    parser.leave_block = leave_block;
    parser.enter_span = enter_span;
    parser.leave_span = leave_span;
    parser.text = text;
    const char* input = markdown == nullptr ? "" : markdown;
    const int result = md_parse(input, length, &parser, &state);
    if (state.failure != PLAINROOT_UI_RESULT_OK) return state.failure;
    if (result == -1) return PLAINROOT_UI_RESULT_OUT_OF_MEMORY;
    if (result != 0 || !state.block_stack.empty() ||
        !state.block_types.empty())
      return PLAINROOT_UI_RESULT_INTERNAL_ERROR;
    *document = std::move(state.document);
    return PLAINROOT_UI_RESULT_OK;
  } catch (const std::bad_alloc&) {
    return PLAINROOT_UI_RESULT_OUT_OF_MEMORY;
  } catch (...) {
    return PLAINROOT_UI_RESULT_INTERNAL_ERROR;
  }
}

}  // namespace plainroot::ui::mdviewer
