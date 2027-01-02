# Device layouts

Load the shared controls once. When the host changes its device profile, pass
the selected placement to `reflow`. Use the window's display metrics or override its profile when a
user chooses a different arrangement. SDL reports the device on Android and
iOS. Desktop providers default to Desktop regardless of DPI.

```cpp
using Device = glacier::LayoutDevice;
const glacier::DeviceLayouts<std::string_view> layouts{
    .fallback = R"({"type":"VBox","children":[{"id":"query","type":"LineEdit"},{"id":"search","type":"PushButton","text":"Search"}]})",
    .tablet = R"({"type":"HBox","spacing":12,"children":[{"id":"query","stretch":1},{"id":"search"}]})",
};

glacier::JsonLayout form;
glacier::DiagnosticBag diagnostics;
if (form.load(layouts.fallback, diagnostics)) {
  const Device device = window.displayMetrics().device;
  if (!form.reflow(layouts.forDevice(device), diagnostics)) {
    return;
  }
}
```

A missing variant selects the fallback. Here both Desktop and Phone return to
a vertical layout. Use `DeviceLayouts<glacier::LayoutDefinition>` for generated
forms. Keep the backing text alive when using string views.

Each container lists every direct child by ID once. Change the order, box
direction, grid columns, canvas offsets, spacing, padding or stretch. A child
ID alone keeps that entire view together. To rearrange its contents too,
supply its nested layout and children. Widgets stay in their original parent
and keep their values, focus, callbacks and connections. A missing or repeated
ID fails before any placements change. Use `load` for a different set of
controls or bindings.

Use the same profile to select logical sizes without replacing the theme.
For example, an application can set a button height with
`glacier::DeviceVariants<float> height{.fallback = 28, .tablet = 48, .phone = 52};`
and read `height.forDevice(window.displayMetrics().device)`. The renderer
applies display scaling separately.

## Platform files and rotation

Store common controls and their bindings in `Search.ui.json`. If the platform
needs a different form, provide `Search.android.ui.json`. Pass a platform name
such as `android`, `ios` or `windows` to the loader. Use an empty name for the
shared form. The factory's text directory is the root for disk files.
Embedded forms use a resource path such as `:/forms/Search.ui.json`.

```cpp
const glacier::DeviceVariants<glacier::LayoutMetrics> sizes{
    .fallback = {},
    .tablet = glacier::LayoutMetrics{.buttonHeight = 48, .spacing = 8},
    .phone = glacier::LayoutMetrics{.buttonHeight = 48, .spacing = 6},
};
const auto& metrics = sizes.forDevice(window.displayMetrics().device);
if (!form.loadFile("Search.ui.json", "android", diagnostics, metrics)) {
  return;
}
```

Explicit button heights, spacing and padding take precedence over device
defaults. Keep colors and typography in the shared theme.

When the form is wider than it is tall, the loader prefers
`Search.android.horizontal.ui.json` and falls back to
`Search.horizontal.ui.json`. A taller form uses the corresponding
`.vertical.ui.json` files. With no matching placement, the selected form
supplies its original arrangement. Orientation files describe placements
using the same child IDs as the selected form. For example, the horizontal
placement for the two controls above could be

```json
{
  "type": "HBox",
  "children": [
    { "id": "query", "stretch": 1 },
    { "id": "search" }
  ]
}
```

Both arrangements are validated at load time. Resizing keeps the same live
widgets and performs no file reads. Use `form.orientation()` for the pane or
`window.displayMetrics().orientation()` for the window. Both return
`glacier::ViewportOrientation::Landscape` or `Portrait`. Square panes retain
their last orientation. Square windows report landscape.

For compiled layouts pass the generated form, `glacier::OrientationLayouts`,
diagnostics and the same metrics to `loadAdaptive`.

## Preview a different device

Use one `glacier::DevicePreview` for each independent test window. Supply
logical dimensions and the ratio of framebuffer pixels to logical units.

```cpp
glacier::DevicePreview preview;
if (preview.setProfile({.device = glacier::LayoutDevice::Phone, .platform = "android",
                        .width = 360, .height = 800, .density = 3.F}) &&
    preview.load(form, "Search.ui.json", diagnostics, sizes)) {
  preview.rotate(form);
}
```

The phone above has a 1080 × 2400 backing surface. A landscape tablet can
use 1280 × 800 at 2×. Read the requested pixel dimensions and density from
`preview.displayMetrics()` when configuring a test renderer. The profile
controls layout selection and size without changing the host swapchain,
desktop settings or input devices. Rotation preserves the live controls.
Calling `load` creates a new form. To return to the host profile, call
`preview.followWindow(window.displayMetrics(), "linux")` with the host
platform name before loading.
