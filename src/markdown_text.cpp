#include "markdown_internal.hpp"

namespace {

void append_codepoint(std::string& output, uint32_t value) {
  if (value == 0 || value > 0x10ffff ||
      (value >= 0xd800 && value <= 0xdfff)) {
    output += plainroot::ui::mdviewer::replacement_character();
  } else if (value <= 0x7f) {
    output.push_back(static_cast<char>(value));
  } else if (value <= 0x7ff) {
    output.push_back(static_cast<char>(0xc0 | (value >> 6)));
    output.push_back(static_cast<char>(0x80 | (value & 0x3f)));
  } else if (value <= 0xffff) {
    output.push_back(static_cast<char>(0xe0 | (value >> 12)));
    output.push_back(static_cast<char>(0x80 | ((value >> 6) & 0x3f)));
    output.push_back(static_cast<char>(0x80 | (value & 0x3f)));
  } else {
    output.push_back(static_cast<char>(0xf0 | (value >> 18)));
    output.push_back(static_cast<char>(0x80 | ((value >> 12) & 0x3f)));
    output.push_back(static_cast<char>(0x80 | ((value >> 6) & 0x3f)));
    output.push_back(static_cast<char>(0x80 | (value & 0x3f)));
  }
}

}  // namespace

namespace plainroot::ui::mdviewer {

std::string replacement_character() { return "\xef\xbf\xbd"; }

bool valid_utf8(std::string_view input) {
  size_t index = 0;
  while (index < input.size()) {
    const auto lead = static_cast<unsigned char>(input[index]);
    if (lead <= 0x7f) {
      ++index;
      continue;
    }
    uint32_t value = 0;
    size_t continuation = 0;
    if (lead >= 0xc2 && lead <= 0xdf) {
      value = lead & 0x1f;
      continuation = 1;
    } else if (lead >= 0xe0 && lead <= 0xef) {
      value = lead & 0x0f;
      continuation = 2;
    } else if (lead >= 0xf0 && lead <= 0xf4) {
      value = lead & 0x07;
      continuation = 3;
    } else {
      return false;
    }
    if (input.size() - index <= continuation) return false;
    for (size_t offset = 1; offset <= continuation; ++offset) {
      const auto byte = static_cast<unsigned char>(input[index + offset]);
      if ((byte & 0xc0) != 0x80) return false;
      value = (value << 6) | (byte & 0x3f);
    }
    if ((continuation == 1 && value < 0x80) ||
        (continuation == 2 && value < 0x800) ||
        (continuation == 3 && value < 0x10000) || value > 0x10ffff ||
        (value >= 0xd800 && value <= 0xdfff))
      return false;
    index += continuation + 1;
  }
  return true;
}

std::string decode_entity(std::string_view text) {
  if (text.size() < 3 || text.front() != '&' || text.back() != ';')
    return std::string(text);
  const auto name = text.substr(1, text.size() - 2);
  if (name == "amp") return "&";
  if (name == "lt") return "<";
  if (name == "gt") return ">";
  if (name == "quot") return "\"";
  if (name == "apos") return "'";
  if (name == "nbsp") return "\xc2\xa0";
  if (name.empty() || name.front() != '#') return std::string(text);

  uint32_t base = 10;
  size_t offset = 1;
  if (offset < name.size() &&
      (name[offset] == 'x' || name[offset] == 'X')) {
    base = 16;
    ++offset;
  }
  if (offset == name.size()) return replacement_character();
  uint32_t value = 0;
  for (; offset < name.size(); ++offset) {
    const char digit = name[offset];
    uint32_t part = 0;
    if (digit >= '0' && digit <= '9') part = digit - '0';
    else if (base == 16 && digit >= 'a' && digit <= 'f')
      part = digit - 'a' + 10;
    else if (base == 16 && digit >= 'A' && digit <= 'F')
      part = digit - 'A' + 10;
    else return replacement_character();
    if (part >= base || value > (0x10ffffU - part) / base)
      return replacement_character();
    value = value * base + part;
  }
  std::string result;
  append_codepoint(result, value);
  return result;
}

}  // namespace plainroot::ui::mdviewer
