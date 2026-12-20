#include "ShaderCompiler.hpp"
#import <Metal/Metal.h>

namespace glacier::render {
ShaderBinary compileMetal(const ShaderSource &shader) {
  @autoreleasepool {
    ShaderBinary result;
    id<MTLDevice> device = MTLCreateSystemDefaultDevice();
    if (!device) {
      result.error = "No Metal device available";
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
    result.format = ShaderFormat::MetalFunction;
    return result;
  }
}
} // namespace glacier::render
