# plainroot-ui-mdviewer

`plainroot-ui-mdviewer` parses Markdown with MD4C and builds a widget subtree for
`plainroot-ui`. It is a separate shared library so applications can choose
whether to include Markdown support.

The initial renderer handles headings, paragraphs, emphasis, links, inline and
fenced code, ordered and unordered lists, task-list markers, block quotes,
horizontal rules, tables, and optional MD4C admonitions. Raw HTML remains inert.
Applications can supply an image resolver through `plainroot_ui_mdviewer_create_v2`.
Return a borrowed renderer image ID and logical dimensions to draw an inline image.
Unresolved images display their alternative text. Linked images activate the enclosing link.
The application owns resource lookup and loading. Heading level and table header styling use
semantic colors and underlining; the current UI text contract has one font size
per context. Wide tables keep their rich text and scroll horizontally within
their own viewport; vertical scrolling continues to move the document.

Link activation is delegated to the application. The viewer does not open
links, load image URLs, or resolve document-relative paths. The supplied source
must be UTF-8 Markdown.

Markdown tables use an aligned grid for up to 256 columns. Wider tables
retain every cell in separate rows within the horizontal scroll area.

## Styling

Markdown widgets receive stable `plainroot-md-*` style classes. These classes
work with the stylesheet configured on the owning `plainroot-ui` context, so an
application can style Markdown with its normal theme-aware CSS subset. The
classes include `plainroot-md-document`, `plainroot-md-heading` and
`plainroot-md-heading-1` through `plainroot-md-heading-6`,
`plainroot-md-paragraph`, `plainroot-md-list`, `plainroot-md-list-ordered`,
`plainroot-md-list-unordered`, `plainroot-md-list-item`,
`plainroot-md-list-item-content`, `plainroot-md-list-marker`,
`plainroot-md-code-block`, `plainroot-md-quote`, `plainroot-md-admonition`,
`plainroot-md-admonition-title`, `plainroot-md-table`, `plainroot-md-table-cell`,
`plainroot-md-table-header`, and
`plainroot-md-horizontal-rule`.

```css
.plainroot-md-heading-1 {
  color: var(--plainroot-color-primary);
  background-color: var(--plainroot-color-surface-container);
  border-radius: 8px;
}

.plainroot-md-code-block {
  background-color: var(--plainroot-color-surface-container);
  border-radius: 8px;
}
```

Stylesheets remain owned by the application and apply to the UI context.
Markdown class names are prefixed to avoid colliding with ordinary application
classes. Document-embedded CSS is not interpreted.

Labeled C, C++, and Meson fences use shared `plainroot-source` token ranges
and semantic theme roles. Unlabeled and unsupported fences use the standard code
color. Fences beyond the shared analysis limit or the viewer's span budget
remain readable in the standard code color.
Code blocks use left-to-right layout inside either document direction.
Use `plainroot_ui_mdviewer_code_block_create_v1` to show a standalone file
with the same syntax colors, passing its literal UTF-8 source and language ID.

```c
plainroot_ui_widget *document = NULL;
const char markdown[] = "# Hello\n\nA **Markdown** paragraph.";
plainroot_ui_result_v1 result = plainroot_ui_mdviewer_create_v1(
    context, markdown, sizeof(markdown) - 1, NULL, &document);
if (result == PLAINROOT_UI_RESULT_OK)
  plainroot_ui_context_set_root_v1(context, document);
```

To render a Markdown image, use v2 and supply a resolver for the application's
document context. For example, a host with one uploaded preview can map a
document-relative name to that resource:

```c
#include <string.h>

static int resolve_preview(void *data, const char *uri, uint32_t length,
                           plainroot_render_image_id *image,
                           float *width, float *height) {
  if (length != sizeof("preview.png") - 1 ||
      memcmp(uri, "preview.png", length) != 0)
    return 0;
  *image = *(const plainroot_render_image_id *)data;
  *width = 96;
  *height = 64;
  return 1;
}

/* Inside the host, preview_id is an uploaded resource owned by the window. */
plainroot_ui_mdviewer_options_v2 options = {0};
options.struct_size = sizeof(options);
options.base.struct_size = sizeof(options.base);
options.base.user_data = &preview_id;
options.resolve_image = resolve_preview;
const char source[] = "Preview: ![Color sample](preview.png)";
plainroot_ui_mdviewer_create_v2(context, source, sizeof(source) - 1,
                               &options, &document);
```

Applications can link with `pkg-config --cflags --libs plainroot-ui-mdviewer`.

## Build

The normal build uses installed `plainroot-ui`, `plainroot-source` from
`plainroot-core`, and MD4C 0.6.0 or newer.

```sh
meson setup build
meson compile -C build
```

For local development, point Meson at the UI build and MD4C source directories
and add the Core build's uninstalled pkg-config directory.

```sh
export PKG_CONFIG_PATH=/path/to/plainroot-core/build/meson-uninstalled
meson setup build-local \
  -Dplainroot_ui_source_dir=/path/to/plainroot-ui \
  -Dplainroot_ui_build_dir=/path/to/plainroot-ui/build \
  -Dmd4c_source_dir=/path/to/md4c
meson compile -C build-local
```

MD4C is distributed under the MIT license. A system MD4C library is the normal
runtime dependency; the source-directory option is intended for local builds.
When `fc-match` finds a monospace font, `meson test` renders a fence headlessly
and checks the UTF-8 ranges it colors. It also verifies a linked image click,
empty alternative text, and a host declining an image.

## License

Copyright © 2026 Alexei Nasra. This project is licensed under the GNU General Public License, version 3 or any later version. See [LICENSE](LICENSE).
