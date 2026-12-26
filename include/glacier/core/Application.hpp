#pragma once

#include "glacier/core/LayoutDirection.hpp"

#include "glacier/core/Font.hpp"
#include "glacier/core/Object.hpp"
#include "glacier/core/Signal.hpp"

#include <initializer_list>
#include <string>
#include <string_view>

namespace glacier {

// Holds application-wide identity metadata (analogous to Qt's QCoreApplication/QApplication)
// so render devices, window titles, and configuration paths reflect the running app.
class Application : public Object {
public:
  // Optional module catalogs load after Glacier's common strings and before
  // application translations. A catalog name such as "designer" adds designer.<locale>.mo.
  explicit Application(std::string applicationName = "GlacierUI", std::string organizationName = {}, std::string applicationVersion = "1.0.0", std::initializer_list<std::string_view> catalogs = {});
  ~Application() override;

  Application(const Application&) = delete;
  Application& operator=(const Application&) = delete;

  [[nodiscard]] static LayoutDirection layoutDirection() noexcept {
    return glacier::layoutDirection();
  }

  static void setLayoutDirection(LayoutDirection direction) {
    glacier::setLayoutDirection(direction);
  }

  // A live UI preference, independent of compiler optimizations.
  [[nodiscard]] static bool developerMode() noexcept {
    return sDeveloperMode;
  }

  static void setDeveloperMode(bool enabled);
  static Signal<bool>& developerModeChanged();

  [[nodiscard]] static Application* instance() noexcept {
    return s_instance;
  }

  [[nodiscard]] std::string_view applicationName() const noexcept {
    return m_applicationName;
  }

  void setApplicationName(std::string name) {
    m_applicationName = std::move(name);
  }

  [[nodiscard]] std::string_view organizationName() const noexcept {
    return m_organizationName;
  }

  void setOrganizationName(std::string name) {
    m_organizationName = std::move(name);
  }

  [[nodiscard]] std::string_view organizationDomain() const noexcept {
    return m_organizationDomain;
  }

  void setOrganizationDomain(std::string domain) {
    m_organizationDomain = std::move(domain);
  }

  [[nodiscard]] std::string_view applicationVersion() const noexcept {
    return m_applicationVersion;
  }

  void setApplicationVersion(std::string version) {
    m_applicationVersion = std::move(version);
  }

  // Returns a device label reflecting the application name (and organization when set).
  [[nodiscard]] const FontDescriptor& mainFont() const noexcept {
    return m_fontManager.defaultFont();
  }

  void setMainFont(FontDescriptor font) {
    m_fontManager.setDefaultFont(std::move(font));
  }

  [[nodiscard]] FontManager& fontManager() noexcept {
    return m_fontManager;
  }

  [[nodiscard]] const FontManager& fontManager() const noexcept {
    return m_fontManager;
  }

  [[nodiscard]] std::string deviceName() const;

private:
  static inline bool sDeveloperMode{};
  static inline Application* s_instance = nullptr;

  std::string m_applicationName;
  std::string m_organizationName;
  std::string m_organizationDomain;
  std::string m_applicationVersion;
  FontManager m_fontManager{};
};

} // namespace glacier
