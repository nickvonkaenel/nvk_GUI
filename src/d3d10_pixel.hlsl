struct PS_INPUT {
  float4 pos : SV_POSITION;
  float4 col : COLOR0;
  float2 uv  : TEXCOORD0;
};

sampler sampler0;
Texture2D texture0;

// Interleaved gradient noise (Jimenez 2014): a fixed screen-space pattern in
// [0, 1) with blue-noise-like spacing, so the dither reads as fine grain.
float dither_noise(float2 pixel)
{
  return frac(52.9829189 * frac(dot(pixel, float2(0.06711056, 0.00583715))));
}

float4 main(PS_INPUT input) : SV_Target
{
  float4 out_col = input.col * texture0.Sample(sampler0, input.uv);
  // Dither before the 8-bit framebuffer quantizes the blend, divided by alpha
  // because blending multiplies the colour by it. A translucent draw gets a
  // full level of spread, which leaves no band anywhere; an opaque one only
  // 0.8, so a flat colour already on a level rounds back to it even where a
  // driver rounds loosely.
  bool translucent = out_col.a < 0.99;
  float noise = dither_noise(input.pos.xy);
  float scale = (translucent ? 1.0 : 0.8) / 255.0 / max(out_col.a, 1.0 / 255.0);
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
  float3 center = 0.5;
  if (translucent) {
    float3 low = min(out_col.rgb / scale, 0.5);
    float3 high = min((1.0 - out_col.rgb) / scale, 0.5);
    center = low < 0.5 ? low : 1.0 - high;
  }
  out_col.rgb += (noise - center) * scale;
  return out_col;
}
