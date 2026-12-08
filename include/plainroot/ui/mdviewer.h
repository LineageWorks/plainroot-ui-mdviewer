/**
 * @file
 * @brief Markdown document rendering and interaction in a Plainroot UI widget tree.
 */

#ifndef PLAINROOT_UI_MDVIEWER_H
#define PLAINROOT_UI_MDVIEWER_H

#include <plainroot/ui/content.h>

#ifdef __cplusplus
extern "C" {
#endif

#if defined _WIN32 || defined __CYGWIN__
#  ifdef PLAINROOT_UI_MDVIEWER_BUILD
#    define PLAINROOT_UI_MDVIEWER_API __declspec(dllexport)
#  else
#    define PLAINROOT_UI_MDVIEWER_API __declspec(dllimport)
#  endif
#elif defined __GNUC__
#  define PLAINROOT_UI_MDVIEWER_API __attribute__((visibility("default")))
#else
#  define PLAINROOT_UI_MDVIEWER_API
#endif

#define PLAINROOT_UI_MDVIEWER_ABI_VERSION 1u

typedef enum plainroot_ui_mdviewer_extension_v1 {
  PLAINROOT_UI_MDVIEWER_TABLES = 1u << 0,
  PLAINROOT_UI_MDVIEWER_STRIKETHROUGH = 1u << 1,
  PLAINROOT_UI_MDVIEWER_TASK_LISTS = 1u << 2,
  PLAINROOT_UI_MDVIEWER_ADMONITIONS = 1u << 3,
  /** Let prose paragraphs follow their contents. Code blocks remain LTR. */
  PLAINROOT_UI_MDVIEWER_AUTO_PARAGRAPH_DIRECTION = 1u << 4,
} plainroot_ui_mdviewer_extension_v1;

typedef struct plainroot_ui_mdviewer_options_v1 {
  uint32_t struct_size;
  /** Select optional MD4C extensions; unknown bits are rejected. */
  uint32_t extensions;
  /** Zero selects the default value. Distances use logical UI units. */
  float block_spacing;
  float code_viewport_width;
  uint32_t code_visible_lines;
  plainroot_ui_link_activated_fn link_activated;
  void *user_data;
} plainroot_ui_mdviewer_options_v1;

/** Called synchronously during document creation. The application resolves
 * the destination in its own document context and retains ownership of the
 * returned renderer resource. Return zero to display the alternative text. */
typedef int (*plainroot_ui_mdviewer_resolve_image_fn)(
    void *user_data, const char *destination, uint32_t destination_length,
    plainroot_render_image_id *image, float *width, float *height);

typedef struct plainroot_ui_mdviewer_options_v2 {
  uint32_t struct_size;
  plainroot_ui_mdviewer_options_v1 base;
  plainroot_ui_mdviewer_resolve_image_fn resolve_image;
} plainroot_ui_mdviewer_options_v2;

PLAINROOT_UI_MDVIEWER_API plainroot_ui_result_v1
plainroot_ui_mdviewer_create_v2(
    plainroot_ui_context *context, const char *markdown_utf8,
    uint32_t markdown_length, const plainroot_ui_mdviewer_options_v2 *options,
    plainroot_ui_widget **root);

/** Create a standalone, selectable source block using the same syntax colors
 * as a fenced code block. The UTF-8 text is literal and copied. language is a
 * NUL-terminated fence language label. Unknown languages use one text color.
 * A positive visible_lines creates a fixed-height scrollable code block;
 * zero creates selectable rich text that wraps at viewport_width. Both force
 * left-to-right code layout, including in right-to-left contexts. */
PLAINROOT_UI_MDVIEWER_API plainroot_ui_widget*
plainroot_ui_mdviewer_code_block_create_v1(
    plainroot_ui_context *context, const char *utf8, uint32_t length,
    const char *language, float viewport_width, uint32_t visible_lines);

/** Parses UTF-8 CommonMark and creates a renderer-neutral widget subtree owned
 * by context. Tables, strikethrough, and task lists are enabled when options
 * is NULL. Raw HTML is always treated as inert text. The result root is
 * borrowed from context and can be attached to another widget or set as its
 * root. Link callbacks run synchronously when a link is activated. */
PLAINROOT_UI_MDVIEWER_API uint32_t plainroot_ui_mdviewer_abi_version(void);
PLAINROOT_UI_MDVIEWER_API plainroot_ui_result_v1
plainroot_ui_mdviewer_create_v1(
    plainroot_ui_context *context, const char *markdown_utf8,
    uint32_t markdown_length, const plainroot_ui_mdviewer_options_v1 *options,
    plainroot_ui_widget **root);

#ifdef __cplusplus
}
#endif

#endif
