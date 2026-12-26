# Third-Party Notices and Credits

GlacierUI uses Dear ImGui as a design reference for the widget gallery,
checkmark rendering and utility API. Credit for those references belongs to
Omar Cornut and all Dear ImGui contributors. GlacierUI compiles and links
its own implementations without Dear ImGui headers or sources.

The string hash uses FNV-1a by Glenn Fowler, Landon Curt Noll and Kiem-Phong Vo.
The color conversions use Alvy Ray Smith's HSV model. Relative luminance and
contrast follow the W3C WCAG definitions.

## imgui-knobs

Credit for the knob designs goes to Simon Altschuler and the contributors
to [imgui-knobs](https://github.com/altschuler/imgui-knobs). GlacierUI draws
the dials and handles their input with its own implementation.

Copyright (c) 2022 Simon Altschuler. [MIT license](https://github.com/altschuler/imgui-knobs/blob/main/LICENSE).

## Dear ImGui

- **Author:** Omar Cornut and every direct or indirect contributor to the GitHub repository
- **Repository:** https://github.com/ocornut/imgui
- **License Page:** https://www.dearimgui.com/licenses/
- **License Text:** https://github.com/ocornut/imgui/blob/master/LICENSE.txt

```text
The MIT License (MIT)

Copyright (c) 2014-2026 Omar Cornut

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

## Design Inspiration (No Code Included)

- **Qt Framework (The Qt Company):** GlacierUI's object ownership tree, signal/slot
  ergonomics, and layout/widget hierarchy (`Object`, `Widget`, `BoxLayout`, `GridLayout`,
  `PushButton`, `LineEdit`, `TabWidget`, etc.) are inspired by Qt's public API design.
  No Qt source code or binaries are included or linked.

## Noto Sans, Noto Sans Arabic and Noto Sans Sinhala

The Noto Project Authors, copyright 2022. GlacierUI bundles Noto Sans Regular,
Medium, Bold, Italic and Bold Italic from the [Latin, Greek and Cyrillic project](https://github.com/notofonts/latin-greek-cyrillic)
along with [Noto Sans Arabic Regular](https://github.com/notofonts/arabic)
and [Noto Sans Sinhala Regular](https://github.com/notofonts/sinhala).
All bundled fonts use the [SIL Open Font License 1.1](assets/fonts/OFL.txt).

Text rendering uses [FreeType](https://freetype.org/), [HarfBuzz](https://harfbuzz.github.io/)
and [FriBidi](https://github.com/fribidi/fribidi). The curve primitives use the
work of Pierre Bézier, Paul de Casteljau and Charles Hermite.

The diff expansion glyph adapts [arrows-up-down](https://github.com/FortAwesome/Font-Awesome/blob/6.7.2/svgs/solid/arrows-up-down.svg)
from Font Awesome Free 6.7.2, copyright 2024 Fonticons, Inc., under
[CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). GlacierUI draws
the centerlines with the current theme and omits one arrowhead at file edges.
