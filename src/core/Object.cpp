#include "glacier/core/Object.hpp"

#include <algorithm>
#include <atomic>

namespace glacier {

namespace {
std::atomic<std::uint64_t> g_nextObjectId{1};
} // namespace

Object::Object(Object* parent, std::string name)
: m_id(g_nextObjectId.fetch_add(1, std::memory_order_relaxed))
, m_name(std::move(name))
, m_parent(parent) {}

Object::~Object() {
  destroyed.emit(this);
  // Destroy children in reverse insertion order for predictable teardown.
  while (!m_children.empty()) {
    m_children.pop_back();
  }
}

Object* Object::adoptChild(std::unique_ptr<Object> child) {
  if (!child) {
    return nullptr;
  }

  child->m_parent = this;
  Object* raw = child.get();
  m_children.push_back(std::move(child));
  return raw;
}

std::unique_ptr<Object> Object::takeChild(Object* child) {
  const auto it = std::find_if(m_children.begin(), m_children.end(), [child](const std::unique_ptr<Object>& ptr) {
    return ptr.get() == child;
  });

  if (it == m_children.end()) {
    return nullptr;
  }

  std::unique_ptr<Object> result = std::move(*it);
  result->m_parent = nullptr;
  m_children.erase(it);
  return result;
}

Object* Object::findChild(std::string_view name, bool recursive) const {
  for (const auto& child : m_children) {
    if (child->objectName() == name) {
      return child.get();
    }

    if (recursive) {
      if (Object* found = child->findChild(name, true)) {
        return found;
      }
    }
  }

  return nullptr;
}

} // namespace glacier
