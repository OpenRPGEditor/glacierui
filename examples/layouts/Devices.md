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
