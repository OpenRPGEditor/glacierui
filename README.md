# GlacierUI

GlacierUI is a C++23 widget toolkit for desktop applications. If you’ve built
an editor with Qt Widgets, the layout system, signals, and parent-owned widgets
should feel familiar. GlacierUI draws its own controls and uses SDL3 by default
for windows and input. It doesn’t depend on Qt.

## Try the gallery

Start with CMake 3.25 or newer, a C++23 compiler, pkg-config and FriBidi.
On Linux, install Fontconfig as well. Install librsvg for SVG icons.

CMake looks for SDL3, FreeType, HarfBuzz, libpng, nlohmann_json and zlib on
your system. If a package is missing, CMake tells you which source it will
build and fetches a pinned revision on the first build. For offline builds,
unpack the dependency under `vendor/<name>` or pass a path such as
`-DFETCHCONTENT_SOURCE_DIR_HARFBUZZ=/path/to/harfbuzz`. The names and
revisions are in `vendor/Dependencies.cmake` and `cmake/Shaders.cmake`.

On Linux, CMake checks each native renderer separately. OpenGL needs
libepoxy and Vulkan needs the Vulkan 1.3 headers and loader. A missing dependency disables
only that renderer. Both use SDL3 for windows and input by default. Install
GLFW 3.4 or newer to use the gallery’s `--glfw` option.

| Linux build | CMake option |
| --- | --- |
| SDL3 and native OpenGL | `-DGLACIER_WITH_VULKAN=OFF` |
| SDL3 and native Vulkan | `-DGLACIER_WITH_OPENGL=OFF` |
| SDL3 alone | `-DGLACIER_NATIVE_GRAPHICS=OFF` |

Both native options default to `ON`. The umbrella switch disables both
without changing your individual choices. Native builds use installed
glslang and SDL ShaderCross or build them from pinned sources.
At runtime glslang compiles the GLSL sources in `assets/shaders` to SPIR-V.
ShaderCross translates those modules to HLSL or Metal source on demand.
Only the source files are listed in the optional resource manifest. Compiled
modules are cached in the application configuration directory.

```sh
cmake -S . -B build
cmake --build build --parallel
./build/glacier_demo
```

For a small working example, start with [minimal.cpp](examples/minimal.cpp)
and run `./build/glacier_minimal`. To try the gallery with a different
renderer, pass `--gl` or `--vulkan`. Add `--glfw` to use GLFW for input
and windows on Linux.

In the gallery, start with the Inspector. Drag its title over the Hierarchy panel and release
on the middle target to put the two panels in tabs. The four side targets
split the panel instead. You can drag a divider to resize the panels, press
Escape to cancel a drag, or double-click a title to move the panel into its
own window. Drag the dotted grip to float a toolbar. Use the button at
the right of a floating toolbar or panel title to dock it again.

On Wayland, use SDL for borderless dragging. The compositor moves the
window when you drag its title or grip. GLFW currently lacks that
operation on Wayland.

The gallery remembers your layout and theme. You can switch between the
dark Glacier palette and the light Snowfield palette from the View menu.

## Colors and styles

The gallery’s **View → UI Animations** switch remembers your preference.
Set `theme.metrics.transitionMs` to adjust the duration in milliseconds
or use zero for immediate updates. The default is 90 ms.


Choose **View → Use System Colors** in the gallery, or call `Theme::system()`
on the UI thread to read the current desktop palette. Call it again to pick
up later changes. On Linux the desktop settings portal supplies the color
scheme and accent. GTK 3 can supply the rest of the palette. Windows and
macOS use their native color APIs. If no palette is available, it falls back to a built-in
theme using SDL’s light or dark preference when available.

You can change a single control or apply rules across a theme.

```cpp
auto theme = glacier::Theme::system();
glacier::PushButton save("Save");
save.setObjectName("save");
theme.setStyleSheet(R"(
  PushButton#save {
    background: #145876;
    color: white;
  }

  PushButton#save:hover {
    background: #187195;
  }
)");
save.setStyleSheet("border: 1px solid #82daff; border-radius: 5px;");
```

