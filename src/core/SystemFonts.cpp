#include "glacier/core/Font.hpp"
#include <algorithm>
#include <filesystem>
#ifdef _WIN32
#include <dwrite.h>
#include <windows.h>
#include <wrl/client.h>
#elif defined(__APPLE__)
#include <CoreText/CoreText.h>
#else
#include <fontconfig/fontconfig.h>
#endif
namespace glacier {
namespace {
void add(std::vector<FontDescriptor>& fonts, std::string family, std::string path, int index, FontWeight weight, bool italic, bool regularStyle) {
  if (!family.empty() && !path.empty() && index >= 0) {
    fonts.push_back({.family = std::move(family), .assetPath = std::move(path), .weight = weight, .italic = italic, .faceIndex = index, .regularStyle = regularStyle});
  }
}
#ifdef _WIN32
std::string utf8(const std::wstring& value) {
  int size = WideCharToMultiByte(CP_UTF8, 0, value.c_str(), -1, nullptr, 0, nullptr, nullptr);
  if (size <= 1) {
    return {};
  }

  std::string text(size, 0);
  WideCharToMultiByte(CP_UTF8, 0, value.c_str(), -1, text.data(), size, nullptr, nullptr);
  text.pop_back();
  return text;
}
#endif
} // namespace

std::vector<FontDescriptor> FontManager::systemFonts() {
  std::vector<FontDescriptor> fonts;
#ifdef _WIN32
  using Microsoft::WRL::ComPtr;
  ComPtr<IDWriteFactory> factory;
  ComPtr<IDWriteFontCollection> collection;
  if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), reinterpret_cast<IUnknown**>(factory.GetAddressOf()))) ||
      FAILED(factory->GetSystemFontCollection(&collection))) {
    return fonts;
  }

  for (UINT32 i = 0; i < collection->GetFontFamilyCount(); i++) {
    ComPtr<IDWriteFontFamily> family;
    ComPtr<IDWriteLocalizedStrings> names;
    if (FAILED(collection->GetFontFamily(i, &family)) || FAILED(family->GetFamilyNames(&names))) {
      continue;
    }

    UINT32 len = 0;
    if (FAILED(names->GetStringLength(0, &len))) {
      continue;
    }

    std::wstring name(len + 1, 0);
    if (FAILED(names->GetString(0, name.data(), len + 1))) {
      continue;
    }

    for (UINT32 j = 0; j < family->GetFontCount(); j++) {
      ComPtr<IDWriteFont> font;
      ComPtr<IDWriteFontFace> face;
      if (FAILED(family->GetFont(j, &font)) || font->GetSimulations() != DWRITE_FONT_SIMULATIONS_NONE || FAILED(font->CreateFontFace(&face))) {
        continue;
      }

      UINT32 count = 1;
      ComPtr<IDWriteFontFile> file;
      ComPtr<IDWriteFontFileLoader> loader;
      ComPtr<IDWriteLocalFontFileLoader> local;
      if (FAILED(face->GetFiles(&count, file.GetAddressOf())) || count != 1 || FAILED(file->GetLoader(&loader)) || FAILED(loader.As(&local))) {
        continue;
      }

      const void* key = nullptr;
      UINT32 bytes = 0;
      if (FAILED(file->GetReferenceKey(&key, &bytes)) || FAILED(local->GetFilePathLengthFromKey(key, bytes, &len))) {
        continue;
      }

      std::wstring path(len + 1, 0);
      if (FAILED(local->GetFilePathFromKey(key, bytes, path.data(), len + 1))) {
        continue;
      }

      auto weight = font->GetWeight();
      add(fonts, utf8(name), utf8(path), face->GetIndex(),
          weight >= 650   ? FontWeight::Bold
          : weight >= 500 ? FontWeight::Medium
                          : FontWeight::Regular,
          font->GetStyle() != DWRITE_FONT_STYLE_NORMAL, weight == DWRITE_FONT_WEIGHT_NORMAL && font->GetStretch() == DWRITE_FONT_STRETCH_NORMAL);
    }
  }
