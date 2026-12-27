vec4 effect(vec4 color, vec2 uv) {
  return sampleAt(uv).bgra * params.w + color * (1.0 - params.w);
}
