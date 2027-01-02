#include "ShaderCache.hpp"
#include "ShaderCompiler.hpp"
#import <Metal/Metal.h>
#include <algorithm>
#include <cstdint>
#include <format>
#include <list>
#include <memory>
#include <mutex>
#include <utility>

namespace glacier::render {
namespace {
using Function = std::pair<std::uint64_t, std::shared_ptr<void>>;
struct FunctionCache {
  static constexpr std::size_t skCapacity = 64;
  std::list<Function> entries;
  std::mutex mutex;
};

FunctionCache &functionCache() {
  static FunctionCache cache;
  return cache;
}
} // namespace

std::shared_ptr<void> ShaderCache::loadFunction() const {
  auto &cache = functionCache();
  std::lock_guard lock(cache.mutex);
  auto &functions = cache.entries;
  const auto entry = std::ranges::find(functions, m_key, &Function::first);
  if (entry == functions.end()) {
    return {};
  }

  functions.splice(functions.begin(), functions, entry);
  return entry->second;
}

void ShaderCache::storeFunction(std::shared_ptr<void> function) const {
  auto &cache = functionCache();
  std::lock_guard lock(cache.mutex);
  auto &functions = cache.entries;
  const auto entry = std::ranges::find(functions, m_key, &Function::first);
  if (entry != functions.end()) {
    functions.erase(entry);
  }

  functions.emplace_front(m_key, std::move(function));
  if (functions.size() > FunctionCache::skCapacity) {
    functions.pop_back();
  }
}

ShaderBinary compileMetal(const ShaderSource &shader) {
  @autoreleasepool {
    ShaderBinary result;
    id<MTLDevice> device = MTLCreateSystemDefaultDevice();
    if (!device) {
      result.error = "No Metal device available";
      return result;
    }

    const auto identity = std::format("v1/{}/{}/{}/{}/{}", device.registryID, int(shader.stage), shader.entryPoint.size(), shader.entryPoint, shader.code);
    ShaderCache cache("metal", identity);
    if (auto cached = cache.loadFunction()) {
      result.metalFunction = std::move(cached);
      result.cached = true;
      result.format = ShaderFormat::MetalFunction;
      return result;
    }

    NSError *error = nil;
    NSString *text = [NSString stringWithUTF8String:shader.code.c_str()];
    NSString *name = [NSString stringWithUTF8String:shader.entryPoint.c_str()];
    if (!text || !name) {
      result.error = "Invalid UTF-8 in Metal shader";
      return result;
    }

    id<MTLLibrary> library = [device newLibraryWithSource:text options:nil error:&error];
    if (!library) {
      result.error = error ? error.localizedDescription.UTF8String : "Metal compilation failed";
      return result;
    }

    id<MTLFunction> function = [library newFunctionWithName:name];
    const auto type = shader.stage == ShaderStage::Vertex ? MTLFunctionTypeVertex : shader.stage == ShaderStage::Fragment ? MTLFunctionTypeFragment : MTLFunctionTypeKernel;
    if (!function || function.functionType != type) {
      result.error = "Metal entry point does not match shader stage";
      return result;
    }

    result.metalFunction = std::shared_ptr<void>((__bridge_retained void *)function, [](void *ptr) { CFRelease(ptr); });
    cache.storeFunction(result.metalFunction);
    result.format = ShaderFormat::MetalFunction;
    return result;
  }
}
} // namespace glacier::render
