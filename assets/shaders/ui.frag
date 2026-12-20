#version 450
layout(location = 0) in vec2 texcoord;
layout(location = 1) in vec4 tint;
layout(location = 0) out vec4 pixel;
layout(binding = 0, std430) readonly buffer Pixels { uint data[]; };
#ifdef VULKAN
layout(push_constant) uniform Texture { int offset, width, height, linear; }
image;
#else
layout(std140, binding = 1) uniform Texture { int offset, width, height, linear; }
image;
#endif
vec4 fetch(ivec2 p) {
  p = clamp(p, ivec2(0), ivec2(image.width, image.height) - 1);
  return unpackUnorm4x8(data[image.offset + p.y * image.width + p.x]);
}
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
  vec2 p = texcoord * vec2(image.width, image.height);
  if (image.linear == 0) {
    pixel = fetch(ivec2(floor(p))) * tint;
    return;
  }
  p -= 0.5;
  ivec2 a = ivec2(floor(p));
  vec2 b = fract(p);
  pixel = tint * mix(mix(fetch(a), fetch(a + ivec2(1, 0)), b.x), mix(fetch(a + ivec2(0, 1)), fetch(a + ivec2(1)), b.x), b.y);
}
