/* yuyv.cl - OpenCL C kernel: one work-item converts one YUYV group (two pixels). */
static uint pixel(int y, int u, int v)
{
	int c = 298 * (y - 16) + 128, d = u - 128, e = v - 128;
	int4 rgba = (int4)((c + 409 * e) >> 8, (c - 100 * d - 208 * e) >> 8, (c + 516 * d) >> 8, 255);

	return as_uint(convert_uchar4_sat(rgba));	/* _sat clamps to 0..255 */
}

kernel void yuyv_to_rgba(global const uchar4 *in, global uint2 *out)
{
	size_t i = get_global_id(0);
	int4 p = convert_int4(in[i]);			/* Y0 U Y1 V */

	out[i] = (uint2)(pixel(p.x, p.y, p.w), pixel(p.z, p.y, p.w));
}