Use GlacierUI class names in selectors. A stylesheet on a widget also
applies to its descendants. For example, `GroupBox > PushButton` selects
direct children and `GroupBox PushButton` matches buttons at any depth.
You can combine `*`, object names, comma-separated selectors and the states `:hover`,
`:pressed`, `:disabled`, `:focus` and `:checked` where applicable.
Buttons, labels, check boxes, line edits, combo boxes, spin boxes and plain
widgets use these rules. More specific rules win, then later rules. Local
styles take precedence over theme rules.

Use `color`, `background-color` (or `background`), `border-color`,
`border-width`, `border-radius` and solid borders or `border: none`.
Colors accept `#RGB`, `#RRGGBB`, `#RRGGBBAA`, `black`, `white` and
`transparent`. Pass an empty string to clear a sheet. Syntax errors return
`false` and leave the existing rules intact.

## Add GlacierUI to a project

If you’ve checked out this repository under `external/glacierui`, add these
lines after creating your application target.

```cmake
set(GLACIER_BUILD_EXAMPLES OFF)
set(GLACIER_BUILD_TESTS OFF)
add_subdirectory(external/glacierui)
target_link_libraries(my_app PRIVATE Glacier::UI)
```

Keep the `assets` directory available in your application’s working directory.
The gallery build copies it for you by default.

To embed assets, set `GLACIER_WITH_GRC` to `ON` before adding GlacierUI.
This builds the C++23 resource compiler in [tools/ResourceCompiler](tools/ResourceCompiler)
and requires nlohmann_json. You can pass files directly.

```cmake
glacier_add_resources(my_app PREFIX /icons FILES save.png)
```

Read the bytes with `glacier::Resource::read(":/icons/save.png")`.
For aliases or groups of files, use `MANIFESTS assets/app.grc` instead
of `FILES`. Flat entries and nested groups can share the same array.
A group's `path` sets the directory for its children. Use `prefix` to give
the group a different name in the resource tree, or `alias` to rename a file.

```json
{
  "prefix": "/app",
  "files": [
    "about.txt",
    {"path": "designer.ui.json", "embed": "dev"},
    {"path": "icons", "prefix": "toolbar", "files": [
      "save.svg",
      {"path": "tools", "files": [{"path": "brush.svg", "alias": "paint.svg"}]}
    ]}
  ]
}
```

This mounts `icons/tools/brush.svg` at `:/app/toolbar/tools/paint.svg`.
Choose how each file or group ships with the application.

| Embed setting | Manifest value | Included in |
| --- | --- | --- |
| Embed | `"embed"` or `true` | All builds (default) |
| Dev | `"dev"` | Debug builds only |
| Drop | `"drop"` or `false` | No builds |

A child can further restrict its parent’s setting. For example, a file
marked **Embed** inside a **Dev** group only ships in Debug builds.
Skipped files stay in the manifest and are omitted from build dependencies.
See the gallery’s [JSON manifest](assets/glacier.grc).

Open a manifest with `glacier_editor assets/glacier.grc` or switch to
**Resources** in the layout editor. Select a group before adding files.
Edit its prefix or a file’s alias in the right pane, where you can preview
PNG images and, with SVG support enabled, vector images.
Click the checkbox or press Space to cycle through the three settings.
The tree shows the effective setting and marks inherited restrictions.

## Build a small panel

Create widgets once and keep them in a parent widget. The parent owns them,
and the layout decides where they go. Here’s a panel that updates its label
when you click Apply.

```cpp
#include <glacier/Glacier.hpp>

int main() {
  glacier::Widget panel;
  auto* layout = panel.setLayout<glacier::VBoxLayout>();
  auto* status = panel.emplaceChild<glacier::Label>("Ready");
  auto* apply = panel.emplaceChild<glacier::PushButton>("Apply");
  apply->setIcon(glacier::Image::loadPNG("assets/icons/apply.png"));

  layout->addWidget(status);
  layout->addWidget(apply);
  auto connection = apply->clicked.connectScoped([status] {
    status->setText("Changes applied");
  });
  panel.setGeometry({0, 0, 240, 96});
  apply->click();
}
```

Keep `connection` alive for as long as you want the handler to run. The
application’s event loop routes input to the widgets and renders the panel
each frame. See [the gallery](examples/main_demo.cpp) for a complete example.

