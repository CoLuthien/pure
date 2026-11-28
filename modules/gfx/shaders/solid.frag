#version 450

layout(set = 0, binding = 0) uniform sampler2D atlas;   // glyph coverage (R8)

layout(location = 0)      in vec4  v_color;
layout(location = 1)      in vec2  v_pos;
layout(location = 2) flat in vec4  v_rect;
layout(location = 3) flat in vec2  v_params;
layout(location = 4)      in vec2  v_uv;
layout(location = 5) flat in float v_kind;

layout(location = 0) out vec4 out_color;

float sd_round_rect(vec2 p, vec2 half_size, float r)
{
   vec2 q = abs(p) - half_size + r;
   return length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - r;
}

void main()
{
   if (v_kind > 0.5)   // glyph
   {
      out_color = v_color * texture(atlas, v_uv).r;
      return;
   }

   vec2  center = (v_rect.xy + v_rect.zw) * 0.5;
   vec2  half_size = (v_rect.zw - v_rect.xy) * 0.5;
   float radius = v_params.x;
   float line_width = v_params.y;

   float d = sd_round_rect(v_pos - center, half_size, radius);
   if (line_width > 0.0)
      d = abs(d + line_width * 0.5) - line_width * 0.5;

   float coverage = clamp(0.5 - d, 0.0, 1.0);
   out_color = v_color * coverage;
}
