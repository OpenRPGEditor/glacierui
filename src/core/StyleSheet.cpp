#include "glacier/core/StyleSheet.hpp"

#include "glacier/widgets/core/Widget.hpp"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <optional>

namespace glacier {
namespace {
using View = std::string_view;

std::optional<Color> parseColor(View value) {
  if (value == "transparent") {
    return Color::rgba(0, 0, 0, 0);
  }

  if (value == "white") {
    return Color::fromHex(0xffffff);
  }

  if (value == "black") {
    return Color::fromHex(0);
  }

  if (!value.starts_with('#')) {
    return {};
  }

  value.remove_prefix(1);
  unsigned rgb = 0;
  const auto [ptr, ec] = std::from_chars(value.data(), value.data() + value.size(), rgb, 16);
  if (ec != std::errc{} || ptr != value.data() + value.size()) {
    return {};
  }

  if (value.size() == 3) {
    rgb = ((rgb & 0xf00) << 8 | (rgb & 0xf0) << 4 | (rgb & 0xf)) * 17;
  } else if (value.size() == 8) {
    return Color::fromHex(rgb >> 8, static_cast<float>(rgb & 255) / 255.f);
  } else if (value.size() != 6) {
    return {};
  }

  return Color::fromHex(rgb);
}

std::optional<float> pixels(View text) {
  if (text.ends_with("px")) {
    text.remove_suffix(2);
  }

  float value = 0;
  const auto [ptr, ec] = std::from_chars(text.data(), text.data() + text.size(), value);
  if (ec != std::errc{} || ptr != text.data() + text.size() || !std::isfinite(value) || value < 0) {
    return {};
  }

  return value;
}

using Tokens = std::span<const CssToken>;
using Handler = StyleSheet::Handler;

Handler builtIn(View key, Tokens value) {
  if (key == "border") {
    if (value.size() == 1 && value[0].text == "none") {
      return [](ControlStyle& s) {
        s.borderWidth = 0;
      };
    }

    if (value.size() != 3 || value[1].text != "solid") {
      return {};
    }

    auto width = pixels(value[0].text);
    auto ink = parseColor(value[2].text);
    if (!width || !ink) {
      return {};
    }

    return [w = *width, c = *ink](ControlStyle& s) {
      s.borderWidth = w;
      s.border = c;
    };
  }

  if (value.size() != 1) {
    return {};
  }

  if (key == "border-width" || key == "border-radius") {
    auto length = pixels(value[0].text);
    if (!length) {
      return {};
    }

    auto field = key == "border-width" ? &ControlStyle::borderWidth : &ControlStyle::radius;
    return [field, n = *length](ControlStyle& s) {
      s.*field = n;
    };
  }

  auto ink = parseColor(value[0].text);
  if (!ink) {
    return {};
  }

  auto field = key == "color" ? &ControlStyle::foreground : key == "border-color" ? &ControlStyle::border : key == "background" || key == "background-color" ? &ControlStyle::background : nullptr;
  if (!field) {
    return {};
  }

  return [field, c = *ink](ControlStyle& s) {
    s.*field = c;
  };
}

struct Selector {
  std::string type;
  std::string name;
  StyleState state;
  bool direct = false;

  bool matches(View widget, View id, StyleState s) const {
    const bool button = type == "AbstractButton" && (widget == "PushButton" || widget == "CheckBox" || widget == "RadioButton");
    const bool slider = type == "AbstractSlider" && (widget == "Slider" || widget == "ScrollBar" || widget == "Dial");
    return (type.empty() || type == "Widget" || type == widget || button || slider) && (name.empty() || name == id) && (!state.hovered || s.hovered) && (!state.pressed || s.pressed) &&
           (!state.focused || s.focused) && (!state.disabled || s.disabled) && (!state.checked || s.checked);
  }
};
} // namespace

struct StyleSheet::Rule {
  std::vector<Selector> selectors;
  std::vector<Handler> handlers;
  int specificity = 0;

  bool parseSelector(Tokens tokens) {
    using enum CssKind;
    bool direct = false;
    while (!tokens.empty()) {
      auto& s = selectors.emplace_back();
      s.direct = direct;
      size_t i = 0;
      if (tokens[i].kind == Identifier || tokens[i].kind == Star) {
        if (tokens[i].kind == Identifier) {
          s.type = tokens[i].text;
          ++specificity;
        }

        ++i;
      }

      if (i < tokens.size() && tokens[i].kind == Hash && (!i || !tokens[i].spaced)) {
        s.name = tokens[i++].text.substr(1);
        specificity += 100;
      }

      while (i < tokens.size() && tokens[i].kind == Colon && (!i || !tokens[i].spaced)) {
        if (++i == tokens.size() || tokens[i].kind != Identifier) {
          return false;
        }

        const auto pseudo = tokens[i++].text;
        if (pseudo == "hover") {
          s.state.hovered = true;
        } else if (pseudo == "pressed") {
          s.state.pressed = true;
        } else if (pseudo == "disabled") {
          s.state.disabled = true;
        } else if (pseudo == "focus") {
          s.state.focused = true;
        } else if (pseudo == "checked") {
          s.state.checked = true;
        } else {
          return false;
        }

        specificity += 10;
      }

      if (!i) {
        return false;
      }

      if (i == tokens.size()) {
        return true;
      }

      direct = tokens[i].kind == Child;
      if (direct) {
        ++i;
      } else if (!tokens[i].spaced) {
        return false;
      }

      tokens = tokens.subspan(i);
    }

    return false;
  }

