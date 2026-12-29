/* Copyright (c) 2020 Themaister
 *
 * Permission is hereby granted, free of charge, to any person obtaining
 * a copy of this software and associated documentation files (the
 * "Software"), to deal in the Software without restriction, including
 * without limitation the rights to use, copy, modify, merge, publish,
 * distribute, sublicense, and/or sell copies of the Software, and to
 * permit persons to whom the Software is furnished to do so, subject to
 * the following conditions:
 *
 * The above copyright notice and this permission notice shall be
 * included in all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,
 * EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
 * MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.
 * IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY
 * CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT,
 * TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE
 * SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
 *
 */

#ifndef PERSPECTIVE_H_
#define PERSPECTIVE_H_

ivec2 perspective_get_lut(int w)
{
	int shift = min(14 - findMSB(w), 14);
	int normout = (w << shift) & 0x3fff;
	int wnorm = normout & 0xff;
	ivec2 table = perspective_entry(uint(normout >> 8));
	int rcp = ((table.y * wnorm) >> 10) + table.x;
	return ivec2(rcp, shift);
}

ivec2 no_perspective_divide(ivec3 stw)
{
	return stw.xy;
}

// s16 divided by s1.15.
// Classic approximation of a (x * rcp) >> shift with a LUT to find rcp.
ivec2 perspective_divide(ivec3 stw, inout bool overflow)
{
	int w = stw.z;
	bool w_carry = w <= 0;
	w &= 0x7fff;

	ivec2 table = perspective_get_lut(w);
	int shift = table.y;
	ivec2 prod = stw.xy * table.x;

	int temp_mask = ((1 << 30) - 1) & -((1 << 29) >> shift);
	ivec2 out_of_bounds = prod & temp_mask;

	ivec2 temp;
	if (shift != 14)
		temp = prod = prod >> (13 - shift);
	else
		temp = prod << 1;

	if (any(notEqual(out_of_bounds, ivec2(0))))
	{
		if (out_of_bounds.x != temp_mask && out_of_bounds.x != 0)
		{
			if ((prod.x & (1 << 29)) == 0)
				temp.x = 0x7fff;
			else
				temp.x = -0x8000;
			overflow = true;
		}

		if (out_of_bounds.y != temp_mask && out_of_bounds.y != 0)
		{
			if ((prod.y & (1 << 29)) == 0)
				temp.y = 0x7fff;
			else
				temp.y = -0x8000;
			overflow = true;
		}
	}

	if (w_carry)
	{
		temp = ivec2(0x7fff);
		overflow = true;
	}

	// Perspective divide produces a 17-bit signed coordinate, which is later clamped to 16-bit signed.
	// However, the LOD computation happens in 17 bits ...
	return clamp(temp, ivec2(-0x10000), ivec2(0xffff));
}

#endif