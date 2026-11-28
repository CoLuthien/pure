#version 450

layout(set = 0, binding = 0) uniform sampler2D atlas;   // glyph / path coverage (R8)
layout(set = 1, binding = 0) uniform sampler2D image;   // kind 5: premultiplied RGBA

layout(location = 0)      in vec4  v_color;
layout(location = 1)      in vec2  v_pos;
layout(location = 2) flat in vec4  v_rect;
layout(location = 3) flat in vec4  v_params;   // radius, width, cap (0 butt, 1 round, 2 square)
layout(location = 4)      in vec2  v_uv;
layout(location = 5) flat in float v_kind;

layout(location = 0) out vec4 out_color;

const float PI = 3.14159265359;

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

// Thick segment a-b with the given cap.
float sd_line(vec2 p, vec2 a, vec2 b, float width, float cap)
{
   float hw = width * 0.5;
   vec2  ba = b - a;
   float len = length(ba);
   vec2  dir = len > 1e-4 ? ba / len : vec2(1.0, 0.0);
   vec2  pa = p - a;

   if (cap > 0.5 && cap < 1.5)   // round: capsule
   {
      float h = clamp(dot(pa, dir), 0.0, len);
      return length(pa - dir * h) - hw;
   }
   float ext = cap > 1.5 ? hw : 0.0;   // square: extends past the ends
   float along = dot(pa, dir);
   float across = abs(dot(pa, vec2(-dir.y, dir.x)));
   return max(across - hw, max(-along - ext, along - len - ext));
}

// Arc of radius ra and stroke width, centered on the +y axis with half
// aperture `half_angle` (p already rotated into that frame).
float sd_arc(vec2 p, float ra, float width, float half_angle, float cap)
{
   float hw = width * 0.5;
   float ring = abs(length(p) - ra) - hw;
   if (cap > 1.5) half_angle += hw / max(ra, 1e-3);   // square: extend the ends
   if (half_angle >= PI - 1e-4) return ring;            // full circle

   p.x = abs(p.x);
   vec2 sc = vec2(sin(half_angle), cos(half_angle));    // the end direction
   if (cap > 0.5 && cap < 1.5)                          // round ends
      return (sc.y * p.x > sc.x * p.y) ? length(p - sc * ra) - hw : ring;
   // butt (and extended square): cut by the line through the center and the end
   return max(ring, p.x * sc.y - p.y * sc.x);
}

void main()
{
   int kind = int(v_kind + 0.5);

   if (kind == 1)   // glyph or path mask
   {
      out_color = v_color * texture(atlas, v_uv).r;
      return;
   }

   if (kind == 5)   // image: tinted by v_color (white * opacity, or the fill color)
   {
      vec4 c = texture(image, v_uv) * v_color;
      if (v_params.x > 0.0)   // rounded corners
      {
         vec2 center = (v_rect.xy + v_rect.zw) * 0.5;
         vec2 half_size = (v_rect.zw - v_rect.xy) * 0.5;
         c *= clamp(0.5 - sd_round_rect(v_pos - center, half_size, v_params.x), 0.0, 1.0);
      }
      out_color = c;
      return;
   }

   float radius = v_params.x;
   float line_width = v_params.y;
   float cap = v_params.z;
   float d;

   if (kind == 2)
   {
      d = sd_line(v_pos, v_rect.xy, v_rect.zw, line_width, cap);
   }
   else if (kind == 4)
   {
      // rotate so the arc's middle points to +y (screen y down: angle a is
      // the direction (cos a, sin a))
      vec2  p = v_pos - v_rect.xy;
      float phi = PI * 0.5 - v_rect.z;
      float c = cos(phi), s = sin(phi);
      vec2  q = vec2(p.x * c - p.y * s, p.x * s + p.y * c);
      d = sd_arc(q, radius, line_width, v_rect.w, cap);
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
