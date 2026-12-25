/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */
#version 450

layout(location = 0) out vec2 texCoord;

layout(push_constant) uniform ImageParams
{
    mat4 matrix;
    vec4 color;
    uint index;
    // Sub-region of the texture to sample: (uMin, vMin, uMax, vMax). The default
    // (set by every existing caller) is the full 0..1 quad, so behaviour is
    // unchanged; a nine-/three-slice draw sets a corner or edge sub-rect here so
    // one quad can show just part of the texture without stretching the rest.
    vec4 uvRect;
} params;

void main()
{
    // vertex array for a square as a triangle strip
    const vec2 positions[4] = vec2[4](
        vec2( 0.0,  0.0),
        vec2( 2.0,  0.0),
        vec2( 0.0,  2.0),
        vec2( 2.0,  2.0)
    );
    const vec2 texCoords[4] = vec2[4](
        vec2(0, 0),
        vec2(1, 0),
        vec2(0, 1),
        vec2(1, 1)
    );
    vec4 pos = vec4(positions[gl_VertexIndex], 0.0f, 1.0f);
    gl_Position = params.matrix * pos;
    // Map the unit quad's corner into the requested sub-rectangle.
    texCoord = mix(params.uvRect.xy, params.uvRect.zw, texCoords[gl_VertexIndex]);
}
