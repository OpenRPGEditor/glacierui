#pragma once

#include "glacier/core/Signal.hpp"

#include <concepts>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace glacier {

class Object {
public:
  explicit Object(Object* parent = nullptr, std::string name = {});
  virtual ~Object();

  Object(const Object&) = delete;
  Object& operator=(const Object&) = delete;

  [[nodiscard]] std::uint64_t objectId() const noexcept {
    return m_id;
  }

  [[nodiscard]] std::string_view objectName() const noexcept {
    return m_name;
  }

  void setObjectName(std::string name) {
    m_name = std::move(name);
  }

  [[nodiscard]] Object* parent() const noexcept {
    return m_parent;
  }

  [[nodiscard]] const std::vector<std::unique_ptr<Object>>& children() const noexcept {
    return m_children;
  }

  template <std::derived_from<Object> T, typename... Args>
  T* emplaceChild(Args&&... args) {
    auto child = std::make_unique<T>(std::forward<Args>(args)...);
    T* raw = child.get();
    adoptChild(std::move(child));
    return raw;
  }

  Object* adoptChild(std::unique_ptr<Object> child);
  std::unique_ptr<Object> takeChild(Object* child);

  [[nodiscard]] Object* findChild(std::string_view name, bool recursive = true) const;

  Signal<Object*> destroyed;

private:
  std::uint64_t m_id = 0;
  std::string m_name;
  Object* m_parent = nullptr;
  std::vector<std::unique_ptr<Object>> m_children;
};

} // namespace glacier