#elif defined(__APPLE__)
  auto list = CTFontManagerCopyAvailableFontURLs();
  if (list) {
    for (CFIndex i = 0; i < CFArrayGetCount(list); ++i) {
      auto url = static_cast<CFURLRef>(CFArrayGetValueAtIndex(list, i));
      UInt8 path[4096];
      if (!CFURLGetFileSystemRepresentation(url, true, path, sizeof(path))) {
        continue;
      }

      auto faces = CTFontManagerCreateFontDescriptorsFromURL(url);
      if (!faces) {
        continue;
      }

      for (CFIndex j = 0; j < CFArrayGetCount(faces); ++j) {
        auto face = CTFontCreateWithFontDescriptor(static_cast<CTFontDescriptorRef>(CFArrayGetValueAtIndex(faces, j)), 12, nullptr);
        if (!face) {
          continue;
        }

        auto family = CTFontCopyFamilyName(face);
        char name[1024];
        auto traits = CTFontGetSymbolicTraits(face);
        if (family && CFStringGetCString(family, name, sizeof(name), kCFStringEncodingUTF8)) {
          add(fonts, name, reinterpret_cast<char*>(path), int(j), traits & kCTFontBoldTrait ? FontWeight::Bold : FontWeight::Regular, traits & kCTFontItalicTrait,
              !(traits & (kCTFontBoldTrait | kCTFontCondensedTrait | kCTFontExpandedTrait)));
        }

        if (family) {
          CFRelease(family);
        }

        CFRelease(face);
      }

      CFRelease(faces);
    }

    CFRelease(list);
  }
#else
  auto pattern = FcPatternCreate();
  auto objects = FcObjectSetBuild(FC_FAMILY, FC_FILE, FC_INDEX, FC_WEIGHT, FC_WIDTH, FC_SLANT, FC_SCALABLE, nullptr);
  auto list = FcFontList(nullptr, pattern, objects);
  if (list) {
    for (int i = 0; i < list->nfont; i++) {
      auto* item = list->fonts[i];
      FcBool scalable = true;
      FcPatternGetBool(item, FC_SCALABLE, 0, &scalable);
      FcChar8* family = nullptr;
      FcChar8* file = nullptr;
      if (!scalable || FcPatternGetString(item, FC_FAMILY, 0, &family) != FcResultMatch || FcPatternGetString(item, FC_FILE, 0, &file) != FcResultMatch) {
        continue;
      }

      int index = 0;
      FcPatternGetInteger(item, FC_INDEX, 0, &index);
      int weight = FC_WEIGHT_REGULAR;
      FcPatternGetInteger(item, FC_WEIGHT, 0, &weight);
      int width = FC_WIDTH_NORMAL;
      FcPatternGetInteger(item, FC_WIDTH, 0, &width);
      int slant = 0;
      FcPatternGetInteger(item, FC_SLANT, 0, &slant);
      add(fonts, reinterpret_cast<char*>(family), reinterpret_cast<char*>(file), index,
          weight >= FC_WEIGHT_BOLD     ? FontWeight::Bold
          : weight >= FC_WEIGHT_MEDIUM ? FontWeight::Medium
                                       : FontWeight::Regular,
          slant != FC_SLANT_ROMAN, weight == FC_WEIGHT_REGULAR && width == FC_WIDTH_NORMAL);
    }

    FcFontSetDestroy(list);
  }

  FcObjectSetDestroy(objects);
  FcPatternDestroy(pattern);
#endif
  std::ranges::sort(fonts, {}, &FontDescriptor::family);
  return fonts;
}

bool FontManager::registerSystemFont(std::string_view family) {
  // The public weight enum groups light and regular faces. Match the native
  // regular weight and normal stretch before accepting a default face.
  for (const auto& font : systemFonts()) {
    if (font.family == family && font.regularStyle && !font.italic && registerFont(font)) {
      return true;
    }
  }

  return false;
}
} // namespace glacier
