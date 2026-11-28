#version 450

// One instance per shape or glyph; 4 vertices as a triangle strip.
//
// Instances are in logical units; everything from here on (SDF, AA) is in
// physical pixels, so edges stay 1px-smooth at any DPI scale.
//
// kind: 0 (round) rect, 1 glyph / mask, 2 line, 3 ellipse, 4 arc, 5 image

layout(push_constant) uniform push_constants
{
   vec2  viewport;   // framebuffer size in physical pixels
   float scale;      // logical -> physical
} pc;

layout(location = 0) in vec4 in_rect;     // left, top, right, bottom (logical)
layout(location = 1) in vec4 in_color;    // premultiplied rgba
layout(location = 2) in vec4 in_params;   // radius, line width (logical; 0 = fill), kind, cap
layout(location = 3) in vec4 in_uv;       // glyph: atlas rect; line: ends; arc: center, angles

layout(location = 0)      out vec4  v_color;
layout(location = 1)      out vec2  v_pos;
layout(location = 2) flat out vec4  v_rect;     // physical: shape bounds, line ends, arc center + angles
layout(location = 3) flat out vec4  v_params;   // physical radius, physical width, cap, -
layout(location = 4)      out vec2  v_uv;
layout(location = 5) flat out float v_kind;

void main()
{
   int  kind = int(in_params.z + 0.5);
   vec4 rect = in_rect * pc.scale;
   vec2 corner = vec2(gl_VertexIndex & 1, (gl_VertexIndex >> 1) & 1);

   // Shapes: grow the quad by 1px so anti-aliased edges are rasterized.
   // Glyphs: the quad is the pixel-aligned bitmap itself.
   // Images: the quad is the destination rect (uv maps onto it exactly).
   float grow = (kind == 1 || kind == 5) ? 0.0 : 1.0;
   vec2 pos = mix(rect.xy - grow, rect.zw + grow, corner);

   v_color = in_color;
   v_pos = pos;
   if (kind == 2)
      v_rect = in_uv * pc.scale;                         // line ends
   else if (kind == 4)
      v_rect = vec4(in_uv.xy * pc.scale, in_uv.zw);      // arc center; angles as is
   else
      v_rect = rect;
   v_params = vec4(in_params.xy * pc.scale, in_params.w, 0.0);
   v_uv = mix(in_uv.xy, in_uv.zw, corner);
   v_kind = in_params.z;

   // Vulkan NDC: (-1,-1) is the top-left, matching pixel coordinates.
   gl_Position = vec4(pos / pc.viewport * 2.0 - 1.0, 0.0, 1.0);
}
