#version 450

layout(set = 0, binding = 0) uniform sampler2D atlas;   // glyph coverage (R8)

layout(location = 0)      in vec4  v_color;
layout(location = 1)      in vec2  v_pos;
layout(location = 2) flat in vec4  v_rect;
layout(location = 3) flat in vec2  v_params;
layout(location = 4)      in vec2  v_uv;
layout(location = 5) flat in float v_kind;

layout(location = 0) out vec4 out_color;

// Signed distances in physical pixels (< 0 inside).

float sd_round_rect(vec2 p, vec2 half_size, float r)
{
   vec2 q = abs(p) - half_size + r;
   return length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - r;
}

// Approximation (exact for circles), good enough for 1px anti-aliasing.
float sd_ellipse(vec2 p, vec2 r)
{
   r = max(r, vec2(1e-3));
   float k0 = length(p / r);
   float k1 = length(p / (r * r));
   if (k1 < 1e-6) return -min(r.x, r.y);
   return k0 * (k0 - 1.0) / k1;
}

float sd_segment(vec2 p, vec2 a, vec2 b)
{
   vec2  pa = p - a;
   vec2  ba = b - a;
   float h  = clamp(dot(pa, ba) / max(dot(ba, ba), 1e-6), 0.0, 1.0);
   return length(pa - ba * h);
}

void main()
{
   int kind = int(v_kind + 0.5);

   if (kind == 1)   // glyph
   {
      out_color = v_color * texture(atlas, v_uv).r;
      return;
   }

   float radius = v_params.x;
   float line_width = v_params.y;
   float d;

   if (kind == 2)   // line: capsule around the segment
   {
      d = sd_segment(v_pos, v_rect.xy, v_rect.zw) - line_width * 0.5;
   }
   else
   {
      vec2 center = (v_rect.xy + v_rect.zw) * 0.5;
      vec2 half_size = (v_rect.zw - v_rect.xy) * 0.5;
      d = kind == 3 ? sd_ellipse(v_pos - center, half_size)
                    : sd_round_rect(v_pos - center, half_size, radius);

      // stroke: a band of line_width just inside the outline
      if (line_width > 0.0)
         d = abs(d + line_width * 0.5) - line_width * 0.5;
   }

   float coverage = clamp(0.5 - d, 0.0, 1.0);
   out_color = v_color * coverage;
}
