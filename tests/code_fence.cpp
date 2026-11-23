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

std::vector<Emission> emit_fence(std::string_view label, std::string_view source,
                                 const std::vector<char>& font,
                                 uint32_t direction = PLAINROOT_UI_TEXT_LTR) {
  plainroot_ui_context_options_v1 options{};
  options.struct_size = sizeof(options);
  options.font_data = font.data();
  options.font_data_size = font.size();
  options.language = direction == PLAINROOT_UI_TEXT_RTL ? "ar" : "en";
  options.text_direction = direction;
  const std::unique_ptr<plainroot_ui_context, decltype(&plainroot_ui_context_destroy)>
      context(plainroot_ui_context_create_v1(&options), plainroot_ui_context_destroy);
  check(context != nullptr, "create fixture UI context");

  std::string markdown = "```";
  markdown += label;
  markdown += '\n';
  markdown += source;
  markdown += "```\n";
  plainroot_ui_widget* root = nullptr;
  check(plainroot_ui_mdviewer_create_v1(context.get(), markdown.data(), markdown.size(), nullptr, &root) ==
        PLAINROOT_UI_RESULT_OK &&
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
    if (command.layout == nullptr) continue;
    uint32_t count = 0;
    const auto* text = plainroot_render_text_layout_utf8(command.layout, &count);
    const auto& color = command.base.color;
    output.push_back({std::string(text, count), {color[0], color[1], color[2], color[3]}, command.base.x});
  }
  return output;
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
