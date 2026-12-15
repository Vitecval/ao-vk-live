#version 450
// The interface layer over the frame (interface.cpp): premultiplied by its coverage, blended ONE / INV_SRC_ALPHA.
layout(set = 0, binding = 0) uniform sampler2D layer;
layout(location = 0) out vec4 outColor;

void main()
{
    vec4 colour = texelFetch(layer, ivec2(gl_FragCoord.xy), 0);
    // Zero coverage can still carry additive colour. Only the no-op texels
    // may skip the framebuffer blend.
    if (all(equal(colour, vec4(0.0)))) discard;
    outColor = colour;
}
