/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */
#version 450

layout(binding = 0, std140) uniform UBO
{
	mat4 matrix;
	vec2 textureSize;
	float glow;
} uni;
layout(binding = 1) uniform sampler2D tex;

layout(location = 0) in vec2 inTexCoord;
layout(location = 1) in vec4 inColor;
layout(location = 2) flat in vec4 inRect;

layout(location = 0) out vec4 outColor;

/*
 * How much light a letter throws here: the letter, blurred by the console's own
 * falloff, matched to a selected title on a capture (two bells of 4.5 and 7.3
 * lines of 2160, gone at 26). It adds up to more than one, which is why the
 * light is strong between letters. All of it in one blend: laid down as many
 * faint copies it steps, because each is rounded to the screen's eight bits.
 */
float glow()
{
	const int taps = 144;
	const float a = 4.5/26.0, b = 7.3/26.0;
	float sum = 0.0;
	for (int i = 0; i < taps; i++)
	{
		// Closer together towards the middle, where the light is.
		float u = (float(i) + 0.5)/float(taps);
		float r = pow(u, 0.8), t = float(i)*2.39996323;
		vec2 uv = inTexCoord + uni.glow*r*vec2(cos(t), sin(t))/uni.textureSize;
		if (any(lessThan(uv, inRect.xy)) || any(greaterThan(uv, inRect.zw)))
			continue;       // the next letter over in the atlas
		float k = 0.35*exp(-r*r/(2.0*a*a))/(a*a) + 0.80*exp(-r*r/(2.0*b*b))/(b*b);
		sum += k*pow(u, 0.6)*(1.0 - smoothstep(0.8, 1.0, r))*textureLod(tex, uv, 0.0).a;
	}
	return min(0.8*sum/float(taps), 1.0);
}

void main()
{
	if (uni.glow > 0.0)
	{
		outColor = vec4(inColor.rgb, inColor.a*glow());
		return;
	}
	vec4 c = texture(tex, inTexCoord);
	outColor = inColor*c;
}
