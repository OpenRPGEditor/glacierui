#include "glacier/core/Font.hpp"
#include "glacier/core/Application.hpp"
#include "glacier/core/Resource.hpp"

#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_SYNTHESIS_H
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <fribidi.h>
#include <fstream>
#include <hb-ft.h>
#include <unordered_map>

namespace glacier {
namespace {
std::filesystem::path resolvePath(const std::string& path) {
  std::error_code ec;
  if (path.starts_with("assets/fonts/") && !std::filesystem::is_regular_file(path, ec)) {
    return std::filesystem::path(GLACIER_ASSET_ROOT) / path;
  }

  return std::filesystem::path(std::u8string(path.begin(), path.end()));
}

int loadFlags(FontHinting hinting) {
  switch (hinting) {
  case FontHinting::None:
    return FT_LOAD_NO_HINTING;
  case FontHinting::Slight:
    return FT_LOAD_TARGET_LIGHT;
  case FontHinting::Normal:
    return FT_LOAD_FORCE_AUTOHINT;
  case FontHinting::Native:
    return FT_LOAD_NO_AUTOHINT;
  case FontHinting::Full:
    return FT_LOAD_DEFAULT;
  }

  return FT_LOAD_DEFAULT;
}

struct Face {
  std::vector<FT_Byte> storage;
  FT_Face ft = nullptr;
  hb_font_t* hb = nullptr;
  std::uint32_t id = 0;
  int size = 0;
  int flags = -1;

  ~Face() {
    if (hb) {
      hb_font_destroy(hb);
    }

    if (ft) {
      FT_Done_Face(ft);
    }
  }

  [[nodiscard]] bool configure(const FontDescriptor& font, bool twice = false) {
    if (!std::isfinite(font.pointSize) || font.pointSize < 1 || font.pointSize > 256) {
      return false;
    }

    const int size26_6 = static_cast<int>(std::round(font.pointSize * (twice ? 128.f : 64.f)));
    const int mode = loadFlags(font.hinting);
    if (size26_6 == size && mode == flags) {
      return true;
    }

    if (FT_Set_Char_Size(ft, 0, size26_6, 72, 72)) {
      return false;
    }

    flags = mode;
    size = size26_6;
    hb_ft_font_changed(hb);
    hb_ft_font_set_load_flags(hb, flags);
    return true;
  }
};
} // namespace

struct FontManager::Impl {
  DiagnosticBag diagnostics;
  FT_Library library = nullptr;

  void fail(std::string message) {
    // A failed descriptor can be requested by every label on every frame.
    if (diagnostics.lastError() == message) {
      return;
    }

    if (diagnostics.entries().size() >= 64) {
      diagnostics.clear();
    }

    diagnostics.error("{}", message);
  }

  std::vector<std::unique_ptr<Face>> faces;
  std::unordered_map<std::string, ShapedRun> cache;

  struct Measurement {
    std::string text;
    Size size{};
    std::uint64_t revision{};
  };

  Measurement lastLongText;

  std::vector<FontDescriptor> installed;
  size_t indexed = 0;
  std::unordered_map<FT_ULong, size_t> coverage;
  std::unordered_map<size_t, std::unique_ptr<Face>> systemFaces;
  Face* systemFace(FT_ULong codepoint);

  Impl() {
    if (FT_Init_FreeType(&library)) {
      library = nullptr;
      fail("Cannot initialize FreeType");
    }
  }

