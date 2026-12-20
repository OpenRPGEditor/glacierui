# Testing widget interactions

Run `ctest --test-dir build --output-on-failure` after building with `GLACIER_BUILD_TESTS=ON`.
The interaction tests drive controls through their normal event handlers and check state changes, including actions that should have no effect.

## Native input

Run `build/glacier_interaction_tests --native` from an SDL3 build. The window waits up to 15 seconds for this sequence. The pink square marks the client origin for automation. Coordinates are in logical pixels.

1. Click the line edit at (64, 36), type `abc`, press Tab and then Space to check Save.
2. Drag the slider from (45, 142) to (280, 142) with the left button held.
3. Move over the spin box at (60, 192) and scroll up one notch.
4. Click Disabled at (64, 244), then Apply at (64, 296).

The program prints the resulting state and fails unless the name is `abc`, Save is checked, zoom exceeds 80, count is 1 and only Apply fired once.
Set `SDL_VIDEO_DRIVER=x11` or `SDL_VIDEO_DRIVER=wayland` to exercise a particular window system.

## Coverage by control

| Controls | Where to look |
| --- | --- |
| LineEdit, CheckBox, Slider, SpinBox, PushButton, JsonLayout | Native sequence and deterministic replay in test_interactions.cpp |
| DoubleSpinBox, Wizard | Fractional scrolling, bounds, wrapping, page routing and leaving the page in test_interactions.cpp. Navigation and validation in test_wizard.cpp |
| RadioButton, ComboBox, ListWidget | Tab order, exclusive choices, popup cancellation and selection in test_interactions.cpp |
| Dial, ScrollBar, ScrollArea | Drag cancellation, arrow direction, auto-hide and wheel targeting in test_interactions.cpp |
| TableView, TreeView | Disabled rows, lost button releases, keyboard expansion and selection in test_interactions.cpp |
| Menu, MenuBar, ToolBar | Action activation and disabled input in test_interactions.cpp. ToolBarManager in test_core.cpp |
| ScriptEditor | Editing, selection and multibyte deletion in test_core.cpp |
| TabWidget, Splitter | Dedicated test_tabs.cpp and test_splitter.cpp |
| LayoutEditor, LayoutPalette, LayoutProperties | test_layout_editor.cpp and test_layout_properties.cpp |
| Dialog, Window, DockWidget | test_core.cpp covers model and manager operations. Floating and compositor gestures require separate native testing |
| FileDialog | test_file_dialog.cpp covers the fallback. System pickers require platform checks |
| Widget, GroupBox, Label, ProgressBar, StatusBar, Spring | Base, container or display controls. Check layout and rendering separately from direct activation |
