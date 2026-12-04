#include <plainroot/render/render.h>
#include <plainroot/render/text.h>
#include <plainroot/source/source.h>
#include <plainroot/ui/mdviewer.h>

#include <array>
#include <algorithm>
#include <fstream>
#include <iostream>
#include <iterator>
#include <memory>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

void check(bool condition, const char* message) {
  if (!condition) throw std::runtime_error(message);
}

struct Emission {
  std::string text;
  std::array<float, 4> color;
  float x;
};

struct ImageReview {
  unsigned resolved = 0;
  std::vector<std::string> requested;
  std::string activated;
};

std::vector<Emission> emit_document(std::string_view markdown,
                                 const std::vector<char>& font,
                                 uint32_t direction, ImageReview* images = nullptr) {
  plainroot_ui_context_options_v1 options{};
  options.struct_size = sizeof(options);
  options.font_data = font.data();
  options.font_data_size = font.size();
  options.language = direction == PLAINROOT_UI_TEXT_RTL ? "ar" : "en";
  options.text_direction = direction;
  const std::unique_ptr<plainroot_ui_context, decltype(&plainroot_ui_context_destroy)>
      context(plainroot_ui_context_create_v1(&options), plainroot_ui_context_destroy);
  check(context != nullptr, "create fixture UI context");

  plainroot_ui_widget* root = nullptr;
  plainroot_ui_mdviewer_options_v2 settings{};
  settings.struct_size = sizeof(settings);
  settings.base.struct_size = sizeof(settings.base);
  settings.base.user_data = images;
  settings.base.link_activated = [](void* data, const char* uri, uint32_t length) {
    static_cast<ImageReview*>(data)->activated.assign(uri, length);
  };
  settings.resolve_image = [](void* data, const char* uri, uint32_t size,
                              plainroot_render_image_id* id, float* width, float* height) {
    auto* review = static_cast<ImageReview*>(data);
    review->requested.emplace_back(uri, size);
    *id = 42;
    *width = review->requested.back() == "invalid" ? -5 : 32;
    *height = 16;
    return static_cast<int>(review->requested.back() != "missing");
  };
  const auto result = images
      ? plainroot_ui_mdviewer_create_v2(context.get(), markdown.data(), markdown.size(), &settings, &root)
      : plainroot_ui_mdviewer_create_v1(context.get(), markdown.data(), markdown.size(), nullptr, &root);
  check(result == PLAINROOT_UI_RESULT_OK &&
        plainroot_ui_context_set_root_v1(context.get(), root) == PLAINROOT_UI_RESULT_OK,
        "mount the Markdown fence");

  const plainroot_ui_rect_v1 bounds{sizeof(bounds), 0, 0, 768, 1024};
  const std::unique_ptr<plainroot_render_command_list_v2, decltype(&plainroot_render_command_list_v2_destroy)>
      commands(plainroot_render_command_list_v2_create(), plainroot_render_command_list_v2_destroy);
  check(commands && plainroot_ui_context_layout_v1(context.get(), &bounds) == PLAINROOT_UI_RESULT_OK &&
        plainroot_ui_context_emit_v1(context.get(), commands.get()) == PLAINROOT_UI_RESULT_OK,
        "render the Markdown fence");

  std::vector<Emission> output;
  for (size_t index = 0; index < plainroot_render_command_list_v2_count(commands.get()); ++index) {
    plainroot_render_command_v2 command{};
    command.struct_size = sizeof(command);
    command.base.struct_size = sizeof(command.base);
    check(plainroot_render_command_list_v2_get(commands.get(), index, &command), "read emitted command");
    if (images && command.base.type == PLAINROOT_RENDER_COMMAND_IMAGE) {
      check(command.image_id == 42 && command.base.width == 32 && command.base.height == 16,
            "emit the borrowed image using its logical dimensions");
      if (images->resolved++ == 0) {
        plainroot_ui_event_v1 pointer{};
        pointer.struct_size = sizeof(pointer);
        pointer.x = command.base.x + 10;
        pointer.y = command.base.y + 8;
        for (auto type : {PLAINROOT_UI_EVENT_POINTER_DOWN, PLAINROOT_UI_EVENT_POINTER_UP}) {
          pointer.type = type;
          check(plainroot_ui_context_handle_event_v1(context.get(), &pointer) == PLAINROOT_UI_RESULT_OK,
                "dispatch the linked image click");
        }
      }
    }
    if (command.layout == nullptr) continue;
    uint32_t count = 0;
    const auto* text = plainroot_render_text_layout_utf8(command.layout, &count);
    const auto& color = command.base.color;
    output.push_back({std::string(text, count), {color[0], color[1], color[2], color[3]}, command.base.x});
  }
  return output;
}

