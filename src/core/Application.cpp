#include "glacier/core/Application.hpp"

namespace glacier {

Application::Application(std::string applicationName, std::string organizationName, std::string applicationVersion)
: Object(nullptr, applicationName)
, m_applicationName(std::move(applicationName))
, m_organizationName(std::move(organizationName))
, m_applicationVersion(std::move(applicationVersion)) {
  if (!s_instance) {
    s_instance = this;
  }
}

Application::~Application() {
  if (s_instance == this) {
    s_instance = nullptr;
  }
}

std::string Application::deviceName() const {
  if (m_applicationName.empty()) {
    return "GlacierUI";
  }
  if (!m_organizationName.empty()) {
    return m_organizationName + " - " + m_applicationName;
  }
  return m_applicationName;
}

} // namespace glacier
