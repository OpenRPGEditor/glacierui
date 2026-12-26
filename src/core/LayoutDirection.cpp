#include "glacier/core/LayoutDirection.hpp"
#include "glacier/core/Translation.hpp"

#include <algorithm>
#include <array>
#include <hb.h>
#include <string_view>

namespace glacier {
LayoutDirection localeDirection(std::string_view locale) noexcept {
  using enum LayoutDirection;

  // An explicit script wins over the language default, e.g. az-Arab or
  // ar-Latn. Accept both BCP 47 tags and platform locale names.
  const auto tag = locale.substr(0, locale.find_first_of(".@"));
  const auto split = tag.find_first_of("_-");
  const auto language = tag.substr(0, split);
  if (split != std::string_view::npos) {
    const auto rest = tag.substr(split + 1);
    const auto script = rest.substr(0, rest.find_first_of("_-"));
    if (script.size() == 4) {
      const auto code = hb_script_from_string(script.data(), static_cast<int>(script.size()));
      const auto direction = hb_script_get_horizontal_direction(code);
      if (direction == HB_DIRECTION_RTL || direction == HB_DIRECTION_LTR) {
        return direction == HB_DIRECTION_RTL ? RightToLeft : LeftToRight;
      }
    }
  }

  if (language.size() < 2 || language.size() > 3) {
    return LeftToRight;
  }

  const auto lower = [](char letter) {
    return letter >= 'A' && letter <= 'Z' ? static_cast<char>(letter + ('a' - 'A')) : letter;
  };
  const std::array code{lower(language.front()), lower(language.at(1)), language.size() == 3 ? lower(language.back()) : char{}};

  constexpr auto rtlLanguages = std::to_array<std::string_view>({
      "ar", "arc", "ary", "arz", "azb", "bal", "bgn", "bqi", "ckb", "dv", "fa", "glk", "he", "iw", "ji", "ks", "lrc", "mzn", "nqo", "pnb", "ps", "sd", "sdh", "syr", "ug", "ur", "yi",
  });

  return std::ranges::contains(rtlLanguages, std::string_view(code.data(), language.size())) ? RightToLeft : LeftToRight;
}

LayoutDirection layoutDirection() noexcept {
  return translations().layoutDirection();
}

void setLayoutDirection(LayoutDirection direction) {
  translations().setLayoutDirection(direction);
}
} // namespace glacier
