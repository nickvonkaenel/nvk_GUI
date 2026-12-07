#include <metal_stdlib>

using namespace metal;

struct Uniforms {
  float4x4 projectionMatrix;
};

struct VertexIn {
  float2 position  [[attribute(0)]];
  float2 texCoords [[attribute(1)]];
  uchar4 color     [[attribute(2)]];
};

struct VertexOut {
  float4 position [[position]];
  float2 texCoords;
  float4 color;
};

vertex VertexOut vertex_main(VertexIn in [[stage_in]],
  constant Uniforms &uniforms [[buffer(1)]])
{
  return {
    .position  = uniforms.projectionMatrix * float4(in.position, 0, 1),
    .texCoords = in.texCoords,
    .color     = float4(in.color) / float4(255.0),
  };
}

// Interleaved gradient noise (Jimenez 2014): a fixed screen-space pattern in
// [0, 1) with blue-noise-like spacing, so the dither reads as fine grain.
static float dither_noise(float2 pixel)
{
  return fract(52.9829189 * fract(dot(pixel, float2(0.06711056, 0.00583715))));
}

fragment half4 fragment_main(VertexOut in [[stage_in]],
  texture2d<half, access::sample> texture [[texture(0)]])
{
  // sampler parameters are documented at page 39
  // "Table 2.7. Sampler state enumeration values"
  // https://developer.apple.com/metal/Metal-Shading-Language-Specification.pdf
  constexpr sampler linearSampler {address::repeat, filter::linear};
  const half4 texColor = texture.sample(linearSampler, in.texCoords);
  // Dither in float before the 8-bit framebuffer quantizes the blend, divided
  // by alpha because blending multiplies the colour by it. A translucent draw
  // gets a full level of spread, which leaves no band anywhere; an opaque one
  // only 0.8, so a flat colour already on a level rounds back to it even where
  // a driver rounds loosely.
  float4 color = in.color * float4(texColor);
  const bool translucent = color.a < 0.99;
  const float noise = dither_noise(in.position.xy);
  const float scale = (translucent ? 1.0 : 0.8) / 255.0 / max(color.a, 1.0 / 255.0);
  // The framebuffer clamps colour to [0, 1] before blending, which would cut
  // the dither of a translucent channel near black or white (a shadow, a
  // dimming layer) in half. Such a channel's window slides away from the bound
  // as it nears it, continuously so the gradient keeps its order, and keeps the
  // whole spread. The cost, since the shader cannot see what is under it: at
  // the bound itself (a translucent pure black or white) the window is
  // one-sided, so over any background the blend averages half a level lighter
  // for black (darker for white) and shows single-level grain even where the
  // exact blend lands on a level (a 50% black over level 100 alternates 50 and
  // 51). No zero-mean dither exists there: it would need a colour beyond the
  // bound. The half-level shift is too small to see, and the step it makes at
  // the opaque switch along a pure white or black antialiased edge is too.
  float3 center = float3(0.5);
  if (translucent) {
    const float3 low = min(color.rgb / scale, float3(0.5));
    const float3 high = min((float3(1.0) - color.rgb) / scale, float3(0.5));
    center = select(float3(1.0) - high, low, low < 0.5);
  }
  color.rgb += (noise - center) * scale;
  return half4(color);
}
