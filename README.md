# lattice-ui-mdviewer

`lattice-ui-mdviewer` parses Markdown with MD4C and builds a widget subtree for
`lattice-ui`. It is a separate shared library so applications can choose
whether to include Markdown support.

The initial renderer handles headings, paragraphs, emphasis, links, inline and
fenced code, ordered and unordered lists, task-list markers, block quotes,
horizontal rules, tables, and optional MD4C admonitions. Raw HTML remains inert.
Images currently display their alternative text because `lattice-ui` does not
yet provide inline image runs. Heading level and table header styling use
semantic colors and underlining; the current UI text contract has one font size
per context.

Link activation is delegated to the application. The viewer does not open
links, load image URLs, or resolve document-relative paths. The supplied source
must be UTF-8 Markdown.

## Styling

Markdown widgets receive stable `lattice-md-*` style classes. These classes
work with the stylesheet configured on the owning `lattice-ui` context, so an
application can style Markdown with its normal theme-aware CSS subset. The
classes include `lattice-md-document`, `lattice-md-heading` and
`lattice-md-heading-1` through `lattice-md-heading-6`,
`lattice-md-paragraph`, `lattice-md-list`, `lattice-md-list-ordered`,
`lattice-md-list-unordered`, `lattice-md-list-item`,
`lattice-md-list-item-content`, `lattice-md-list-marker`,
`lattice-md-code-block`, `lattice-md-quote`, `lattice-md-admonition`,
`lattice-md-admonition-title`, `lattice-md-table`, `lattice-md-table-cell`,
`lattice-md-table-header`, and
`lattice-md-horizontal-rule`.

```css
.lattice-md-heading-1 {
  color: var(--lattice-color-primary);
  background-color: var(--lattice-color-surface-container);
  border-radius: 8px;
}

.lattice-md-code-block {
  background-color: var(--lattice-color-surface-container);
  border-radius: 8px;
}
```

Stylesheets remain owned by the application and apply to the UI context.
Markdown class names are prefixed to avoid colliding with ordinary application
classes. Document-embedded CSS is not interpreted.

```c
lattice_ui_widget *document = NULL;
const char markdown[] = "# Hello\n\nA **Markdown** paragraph.";
lattice_ui_result_v1 result = lattice_ui_mdviewer_create_v1(
    context, markdown, sizeof(markdown) - 1, NULL, &document);
if (result == LATTICE_UI_RESULT_OK)
  lattice_ui_context_set_root_v1(context, document);
```

Applications can link with `pkg-config --cflags --libs lattice-ui-mdviewer`.

## Build

The normal build uses the installed `lattice-ui` and MD4C 0.6.0 or newer
development dependencies:

```sh
meson setup build
meson compile -C build
```

For local development without installing either project, point Meson at the
source and build directories:

```sh
meson setup build-local \
  -Dlattice_ui_source_dir=/path/to/lattice-ui \
  -Dlattice_ui_build_dir=/path/to/lattice-ui/build \
  -Dmd4c_source_dir=/path/to/md4c
meson compile -C build-local
```

MD4C is distributed under the MIT license. A system MD4C library is the normal
runtime dependency; the source-directory option is intended for local builds.

## License

Copyright © 2026 Alexei Nasra. This project is licensed under the GNU General Public License, version 3 or any later version. See [LICENSE](LICENSE).
