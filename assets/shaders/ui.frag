#version 450
layout(location = 0) in vec2 texcoord;
layout(location = 1) in vec4 tint;
layout(location = 0) out vec4 pixel;
layout(binding = 0, std430) readonly buffer Pixels { uint data[]; };
#if defined(GLACIER_METAL)
// ShaderCross assigns uniforms before storage buffers in Metal's shared index space.
layout(std140, set = 3, binding = 0) uniform Texture { int offset, width, height, linear; vec4 parameters; }
image;
#elif defined(VULKAN)
layout(push_constant) uniform Texture { int offset, width, height, linear; vec4 parameters; }
image;
#else
layout(std140, binding = 1) uniform Texture { int offset, width, height, linear; vec4 parameters; }
image;
#endif
vec4 fetch(ivec2 p) {
  p = clamp(p, ivec2(0), ivec2(image.width, image.height) - 1);
  return unpackUnorm4x8(data[image.offset + p.y * image.width + p.x]);
}

// Premultiply before interpolation so transparent texels cannot tint their neighbors.
vec4 sampleTexel(ivec2 p, bool premultiplied) {
  vec4 color = fetch(p);
  return premultiplied ? vec4(color.rgb * color.a, color.a) : color;
}

vec4 sampleFiltered(vec2 uv, bool premultiplied) {
  vec2 p = clamp(uv, 0.0, 1.0) * vec2(image.width, image.height);
  if (image.linear == 0) {
    return sampleTexel(ivec2(floor(p)), premultiplied);
  }
  p -= 0.5;
  ivec2 a = ivec2(floor(p));
  vec2 b = fract(p);
  vec4 top = mix(sampleTexel(a, premultiplied), sampleTexel(a + ivec2(1, 0), premultiplied), b.x);
  vec4 bottom = mix(sampleTexel(a + ivec2(0, 1), premultiplied), sampleTexel(a + ivec2(1), premultiplied), b.x);
  return mix(top, bottom, b.y);
}

vec4 sampleAt(vec2 uv) {
  return sampleFiltered(uv, false);
}

vec4 samplePremultiplied(vec2 uv) {
  return sampleFiltered(uv, true);
}

vec4 unpremultiply(vec4 color) {
  if (color.a <= 0.0) {
    return vec4(0.0);
  }
  return clamp(vec4(color.rgb / color.a, color.a), 0.0, 1.0);
}

#define params image.parameters
// glacier:effect
vec4 effect(vec4 color, vec2 uv) {
  return color;
}
// glacier:end

void main() {
  if (texcoord.x < 0.0) {
    vec2 encoded = vec2(-texcoord.x - 2.0, texcoord.y);
    ivec2 origin = ivec2(floor(encoded * 0.5));
    vec2 local = clamp(encoded - vec2(origin * 2), vec2(0.0), vec2(0.999999));
    uint layoutBits = packUnorm4x8(tint);
    uint quadrant = uint(local.x >= 0.5) + 2u * uint(local.y >= 0.5);
    uint cell = (layoutBits >> (quadrant * 6u)) & 63u;
    ivec2 patchOffset = ivec2(cell & 7u, cell >> 3u);
    int side = int(layoutBits >> 24u);
    pixel = fetch(origin + patchOffset * side + ivec2(fract(local * 2.0) * float(side)));
    return;
  }
  pixel = effect(sampleAt(texcoord), texcoord) * tint;
}
