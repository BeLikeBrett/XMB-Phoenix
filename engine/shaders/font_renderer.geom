/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */
#version 450

layout(points) in;
layout(max_vertices = 4, triangle_strip) out;

layout(binding = 0, std140) uniform UBO
{
	mat4 matrix;
	vec2 textureSize;
	float glow;
} uni;

layout(location = 0) in vec2 inPosition[1];
layout(location = 1) in vec2 inTexCoord[1];
layout(location = 2) in vec2 inSize[1];
layout(location = 3) in vec4 inColor[1];

layout(location = 0) out vec2 outTexCoord;
layout(location = 1) out vec4 outColor;
layout(location = 2) flat out vec4 outRect;

void main()
{
	const vec2 offsets[4] = vec2[4](
		vec2(0, 0),
		vec2(0, 1),
		vec2(1, 0),
		vec2(1, 1)
	);

    // A glow spreads past its letter, so its quad does too.
    vec2 from = -vec2(uni.glow);
    vec2 size = inSize[0] + 2.0*vec2(uni.glow);
    for (int i = 0; i < 4; i++)
    {
        gl_Position = uni.matrix * vec4(inPosition[0] + from + offsets[i] * size, 0.0, 1.0);
        // Normalize UVs using textureSize (passed in lineHeight units)
        outTexCoord = (inTexCoord[0] + from + offsets[i] * size) / uni.textureSize;
        outColor = inColor[0];
        outRect = vec4(inTexCoord[0], inTexCoord[0] + inSize[0]) / uni.textureSize.xyxy;
        EmitVertex();
    }
}
