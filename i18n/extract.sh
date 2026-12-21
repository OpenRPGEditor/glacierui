#!/bin/sh
set -eu
cd "$(dirname "$0")/.."

# Only strings actually used by the framework and the shared action vocabulary
# belong in the catalog every application receives.
extract() {
  output=$1
  shift
  xgettext --language=C++ --from-code=UTF-8 --keyword= --keyword=tr --keyword=trKey \
    --keyword=layoutMessage:2 --flag=layoutMessage:2:c++-format --keyword=trFormat --flag=trFormat:1:c++-format \
    --add-comments=TRANSLATORS --package-name=GlacierUI --copyright-holder="GlacierUI contributors" \
    --add-location=file --output="$output" "$@"
}
sources() {
  find "$@" -type f \( -name '*.cpp' -o -name '*.hpp' -o -name '*.mm' \) -print | LC_ALL=C sort
}
layout() {
  printf '#line 1 "%s"\n' "$1"
  jq -r '.. | objects | select(.translatable == true) | (.text, .placeholder) | strings | "tr(" + @json + ");"'
}
update() {
  template=$1
  for po in "$(dirname "$template")"/po/*.po; do
    [ -f "$po" ] || continue
    msgmerge --quiet --no-fuzzy-matching "$po" "$template" -o "$po.merge"
    msgattrib --no-obsolete "$po.merge" -o "$po"
    rm -f "$po.merge"
  done
}

core=i18n/glacier.pot
designer=tools/LayoutEditor/i18n/designer.pot
examples=examples/i18n/examples.pot
sources include/glacier src | grep -Ev '/(LayoutEditor|LayoutProperties|DesignerWindow)\.(cpp|hpp)$' |
  extract "$core" --files-from=-
{ printf '#line 1 "i18n/common.json"\n'; jq -r '.[] | "tr(" + @json + ");"' i18n/common.json; } |
  extract "$core" --join-existing -
{
  sources tools/LayoutEditor
  sources include/glacier src | grep -E '/(LayoutEditor|LayoutProperties|DesignerWindow)\.(cpp|hpp)$'
} | extract "$designer" --exclude-file="$core" --files-from=-
sed -n '/^constexpr auto Example = R"(/,/^])";/ { s/^constexpr auto Example = R"(//; s/^])";/]/; p; }' tools/LayoutEditor/main.cpp |
  layout tools/LayoutEditor/main.cpp |
  extract "$designer" --exclude-file="$core" --join-existing -
sources examples | extract "$examples" --exclude-file="$core" --files-from=-
for file in examples/layouts/*.json; do
  layout "$file" < "$file"
done | extract "$examples" --join-existing --exclude-file="$core" -

update "$core"
update "$designer"
update "$examples"
