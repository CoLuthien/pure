#version 450

// One instance per draw_cmd; 4 vertices as a triangle strip.
//
// Instances are in logical units; everything from here on (SDF, AA) is in
// physical pixels, so edges stay 1px-smooth at any DPI scale.

layout(push_constant) uniform push_constants
{
   vec2  viewport;   // framebuffer size in physical pixels
   float scale;      // logical -> physical
} pc;

layout(location = 0) in vec4 in_rect;     // left, top, right, bottom (logical)
layout(location = 1) in vec4 in_color;    // premultiplied rgba
layout(location = 2) in vec2 in_params;   // corner radius, line width (logical; 0 = fill)

layout(location = 0)      out vec4 v_color;
layout(location = 1)      out vec2 v_pos;
layout(location = 2) flat out vec4 v_rect;
layout(location = 3) flat out vec2 v_params;

void main()
{
   // Expand the quad by 1px so anti-aliased edges are rasterized.
   vec4 rect = in_rect * pc.scale;
   vec2 corner = vec2(gl_VertexIndex & 1, (gl_VertexIndex >> 1) & 1);
   vec2 pos = mix(rect.xy - 1.0, rect.zw + 1.0, corner);

   v_color = in_color;
   v_pos = pos;
   v_rect = rect;
   v_params = in_params * pc.scale;

   // Vulkan NDC: (-1,-1) is the top-left, matching pixel coordinates.
   gl_Position = vec4(pos / pc.viewport * 2.0 - 1.0, 0.0, 1.0);
}