std::vector<Emission> emit_fence(std::string_view label, std::string_view source,
                                 const std::vector<char>& font,
                                 uint32_t direction = PLAINROOT_UI_TEXT_LTR) {
  return emit_document("```" + std::string(label) + "\n" + std::string(source) + "```\n", font, direction);
}

void check_wrapped_code(const std::vector<char>& font) {
  plainroot_ui_context_options_v1 options{};
  options.struct_size = sizeof(options);
  options.font_data = font.data();
  options.font_data_size = font.size();
  options.language = "ar";
  options.text_direction = PLAINROOT_UI_TEXT_RTL;
  const std::unique_ptr<plainroot_ui_context, decltype(&plainroot_ui_context_destroy)>
      context(plainroot_ui_context_create_v1(&options), plainroot_ui_context_destroy);
  check(context != nullptr, "create wrapped-code context");
  const std::string source = "const alpha = 123; const beta = 456; const gamma = 789;";
  auto* block = plainroot_ui_mdviewer_code_block_create_v1(
      context.get(), source.data(), source.size(), "typescript", 120, 0);
  auto* root = plainroot_ui_box_create_v1(context.get(), PLAINROOT_UI_AXIS_VERTICAL, 0, 0);
  check(block && root && plainroot_ui_widget_add_child_v1(root, block) == PLAINROOT_UI_RESULT_OK &&
            plainroot_ui_context_set_root_v1(context.get(), root) == PLAINROOT_UI_RESULT_OK,
        "create wrapped source block");
  plainroot_ui_accessibility_info_v1 info{};
  info.struct_size = sizeof(info);
  check(plainroot_ui_widget_accessibility_v1(block, &info) == PLAINROOT_UI_RESULT_OK &&
            info.role == PLAINROOT_UI_WIDGET_RICH_TEXT,
        "wrapped source is selectable rich text");
  const plainroot_ui_rect_v1 bounds{sizeof(bounds), 0, 0, 120, 400};
  const std::unique_ptr<plainroot_render_command_list_v2,
      decltype(&plainroot_render_command_list_v2_destroy)> commands(
      plainroot_render_command_list_v2_create(), plainroot_render_command_list_v2_destroy);
  check(commands && plainroot_ui_context_layout_v1(context.get(), &bounds) == PLAINROOT_UI_RESULT_OK &&
            plainroot_ui_context_emit_v1(context.get(), commands.get()) == PLAINROOT_UI_RESULT_OK,
        "lay out and render wrapped source");
  std::set<float> rows;
  std::set<std::array<float, 4>> text_colors;
  for (size_t i = 0; i < plainroot_render_command_list_v2_count(commands.get()); ++i) {
    plainroot_render_command_v2 command{};
    command.struct_size = sizeof(command);
    command.base.struct_size = sizeof(command.base);
    check(plainroot_render_command_list_v2_get(commands.get(), i, &command), "read code command");
    if (!command.layout) continue;
    rows.insert(command.base.y);
    text_colors.insert({command.base.color[0], command.base.color[1],
                        command.base.color[2], command.base.color[3]});
  }
  check(rows.size() > 1 && text_colors.size() > 1,
        "source wraps to multiple rows and retains syntax colors");
}

std::set<std::array<float, 4>> colors(const std::vector<Emission>& output) {
  std::set<std::array<float, 4>> result;
  for (const auto& item : output) result.insert(item.color);
  return result;
}

}  // namespace

