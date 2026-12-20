#!/bin/sh
set -eu
cd "$(dirname "$0")/.."

command -v jq >/dev/null || { echo "Install jq to extract JSON layout strings." >&2; exit 1; }

find include/glacier src tools examples -type f \( -name '*.cpp' -o -name '*.hpp' \) -print |
  LC_ALL=C sort |
  xgettext --language=C++ --from-code=UTF-8 --keyword= --keyword=tr --keyword=trKey --keyword=layoutMessage:2 --flag=layoutMessage:2:c++-format --keyword=trFormat --flag=trFormat:1:c++-format \
    --add-comments=TRANSLATORS --package-name=GlacierUI --copyright-holder="GlacierUI contributors" \
    --add-location=file --files-from=- --output=i18n/glacier.pot

# Include opt-in JSON captions. Keep editable defaults and widget IDs literal.
emit_layout() {
  printf '#line 1 "%s"\n' "$1"
  jq -r '.. | objects | select(.translatable == true) | (.text, .placeholder) | strings | "tr(" + @json + ");"'
}
{
  for layout in examples/layouts/*.json; do
    emit_layout "$layout" < "$layout"
  done
  sed -n '/^constexpr auto Example = R"(/,/^])";/ { s/^constexpr auto Example = R"(//; s/^])";/]/; p; }' tools/LayoutEditor/main.cpp |
    emit_layout tools/LayoutEditor/main.cpp
} | xgettext --join-existing --language=C++ --from-code=UTF-8 --keyword= --keyword=tr \
    --package-name=GlacierUI --copyright-holder="GlacierUI contributors" --add-location=file --output=i18n/glacier.pot -

for po in i18n/po/*.po; do
  [ -f "$po" ] || continue
  msgmerge --update --backup=none --no-fuzzy-matching "$po" i18n/glacier.pot
done