  ~Impl() {
    systemFaces.clear();
    faces.clear();
    if (library) {
      FT_Done_FreeType(library);
    }
  }
};

FontManager& FontManager::current() {
  if (auto* app = Application::instance()) {
    return app->fontManager();
  }

  static FontManager fallback;
  return fallback;
}

FontManager::FontManager()
: m_impl(std::make_unique<Impl>()) {
  if (!m_impl->library) {
    return;
  }

  const auto add = [this](std::string family, std::string file, FontWeight weight = FontWeight::Regular, bool italic = false) {
    FontDescriptor font{.family = std::move(family), .assetPath = "assets/fonts/" + file + ".ttf", .weight = weight, .italic = italic};
    if (!registerFont(font)) {
      m_impl->diagnostics.warning("Cannot open font asset {}", font.assetPath);
      if (weight == FontWeight::Regular && !italic) {
        registerSystemFont(font.family);
      }
    }
  };

  add("Noto Sans", "NotoSans-Regular");
  add("Noto Sans", "NotoSans-Medium", FontWeight::Medium);
  add("Noto Sans", "NotoSans-Bold", FontWeight::Bold);
  add("Noto Sans", "NotoSans-Italic", FontWeight::Regular, true);
  add("Noto Sans", "NotoSans-BoldItalic", FontWeight::Bold, true);
  add("Noto Sans Arabic", "NotoSansArabic-Regular");
  if (!registerSystemFont("Noto Sans Sinhala")) {
    add("Noto Sans Sinhala", "NotoSansSinhala-Regular");
  }

  for (auto name : {"Noto Sans", "Noto Sans Arabic", "Noto Sans Sinhala"}) {
    if (findFont(name)) {
      m_fallbacks.emplace_back(name);
    }
  }

  m_impl->installed = systemFonts();
  for (const auto& font : m_impl->installed) {
    if (font.italic || !font.regularStyle) {
      continue;
    }

    if ((font.family == "Noto Sans CJK JP" || font.family == "Noto Sans JP" || font.family == "Yu Gothic" || font.family == "Meiryo" || font.family == "Hiragino Sans" || font.family == "Monapo") &&
        registerFont(font)) {
      m_fallbacks.push_back(font.family);
      break;
    }
  }

  if (!findFont(skFlagshipFamily)) {
    for (const auto& font : m_impl->installed) {
      if (font.regularStyle && !font.italic && registerFont(font)) {
        setDefaultFont(font);
        break;
      }
    }

    if (!isValid()) {
      m_impl->fail("No usable default font");
    }
  } else {
    setDefaultFont(m_defaultFont);
  }
}

FontManager::~FontManager() = default;

bool FontManager::isValid() const noexcept {
  return m_impl->library && findFont(m_defaultFont.family);
}

const DiagnosticBag& FontManager::diagnostics() const noexcept {
  return m_impl->diagnostics;
}

static std::unique_ptr<Face> openFace(FT_Library library, const FontDescriptor& font) {
  if (!library || font.family.empty() || font.faceIndex < 0 || !std::isfinite(font.pointSize) || font.pointSize < 1 || font.pointSize > 256) {
    return {};
  }

  auto face = std::make_unique<Face>();
  auto embedded = font.assetPath.starts_with(":/") ? font.assetPath : ":/" + font.assetPath;
  if (Resource::exists(embedded)) {
    auto bytes = Resource::read(embedded);
    if (!bytes || bytes->empty() || bytes->size() > LONG_MAX) {
      return {};
    }

    face->storage = std::move(*bytes);
    if (FT_New_Memory_Face(library, face->storage.data(), static_cast<long>(face->storage.size()), font.faceIndex, &face->ft)) {
      return {};
    }
  } else {
#ifdef _WIN32
    // FreeType's narrow filename interface cannot represent every Windows font path.
    std::ifstream stream(resolvePath(font.assetPath), std::ios::binary | std::ios::ate);
    auto size = stream.tellg();
    if (size <= 0 || size > LONG_MAX) {
      return {};
    }

    face->storage.resize(static_cast<size_t>(size));
    stream.seekg(0);
    if (!stream.read(reinterpret_cast<char*>(face->storage.data()), size) || FT_New_Memory_Face(library, face->storage.data(), static_cast<long>(size), font.faceIndex, &face->ft)) {
      return {};
    }
#else
    if (FT_New_Face(library, resolvePath(font.assetPath).c_str(), font.faceIndex, &face->ft)) {
      return {};
    }
#endif
  }

  if (!FT_IS_SCALABLE(face->ft) || FT_Select_Charmap(face->ft, FT_ENCODING_UNICODE)) {
    return {};
  }

  static std::atomic_uint32_t nextId{1};
  face->id = nextId++;
  face->hb = hb_ft_font_create_referenced(face->ft);
  if (!face->hb || face->hb == hb_font_get_empty() || !face->configure(font)) {
    return {};
  }

  return face;
}

Face* FontManager::Impl::systemFace(FT_ULong codepoint) {
  // Index each charmap at most once, in systemFonts() order. Only retain
  // open faces that actually contribute to a shaped run.
  while (!coverage.contains(codepoint) && indexed < installed.size()) {
    const auto index = indexed++;
    auto face = openFace(library, installed[index]);
    if (!face) {
      continue;
    }

    FT_UInt glyph{};
    for (auto cp = FT_Get_First_Char(face->ft, &glyph); glyph; cp = FT_Get_Next_Char(face->ft, cp, &glyph)) {
      coverage.try_emplace(cp, index);
    }

    if (coverage.contains(codepoint)) {
      systemFaces[index] = std::move(face);
    }
  }

  auto found = coverage.find(codepoint);
  if (found == coverage.end()) {
    return nullptr;
  }

  auto& face = systemFaces[found->second];
  if (!face) {
    face = openFace(library, installed[found->second]);
  }

  return face.get();
}

bool FontManager::registerFont(FontDescriptor font) {
  auto face = openFace(m_impl->library, font);
  if (!face) {
    return false;
  }

  ++m_metricsRevision;
  m_impl->cache.clear();
  for (std::size_t i = 0; i < m_fonts.size(); ++i) {
    auto& old = m_fonts[i];
    if (old.family == font.family && old.weight == font.weight && old.italic == font.italic) {
      if (old.family == m_defaultFont.family && old.weight == m_defaultFont.weight && old.italic == m_defaultFont.italic) {
        m_defaultFont.assetPath = font.assetPath;
        m_defaultFont.faceIndex = font.faceIndex;
      }

      old = std::move(font);
      m_impl->faces[i] = std::move(face);
      return true;
    }
  }

  m_fonts.push_back(std::move(font));
  m_impl->faces.push_back(std::move(face));
  return true;
}

bool FontManager::removeFamily(std::string_view family) {
  if (family == m_defaultFont.family || !findFont(family)) {
    return false;
  }

  const std::string name(family);
  for (std::size_t i = m_fonts.size(); i-- > 0;) {
    if (m_fonts[i].family != name) {
      continue;
    }

    m_fonts.erase(m_fonts.begin() + i);
    m_impl->faces.erase(m_impl->faces.begin() + i);
  }

  std::erase(m_fallbacks, name);
  ++m_metricsRevision;
  m_impl->cache.clear();
  return true;
}

const FontDescriptor* FontManager::findFont(std::string_view family, FontWeight weight, bool italic) const noexcept {
  const FontDescriptor* best = nullptr;
  int score = 100;
  for (const auto& face : m_fonts) {
    if (face.family != family) {
      continue;
    }

    const int distance = util::abs(static_cast<int>(weight) - static_cast<int>(face.weight)) + (italic != face.italic ? 10 : 0);
    if (distance < score || (distance == score && face.weight > best->weight)) {
      score = distance;
      best = &face;
    }
  }

  return best;
}

bool FontManager::setDefaultFont(FontDescriptor font) {
  const auto* match = findFont(font.family, font.weight, font.italic);
  if (!match || !std::isfinite(font.pointSize) || font.pointSize < 1 || font.pointSize > 256) {
    return false;
  }

  font.assetPath = match->assetPath;
  font.faceIndex = match->faceIndex;
  font.weight = match->weight;
  font.italic = match->italic;
  if (font == m_defaultFont) {
    return true;
  }

  m_defaultFont = std::move(font);
  ++m_metricsRevision;
  m_impl->cache.clear();
  return true;
}

void FontManager::setDefaultHinting(FontHinting hinting) {
  if (m_defaultFont.hinting == hinting) {
    return;
  }

  m_defaultFont.hinting = hinting;
  ++m_metricsRevision;
  m_impl->cache.clear();
}

bool FontManager::defaultFontFileExists() const {
  std::error_code ec;
  return Resource::exists(m_defaultFont.assetPath) || Resource::exists(":/" + m_defaultFont.assetPath) || std::filesystem::is_regular_file(resolvePath(m_defaultFont.assetPath), ec);
}

bool FontManager::setFallbackFamilies(std::vector<std::string> families) {
  for (const auto& name : families) {
    if (!findFont(name)) {
      return false;
    }
  }

  m_fallbacks = std::move(families);
  ++m_metricsRevision;
  m_impl->cache.clear();
  return true;
}

FontMetrics FontManager::metrics(const FontDescriptor& font) const {
  const auto* match = findFont(font.family, font.weight, font.italic);
  if (!match) {
    m_impl->fail(std::format("Unregistered font family: {}", font.family));
    return {};
  }

  auto& face = *m_impl->faces[match - m_fonts.data()];
  if (!face.configure(font)) {
    m_impl->fail(std::format("Unsupported size for {}: {} px", font.family, font.pointSize));
    return {};
  }

  const auto& m = face.ft->size->metrics;
  const float ascent = static_cast<float>(m.ascender) / 64.f;
  const float descent = -static_cast<float>(m.descender) / 64.f;
  return {ascent, descent, util::max(ascent + descent, static_cast<float>(m.height) / 64.f)};
}

ShapedRun FontManager::shape(std::string_view text, const FontDescriptor& font, const ShapingOptions& options) const {
  ShapedRun result;
  if (text.empty()) {
    return result;
  }

  if (text.size() > INT_MAX) {
    m_impl->fail("Text run too long");
    return {};
  }

  const auto fm = metrics(font);
  if (fm.lineHeight <= 0) {
    return {};
  }

  result.ascent = fm.ascent;
  result.height = fm.lineHeight;
  result.script = TextShaper::detectScript(text);
  std::vector<Face*> faces;
  const auto add = [&](std::string_view family) {
    auto* descriptor = findFont(family, font.weight, font.italic);
    if (!descriptor) {
      return;
    }

    auto* face = m_impl->faces[descriptor - m_fonts.data()].get();
    if (std::ranges::find(faces, face) == faces.end()) {
      faces.push_back(face);
    }
  };

  add(font.family);
  for (const auto& name : m_fallbacks) {
    add(name);
  }

  std::vector<hb_feature_t> features;
  for (const auto& feature : options.features) {
    hb_feature_t value{};
    if (!hb_feature_from_string(feature.c_str(), -1, &value)) {
      m_impl->fail(std::format("Invalid OpenType feature: {}", feature));
      return {};
    }

    features.push_back(value);
  }

  std::unique_ptr<hb_buffer_t, decltype(&hb_buffer_destroy)> buffer(hb_buffer_create(), hb_buffer_destroy);
  auto* buf = buffer.get();
  const int length = static_cast<int>(text.size());
  hb_buffer_add_utf8(buf, text.data(), length, 0, length);
  unsigned count = 0;
  const auto* input = hb_buffer_get_glyph_infos(buf, &count);
  if (!input || !count || !hb_buffer_allocation_successful(buf)) {
    m_impl->fail("Cannot initialize text shaping buffer");
    return {};
  }

  std::vector<FriBidiChar> chars(count);
  for (unsigned i = 0; i < count; ++i) {
    chars[i] = input[i].codepoint;
  }

  FriBidiParType base = options.direction == TextDirection::Auto ? FRIBIDI_PAR_ON : options.direction == TextDirection::RightToLeft ? FRIBIDI_PAR_RTL : FRIBIDI_PAR_LTR;
  std::vector<FriBidiStrIndex> visual(count);
  std::vector<FriBidiLevel> levels(count);
  if (!fribidi_log2vis(chars.data(), static_cast<int>(count), &base, nullptr, visual.data(), nullptr, levels.data())) {
    m_impl->fail("Bidi resolution failed");
    return {};
  }

  result.direction = FRIBIDI_IS_RTL(base) ? TextDirection::RightToLeft : TextDirection::LeftToRight;

  struct Span {
    unsigned start;
    unsigned end;
    Face* face;
    hb_script_t script;
    FriBidiLevel level;
    FriBidiStrIndex position;
  };

  std::vector<Span> spans;
  for (unsigned i = 0; i < count; ++i) {
    const auto cp = chars[i];
    auto script = hb_unicode_script(hb_unicode_funcs_get_default(), cp);
    Face* face = faces.front();
    if (!spans.empty() && (script == HB_SCRIPT_INHERITED || cp == 0x200D || cp == 0x200C)) {
      face = spans.back().face;
    } else {
      const auto covers = [cp](Face* candidate) {
        return FT_Get_Char_Index(candidate->ft, cp) != 0;
      };

      if (auto it = std::ranges::find_if(faces, covers); it != faces.end()) {
        face = *it;
      } else if (cp >= 0x20 && cp != 0x7f) {
        if (auto* installed = m_impl->systemFace(cp)) {
          face = installed;
        }
      }
    }

    if (script == HB_SCRIPT_COMMON || script == HB_SCRIPT_INHERITED) {
      script = spans.empty() ? HB_SCRIPT_COMMON : spans.back().script;
    }

    const unsigned end = i + 1 < count ? input[i + 1].cluster : static_cast<unsigned>(length);
    if (spans.empty() || spans.back().face != face || spans.back().level != levels[i] || spans.back().script != script) {
      spans.push_back({input[i].cluster, end, face, script, levels[i], visual[i]});
    } else {
      spans.back().end = end;
    }
  }

  auto level = static_cast<FriBidiLevel>(result.direction == TextDirection::RightToLeft);
  for (const auto& span : spans) {
    if (span.level != level) {
      level = span.level;
      result.embeddings.push_back({.cluster = span.start, .level = static_cast<std::uint8_t>(level)});
    }
  }

  std::ranges::sort(spans, {}, &Span::position);
  for (const auto& span : spans) {
    if (!span.face->configure(font)) {
      m_impl->fail("Cannot configure a fallback font");
      return {};
    }

    hb_buffer_reset(buf);
    hb_buffer_add_utf8(buf, text.data(), length, span.start, static_cast<int>(span.end - span.start));
    hb_buffer_set_direction(buf, (span.level & 1) ? HB_DIRECTION_RTL : HB_DIRECTION_LTR);
    hb_buffer_set_script(buf, span.script);
    hb_buffer_set_language(buf, options.language.empty() ? hb_language_get_default() : hb_language_from_string(options.language.c_str(), -1));
    hb_shape(span.face->hb, buf, features.data(), static_cast<unsigned>(features.size()));
    const auto* info = hb_buffer_get_glyph_infos(buf, &count);
    const auto* pos = hb_buffer_get_glyph_positions(buf, nullptr);
    for (unsigned i = 0; i < count; ++i) {
      const auto& p = pos[i];
      result.glyphs.push_back({info[i].codepoint, info[i].cluster, static_cast<float>(p.x_advance) / 64.f, static_cast<float>(p.y_advance) / 64.f, static_cast<float>(p.x_offset) / 64.f,
                               static_cast<float>(p.y_offset) / 64.f, span.face->id});
      result.totalAdvance += result.glyphs.back().xAdvance;
    }

    result.usedHarfBuzz = true;
  }

  return result;
}

ShapedRun FontManager::shape(std::string_view text) const {
  auto& cache = m_impl->cache;
  if (text.size() > 512) {
    return shape(text, m_defaultFont);
  }

  const std::string key(text);
  if (auto it = cache.find(key); it != cache.end()) {
    return it->second;
  }

  if (cache.size() >= 512) {
    cache.clear();
  }

  return cache.emplace(key, shape(text, m_defaultFont)).first->second;
}

Size FontManager::measureText(std::string_view text) const {
  // Layout can request the same field width repeatedly before the next paint.
  // Retain only its dimensions, without keeping another copy of the glyphs.
  constexpr size_t maxBytes = 1024UZ * 1024;
  const bool remember = text.size() > 512 && text.size() <= maxBytes;
  auto& last = m_impl->lastLongText;
  if (remember && last.revision == metricsRevision() && last.text == text) {
    return last.size;
  }

  const auto run = shape(text);
  const Size size{.width = run.totalAdvance, .height = run.height};
  if (remember) {
    last = {.text = std::string(text), .size = size, .revision = metricsRevision()};
  }

  return size;
}

Size measureDefaultText(std::string_view text) {
  return FontManager::current().measureText(text);
}

GlyphBitmap FontManager::rasterize(const ShapedGlyph& glyph, const FontDescriptor& font) const {
  Face* face = nullptr;
  for (const auto& candidate : m_impl->faces) {
    if (candidate->id == glyph.faceId) {
      face = candidate.get();
    }
  }

  if (!face) {
    for (const auto& [index, candidate] : m_impl->systemFaces) {
      if (candidate && candidate->id == glyph.faceId) {
        face = candidate.get();
      }
    }
  }

  if (face) {
    const bool twice = font.supersample && font.pointSize <= 128.f;
    if (!face->configure(font, twice)) {
      m_impl->fail("Unsupported font size for rasterization");
      return {};
    }

    if (FT_Load_Glyph(face->ft, glyph.glyphId, face->flags | FT_LOAD_NO_BITMAP)) {
      return {};
    }

    if (font.weight == FontWeight::Bold && !(face->ft->style_flags & FT_STYLE_FLAG_BOLD)) {
      FT_GlyphSlot_Embolden(face->ft->glyph);
    }

    if (FT_Render_Glyph(face->ft->glyph, FT_RENDER_MODE_NORMAL)) {
      return {};
    }

    auto* slot = face->ft->glyph;
    const auto& bitmap = slot->bitmap;
    GlyphBitmap result{slot->bitmap_left, slot->bitmap_top, bitmap.width, bitmap.rows, {}};
    if (twice && bitmap.width && bitmap.rows) {
      // Align the filter to the glyph origin, including odd and negative bearings.
      result.left = int(std::floor(slot->bitmap_left * .5f));
      result.top = int(std::ceil(slot->bitmap_top * .5f));
      const unsigned xOffset = slot->bitmap_left - 2 * result.left;
      const unsigned yOffset = 2 * result.top - slot->bitmap_top;
      result.width = (bitmap.width + xOffset + 1) / 2;
      result.height = (bitmap.rows + yOffset + 1) / 2;
      result.coverage.reserve(result.width * result.height);
      for (unsigned y = 0; y < result.height; ++y) {
        for (unsigned x = 0; x < result.width; ++x) {
          unsigned coverage = 0;
          for (unsigned dy = 0; dy < 2; ++dy) {
            const int sy = int(2 * y + dy) - int(yOffset);
            if (sy < 0 || sy >= int(bitmap.rows)) {
              continue;
            }

            const auto* row = bitmap.buffer + std::ptrdiff_t(sy) * bitmap.pitch;
            for (unsigned dx = 0; dx < 2; ++dx) {
              const int sx = int(2 * x + dx) - int(xOffset);
              if (sx >= 0 && sx < int(bitmap.width)) {
                coverage += row[sx];
              }
            }
          }

          result.coverage.push_back(static_cast<std::uint8_t>((coverage + 2) / 4));
        }
      }

      return result;
    }

    for (unsigned y = 0; y < bitmap.rows && bitmap.width; ++y) {
      const auto* row = bitmap.buffer + static_cast<std::ptrdiff_t>(y) * bitmap.pitch;
      result.coverage.insert(result.coverage.end(), row, row + bitmap.width);
    }

    return result;
  }

  return {};
}
} // namespace glacier