int main(int argc, char** argv) {
  try {
    check(argc == 2, "supply a fixture font path");
    std::ifstream font_file(argv[1], std::ios::binary);
    const std::vector<char> font{std::istreambuf_iterator<char>(font_file),
                                 std::istreambuf_iterator<char>()};
    check(!font.empty(), "load the fixture font");
    check_wrapped_code(font);
    const auto table = [](unsigned columns) {
      std::string header = "|", separator = "|", body = "|";
      for (unsigned i = 0; i < columns; ++i) {
        header += (i ? "h|" : "Header|");
        separator += "---|";
        body += (i ? "b|" : "Body|");
      }
      return header + "\n" + separator + "\n" + body + "\n";
    };
    const auto first_column_aligned = [](const std::vector<Emission>& cells) {
      const auto first = [&](std::string_view text) {
        return std::find_if(cells.begin(), cells.end(),
                            [&](const Emission& item) { return item.text == text; });
      };
      const auto header = first("Header"), body = first("Body");
      return header != cells.end() && body != cells.end() && header->x == body->x;
    };
    check(first_column_aligned(emit_document(table(65), font, PLAINROOT_UI_TEXT_LTR)),
          "the first body cell stays under the first header in a 65-column table");
    const auto wide = emit_document(table(257) + "\nFollowing paragraph", font, PLAINROOT_UI_TEXT_LTR);
    std::string wide_text;
    for (const auto& emission : wide) wide_text += emission.text;
    check(first_column_aligned(wide) && wide_text.ends_with("Following paragraph"),
          "tables wider than the grid preserve their rows and the following paragraph");
    ImageReview images;
    auto paragraph = emit_document(
        "Before [![**diagram**](a&amp;b)](details) ![](empty) "
        "![fallback](missing) ![bad](invalid) after", font, PLAINROOT_UI_TEXT_LTR, &images);
    std::string shown;
    for (const auto& emission : paragraph) shown += emission.text;
    check(images.resolved == 2 && images.activated == "details" &&
          images.requested == std::vector<std::string>{"a&b", "empty", "missing", "invalid"} &&
          shown.find("fallback") != std::string::npos && shown.find("bad") != std::string::npos &&
          shown.find("diagram") == std::string::npos && shown.ends_with("after"),
          "resolve linked and decorative images, preserve surrounding text and unresolved alternatives");
    constexpr std::string_view cpp = "café();\n/* café */\nconstexpr int width = 42;\n";
    const auto colored = emit_fence("c++", cpp, font);
    check(colors(colored).size() >= 3, "the labeled fence emits different semantic colors");
    struct Capture {
      std::array<plainroot_source_token_v1, 4> tokens;
      size_t count = 0;
    } capture;
    const auto result = plainroot_source_highlight_v1(PLAINROOT_SOURCE_CPP, cpp.data(), cpp.size(),
        [](const plainroot_source_token_v1* token, void* data) -> int {
          auto& output = *static_cast<Capture*>(data);
          if (output.count == output.tokens.size()) return 0;
          output.tokens[output.count++] = *token;
          return 1;
        }, &capture);
    check(result == PLAINROOT_SOURCE_OK && capture.count == capture.tokens.size(),
          "obtain the source token ranges");
    const auto unlabeled = emit_fence("", cpp, font);
    const auto plain_colors = colors(unlabeled);
    check(plain_colors.size() == 1, "unlabeled fences remain plain");
    const auto plain_color = *plain_colors.begin();
    size_t offset = 0;
    for (const auto& item : colored) {
      while (offset < cpp.size() && cpp[offset] == '\n') ++offset;
      check(cpp.substr(offset).starts_with(item.text), "the fence preserves the source text");
      const size_t end = offset + item.text.size();
      bool syntax_color = false;
      for (const auto& token : capture.tokens) {
        const size_t token_end = token.offset + token.length;
        if (offset >= token_end || end <= token.offset) continue;
        check(offset >= token.offset && end <= token_end,
              "the rendered run stays inside the shared token range");
        syntax_color = true;
      }
      check((item.color != plain_color) == syntax_color, "the fence colors the shared token bytes");
      offset = end;
    }
    check(cpp.substr(offset) == "\n", "the fence renders all source characters");
    check(colors(emit_fence("unknown", cpp, font)).size() == 1, "unknown fence languages remain plain");
    if (plainroot_source_supports_highlighting_v1(PLAINROOT_SOURCE_BASH)) {
      const auto shell = emit_fence("shell", "# café\ncd \"${PWD}\"\n", font);
      const auto expansion = std::ranges::find(shell, "${PWD}", &Emission::text);
      check(expansion != shell.end() && expansion->color != plain_color,
            "a Bash alias uses shared expansion ranges after non-ASCII text");
    }
    const auto rtl = emit_fence("c++", "constexpr int width = 42;\n", font, PLAINROOT_UI_TEXT_RTL);
    const auto keyword = std::ranges::find(rtl, "constexpr", &Emission::text);
    const auto literal = std::ranges::find(rtl, "42", &Emission::text);
    const auto punctuation = std::ranges::find(rtl, ";", &Emission::text);
    check(keyword != rtl.end() && literal != rtl.end() && punctuation != rtl.end() &&
        keyword->x < literal->x && literal->x < punctuation->x,
        "C++ code stays left to right in a right-to-left document");
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