  bool matches(View type, View name, StyleState state, const Widget* widget) const {
    if (selectors.empty()) {
      return true;
    }

    if (!selectors.back().matches(type, name, state)) {
      return false;
    }

    auto ancestors = [&](auto&& self, size_t index, const Widget* child) -> bool {
      if (index == 0) {
        return true;
      }

      if (!child) {
        return false;
      }

      for (auto* parent = child->parentWidget(); parent; parent = parent->parentWidget()) {
        if (selectors[index - 1].matches(parent->styleType(), parent->objectName(), parent->styleState()) && self(self, index - 1, parent)) {
          return true;
        }

        if (selectors[index].direct) {
          break;
        }
      }

      return false;
    };

    return ancestors(ancestors, selectors.size() - 1, widget);
  }
};

void StyleSheet::registerProperty(std::string name, Parser parser) {
  auto properties = m_properties ? std::make_shared<Properties>(*m_properties) : std::make_shared<Properties>();
  if (parser) {
    (*properties)[std::move(name)] = std::move(parser);
  } else {
    properties->erase(name);
  }

  m_properties = properties;
}

bool StyleSheet::parse(View source) {
  using enum CssKind;
  CssLexer lexer(source);
  std::vector<CssToken> tokens;
  bool blocks = false;
  for (;;) {
    auto token = lexer.next();
    if (token.kind == Invalid) {
      return false;
    }

    if (token.kind == End) {
      break;
    }

    blocks |= token.kind == OpenBrace;
    tokens.push_back(token);
  }

  auto rules = std::make_shared<std::vector<Rule>>();
  size_t i = 0;
  auto kind = [&] {
    return i < tokens.size() ? tokens[i].kind : End;
  };

  while (kind() != End) {
    size_t first = rules->size();
    if (blocks) {
      for (;;) {
        size_t start = i;
        while (kind() != End && kind() != OpenBrace && kind() != Comma) {
          ++i;
        }

        if (kind() == End || !rules->emplace_back().parseSelector(Tokens(tokens).subspan(start, i - start))) {
          return false;
        }

        if (tokens[i++].kind == OpenBrace) {
          break;
        }
      }
    } else {
      rules->emplace_back();
    }

    while (kind() != End && kind() != CloseBrace) {
      if (kind() == Semicolon) {
        ++i;
        continue;
      }

      if (kind() != Identifier) {
        return false;
      }

      const std::string key(tokens[i++].text);
      if (kind() != Colon) {
        return false;
      }

      const size_t start = ++i;
      int depth = 0;
      while (kind() != End && kind() != CloseBrace && (depth || kind() != Semicolon)) {
        if (kind() == OpenBrace) {
          return false;
        }

        if (kind() == OpenParen) {
          ++depth;
        }

        if (kind() == CloseParen && --depth < 0) {
          return false;
        }

        ++i;
      }

      if (depth || i == start) {
        return false;
      }

      auto args = Tokens(tokens).subspan(start, i - start);
      auto handler = m_properties && m_properties->contains(key) ? m_properties->at(key)(args) : builtIn(key, args);
      if (!handler) {
        return false;
      }

      for (size_t j = first; j < rules->size(); ++j) {
        (*rules)[j].handlers.push_back(handler);
      }
    }

    if (blocks) {
      if (kind() != CloseBrace) {
        return false;
      }

      ++i;
    } else if (kind() != End) {
      return false;
    }
  }

  std::stable_sort(rules->begin(), rules->end(), [](auto& a, auto& b) {
    return a.specificity < b.specificity;
  });

  m_rules = rules->empty() ? nullptr : rules;
  return true;
}

void StyleSheet::apply(ControlStyle& style, View type, View name, StyleState state, const Widget* widget) const {
  if (!m_rules) {
    return;
  }

  for (const auto& rule : *m_rules) {
    if (rule.matches(type, name, state, widget)) {
      for (const auto& handler : rule.handlers) {
        handler(style);
      }
    }
  }
}
} // namespace glacier