The same `PushButton` handles all three button styles. Leave out `setIcon`
for a text button or pass an empty label for an image button. `setIconSize`
sets the space available for the image in logical pixels. The image keeps
its aspect ratio. You can also use `Image::fromRGBA8` for pixels already
in memory.

## Fonts

The default is Noto Sans. Try the Persian, Japanese and Sinhala fields in
the gallery. GlacierUI uses Noto Sans Arabic, an installed Japanese font and
Noto Sans Sinhala as fallbacks. FriBidi orders mixed-direction text, HarfBuzz
shapes it, and FreeType rasterizes the glyphs at the window’s display scale.

For Sinhala the font manager looks for the installed regular face first and
falls back to the bundled copy. Use `FontManager::systemFonts()` to list
installed faces or `registerSystemFont("Family Name")` to load a regular face.
Use `app.fontManager()` to register a font file, choose the default face,
or change the fallback order. For a single heading, pass a `FontDescriptor`
to both `measureText` and `drawText`. Despite its name, `pointSize` is
measured in logical UI pixels.

## Script editor

`ScriptEditor` is a multiline widget. Pass input to `handleEvent` and listen
to `textChanged`. Load a language with `LanguageDefinition::load(path)` and
pass the result to `setLanguage` when it succeeds. A malformed file returns
an empty optional, so the editor can keep the last working definition.

```json
{
  "name": "Example",
  "keywords": ["if", "else", "return"],
  "lineComment": "//",
  "quotes": "\"'",
  "indentation": 2
}
```

## Tests

```sh
ctest --test-dir build --output-on-failure
```

With SDL3 available, the tests exercise offscreen OpenGL and Vulkan. To
save the gallery test frames, set `GLACIER_SCREENSHOT_DIR` to a directory
before running the tests. The files are written in PPM format.

For a longer HiDPI run on your current display, try
`./build/glacier_hidpi_tests 10`. Each pass draws two windows at twelve
zoom levels across four scaling modes. On Linux, set `SDL_VIDEO_DRIVER`
to `x11`, `wayland`, or `offscreen` to choose the display backend.

For a build without a window system, configure with
`-DGLACIER_WITH_SDL3=OFF`. The null backend exercises layout and drawing
commands without opening a window.

## License

GlacierUI is available under the [MIT license](LICENSE). See the
[third-party notices](THIRD_PARTY_NOTICES.md) for font licenses, library
credits, and design references.

## Diagnostics

A `glacier::DiagnosticBag` keeps messages in order and prints them to stderr
by default. Pass a callback to route them elsewhere. An empty callback keeps
the messages without printing them.

```cpp
glacier::DiagnosticBag diagnostics;
diagnostics.warning("Missing font {}", family);
diagnostics.error("Could not open {}", filename);
```

Use `entries()` to display all messages, or `hasErrors()` and `lastError()`
for a short status message. Call `clear()` before reusing the bag. To use
spdlog, include `<glacier/core/SpdlogSink.hpp>` and construct the bag with
`glacier::spdlogSink(logger)`. Keep the logger alive while the bag is in use.

## Loading a form from JSON

A JSON array stacks controls vertically. A string is a label. Give a control an
`id` when you need to read or change its value. A button can name an action
directly. The default spacing, sizing and enabled state can all be omitted.

```json
[
  "Project",
  {"type":"LineEdit","id":"name"},
  {"type":"PushButton","text":"Create","action":"create"}
]
```

Load the string with `form.load(json, diagnostics)` on a `glacier::JsonLayout`.
Set its geometry, render it like any widget and forward input to
`form.handleEvent(event)`. The `action` signal supplies an ID, action and
value. Read the project name with `form.value("name")`. A failed load keeps
the previous form alive and adds the error to the diagnostic bag.

Mark the `text` of a label, button or group title for translation with
`{"type":"Label","text":"Project","translatable":true}`. JSON and compiled
forms refresh marked captions when the language changes. A marked `LineEdit`
keeps its translated default until the first edit. Its placeholder follows
the current language even after you type. Unmarked text, IDs and action
names stay literal.

