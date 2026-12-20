# GlacierUI

GlacierUI is a C++23 toolkit for building desktop applications with custom-drawn
widgets, flexible layouts, and dockable panels.

## Example application

[Hello Glacier](examples/minimal.cpp) opens a window with a button that updates
a greeting each time you click it.

```sh
cmake -S . -B build
cmake --build build --target glacier_minimal
./build/glacier_minimal
```

## License

[MIT](LICENSE) · [Third-party notices](THIRD_PARTY_NOTICES.md)
