/* ioctl.c - Node.js has no ioctl() and no mmap(): this N-API module adds both.
 *
 *   cc -O2 -Wall -shared -fPIC -I/usr/include/node -o ioctl.node ioctl.c
 *
 *   ioctl(fd, request, buffer | number) -> result, or throws with code = errno name
 *   writeMapped(fd, offset, length, buffer)      copy a buffer into a mapping
 */
#define _GNU_SOURCE	/* strerrorname_np() */
#include <errno.h>
#include <node_api.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>

static napi_value fail(napi_env env)
{
	napi_throw_error(env, strerrorname_np(errno), strerror(errno));
	return NULL;
}

static napi_value js_ioctl(napi_env env, napi_callback_info info)
{
	napi_value a[3], out;
	size_t argc = 3, len;
	int32_t fd;
	int64_t request, number = 0;
	void *data = NULL;
	bool is_buffer = false;

	napi_get_cb_info(env, info, &argc, a, NULL, NULL);
	if (argc != 3 || napi_get_value_int32(env, a[0], &fd) || napi_get_value_int64(env, a[1], &request)) {
		napi_throw_type_error(env, NULL, "ioctl(fd, request, buffer | number)");
		return NULL;
	}
	napi_is_buffer(env, a[2], &is_buffer);
	if (is_buffer) {
		napi_get_buffer_info(env, a[2], &data, &len);
		/* The kernel would write after a buffer that is too small. */
		if (len < _IOC_SIZE((unsigned int)request)) {
			napi_throw_range_error(env, NULL, "buffer smaller than the request size");
			return NULL;
		}
	} else if (napi_get_value_int64(env, a[2], &number)) {
		napi_throw_type_error(env, NULL, "the third argument must be a Buffer or a number");
		return NULL;
	}
	int r = is_buffer ? ioctl(fd, (unsigned long)request, data)
			  : ioctl(fd, (unsigned long)request, (unsigned long)number);

	if (r < 0)
		return fail(env);
	napi_create_int32(env, r, &out);
	return out;
}

static napi_value js_write_mapped(napi_env env, napi_callback_info info)
{
	napi_value a[4];
	size_t argc = 4, size;
	int32_t fd;
	int64_t offset, length;
	void *data;

	napi_get_cb_info(env, info, &argc, a, NULL, NULL);
	if (argc != 4 || napi_get_value_int32(env, a[0], &fd) || napi_get_value_int64(env, a[1], &offset) ||
	    napi_get_value_int64(env, a[2], &length) || napi_get_buffer_info(env, a[3], &data, &size) ||
	    size > (size_t)length) {
		napi_throw_type_error(env, NULL, "writeMapped(fd, offset, length, buffer)");
		return NULL;
	}
	void *p = mmap(NULL, length, PROT_READ | PROT_WRITE, MAP_SHARED, fd, offset);

	if (p == MAP_FAILED)
		return fail(env);
	memcpy(p, data, size);
	munmap(p, length);
	return NULL;
}

NAPI_MODULE_INIT()
{
	napi_value f;

	napi_create_function(env, "ioctl", NAPI_AUTO_LENGTH, js_ioctl, NULL, &f);
	napi_set_named_property(env, exports, "ioctl", f);
	napi_create_function(env, "writeMapped", NAPI_AUTO_LENGTH, js_write_mapped, NULL, &f);
	napi_set_named_property(env, exports, "writeMapped", f);
	return exports;
}