Run `i18n/extract.sh` with GNU gettext and jq installed to update the catalogs.
Use `trKey("Save")` when you need to keep the original key for a later
`tr()` call, such as when the editor refreshes its toolbar.

Button `width` and `height` fix each dimension independently. For example,
`{"type":"PushButton","text":"Next\nPage","width":96,"height":56,"horizontalTextAlignment":"left","verticalTextAlignment":"top"}`
places a two-line caption at the upper left. Horizontal choices are `left`,
`center` and `right`. Vertical choices are `top`, `center` and `bottom`.
In C++, call `setFixedSize({96, 56})`, `setFixedWidth()` or `setFixedHeight()`
and `setTextAlignment(Alignment::Leading, Alignment::Leading)`. A push button
aligns its icon and caption together.

For a three-state checkbox, use
`{"type":"CheckBox","tristate":true,"checkState":"partial"}`.
Set the initial `checkState` to `"unchecked"`, `"partial"` or `"checked"`,
or use the boolean `checked` property. Three-state controls send
`checkStateChanged` with `"false"`, `"partial"` or `"true"`. The same values
work with `form.setValue()` and the `setCheckState` slot. Binary checkboxes
continue to send `toggled`.

The dial designs draw on Simon Altschuler’s [imgui-knobs](https://github.com/altschuler/imgui-knobs).
Run `build/glacier_editor --preview examples/layouts/Dials.json` and drag
the slider to compare all seven dials at the same value. Existing dials use
`classic`. Choose `volume`, `ring`, `segmented`, `needle`, `balance` or `orbit`
with the inspector’s `dialStyle` property. For a volume knob, use
`{"type":"Dial","dialStyle":"volume","value":50}` or call
`dial.setDialStyle(glacier::Dial::Style::Volume)`.

See [Volume.json](examples/layouts/Volume.json) for a two-way connection.
The dial and integer spin box share whole numbers, rounded to the nearest
integer with ties away from zero. The first direction supplies the initial
value. Use `DoubleSpinBox` for fractional values. Programmatic changes
synchronize connected properties without sending user actions to the host.

[Bindings.json](examples/layouts/Bindings.json) pairs a checkbox’s caption
with a text field and its checked state with a toggle button. Connect each
direction separately. All widgets support `enabledChanged` → `setEnabled`
and `visibilityChanged` → `setVisible`. Use `textChanged` → `setText` for
captions, `toggled` → `setChecked` for switches and `checkStateChanged` →
`setCheckState` for three-state controls. A wire runs at most once per
change. Click actions and constant arguments remain input-driven.

Add `"toolTip": "Save the current project"` to a layout node to show help on
hover. Set `"translatable": true` to translate the hint with its caption.
In C++, call `setToolTip()` on a widget or toolbar action. Keep a
`glacier::ToolTip` per window, pass input to `handleEvent()`, call `track()`
on each visible root in drawing order and call `render()` last.

To edit a form, run `build/glacier_editor layout.json`. The editor shows a live
preview and the events from each control. An invalid edit leaves the previous
preview in place. Embed the same tool in a host with `glacier::LayoutEditor`,
`setSource()` and `source()`. Set `GLACIER_BUILD_EDITOR=OFF` to skip the
standalone executable.

Use **File** to create, open or save a form. **View** switches between
Design, Connections, Buddies, Tab order, Preview and Resources. Switching
modes keeps the live controls intact. Choose **Reload** to read the layout again.

Use **Connections** for signals and slots. In **Buddies**, drag a label to the
control it should focus. In **Tab order**, click controls in sequence and
right-click any control to skip it or restore it. Tab and the arrow keys move
the selection, Enter chooses a control and Escape restarts numbering.
Launch directly in either mode with `--buddies` or `--tab-order`.

Choose **Help → Search help** to search headings and page text. Add your
own guide with `build/glacier_editor --help-page docs/mapping.md`. Repeat
the option for more pages. Use the filename stem for internal links such
as `[Map tools](mapping#tools)`. The reader supports headings, bullets,
inline code and links between pages.

Writable files have an **Edit** button. The outline follows the headings
as you type. Click a heading to jump to its source or use **Hide outline**
for a full-width editor. **Preview** shows the formatted draft, and
**Source** takes you back to the same cursor position. **Save** or Ctrl+S writes the page
and updates search. If the file changed on disk, the editor keeps your
draft open. Embedded pages and read-only files stay in reading mode.
Hosts can register a file with `DesignerWindow::addHelpFile()` or pass
Markdown text directly to `addHelpPage()`.

To host the same designer in a secondary window, link `Glacier::Designer`
and pass your render window to `glacier::DesignerWindow`. Call `open()` once,
then `update(renderer, theme)` between frames until it returns false.
`requestClose()` checks for unsaved changes. In Debug builds with
`GLACIER_DEV_LAYOUTS` enabled, `LayoutDefinition::toJson()` reconstructs a
form from its compiled definition. Connection arguments use their compiled
string values. The export destination belongs to the original layout file.

Use a `Grid` to line up labels and fields. Children fill each row from left
to right. Only grids take `columns`, which defaults to one.

```json
{
  "type": "Grid",
  "columns": 2,
  "children": [
    "Project", {"type": "LineEdit", "id": "name"},
    "Owner", {"type": "LineEdit", "id": "owner"}
  ]
}
```

### Compiling forms

Run `glacier_compile_project(my_app ROOTS src layouts)` after creating your
CMake target. It finds `*.ui.json`, `*.widget.json` and all JSON files under
directories named `layouts`. Give each file a unique base name. To build a
single form instead, use
`glacier_compile_layout(my_app layouts/Workspace.json Workspace)`.

Include `"Workspace.hpp"` and call
`form.load(glacier::generated::Workspace, diagnostics)`. This builds the
same widgets without parsing JSON at runtime. Keep editing the JSON file.
CMake regenerates the header when it changes.

The editor’s **Export C++** and **Export C** buttons write a header and a
matching source file. Choose a `.hpp` or `.h` path and compile the resulting
`.cpp` or `.c` with your application.

The layout remembers the header as a project-relative path, for example
`"sourceHeader": "src/forms/Mixer.hpp"`. The editor looks for the Git root,
then the outermost CMake project, then the layout’s own directory. Exports
outside the project stay unlinked. Save any pending layout edits to keep the
link. **Update sources** appears when both generated files are present. It
regenerates both files with their existing symbol. For older layouts, the
editor also recognizes a single matching pair beside the JSON file.

You can also run `guic` directly.

```sh
./build/guic --pair examples/layouts/Workspace.json Workspace.hpp Workspace
./build/guic --pair examples/layouts/Workspace.json WorkspaceC.h WorkspaceC
```

Omit `--pair` for a standalone header. The C export provides a
`GlacierLayoutDefinition` with flat node and connection arrays. Each node
stores its parent index. The C++ export works directly with `JsonLayout`.

### Reusing widgets

Save an ordinary form as [Badge.widget.json](tests/fixtures/Badge.widget.json)
and open the editor with `--widget Badge.widget.json` to add **Badge** to
the palette. In your app, register it before loading the containing form.

```cpp
glacier::JsonLayout form;
glacier::DiagnosticBag diagnostics;
const bool loaded = form.registerLayout("Badge", badgeJson, diagnostics) &&
                    form.load(R"([{"type":"Badge","id":"award","text":"Gold"}])", diagnostics);
```

Pass `glacier::generated::Badge` in place of the JSON string for a compiled
widget. The child named `control` receives the instance’s text, value and
checked state and forwards its signals. Use `form.widget("award.caption")`
to reach another child of that instance.

For a native C++ widget, call
`form.factory().registerType<demo::CustomLabel>("CustomLabel")`. To let
`glacier_compile_project` collect registrations, put
`// glacier:widget demo::CustomLabel` in the [class header](tests/fixtures/CustomLabel.hpp).
Include `"GlacierWidgets.hpp"` and call
`glacier::generated::registerWidgets(form.factory())` once per form.

## File dialog filters

Each entry in `glacier::FileDialog::Options::filters` accepts
`Description;patterns`. Separate extensions with spaces, commas or
semicolons. Use `*` to show all files.

```cpp
glacier::FileDialog::Options options;
options.filters = {"Images;*.png *.svg", "Layouts;*.json", "All files;*"};
```
