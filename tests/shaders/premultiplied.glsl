vec4 effect(vec4 color, vec2 uv) {
  return unpremultiply(samplePremultiplied(uv));
}
