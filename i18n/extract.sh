#!/bin/sh
set -eu
cd "$(dirname "$0")/.."

find include/glacier src tools -type f \( -name '*.cpp' -o -name '*.hpp' \) -print |
  LC_ALL=C sort |
  xgettext --language=C++ --from-code=UTF-8 --keyword= --keyword=tr --keyword=trFormat --flag=trFormat:1:c++-format \
    --add-comments=TRANSLATORS --package-name=GlacierUI --copyright-holder="GlacierUI contributors" \
    --add-location=file --files-from=- --output=i18n/glacier.pot

for po in i18n/po/*.po; do
  [ -f "$po" ] || continue
  msgmerge --update --backup=none --no-fuzzy-matching "$po" i18n/glacier.pot
done
