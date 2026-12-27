Texture2D image : register(t0);
SamplerState state : register(s0);

float4 main(float2 uv : TEXCOORD0) : SV_Target {
  return image.Sample(state, uv);
}
