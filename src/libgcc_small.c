// Size-optimized replacements for libgcc's 64-bit division/modulo and bit
// counting helpers. libgcc links four separate ~950 B division routines and a
// 256 B CLZ lookup table; sharing one shift-and-subtract loop saves ~4 KB of
// flash while keeping identical semantics for wasm3's integer ops.

#include <stddef.h>
#include <stdint.h>

static uint64_t abs64(int64_t v)
{
	return v < 0 ? -(uint64_t)v : (uint64_t)v;
}

__attribute__((used))
int __clzsi2(uint32_t x)
{
	int n = 32;
	while (x) {
		x >>= 1;
		n--;
	}
	return n;
}

__attribute__((used))
int __clzdi2(uint64_t x)
{
	uint32_t hi = (uint32_t)(x >> 32);
	return hi ? __clzsi2(hi) : 32 + __clzsi2((uint32_t)x);
}

static uint64_t udivmod64(uint64_t n, uint64_t d, uint64_t *rem)
{
	// Fast path for 32-bit operands: hardware divu/remu runs in <1 us.
	// LIBCH58xBLE calls __udivdi3 inside RTC-edge sync and the 150 us T_IFS
	// window, where a 64-iteration loop breaks BLE connection establishment.
	if (((uint32_t)(n >> 32) | (uint32_t)(d >> 32)) == 0) {
		uint32_t n32 = (uint32_t)n;
		uint32_t d32 = (uint32_t)d;
		if (rem)
			*rem = n32 % d32;
		return n32 / d32;
	}

	uint64_t q = 0, r = 0;
	if (n >= d) {
		// Skip leading zeros and shift by 1 per step so GCC emits inline
		// shifts instead of calling __lshrdi3/__ashldi3 inside the loop.
		int lz = __clzdi2(n);
		n <<= lz;
		for (int i = 64 - lz; i > 0; i--) {
			r = (r << 1) | (n >> 63);
			n <<= 1;
			q <<= 1;
			if (r >= d) {
				r -= d;
				q |= 1u;
			}
		}
	} else {
		r = n;
	}
	if (rem)
		*rem = r;
	return q;
}

__attribute__((used))
uint64_t __udivdi3(uint64_t a, uint64_t b)
{
	return udivmod64(a, b, NULL);
}

__attribute__((used))
uint64_t __umoddi3(uint64_t a, uint64_t b)
{
	uint64_t r;
	udivmod64(a, b, &r);
	return r;
}

__attribute__((used))
int64_t __divdi3(int64_t a, int64_t b)
{
	uint64_t q = udivmod64(abs64(a), abs64(b), NULL);
	return (int64_t)(((a ^ b) < 0) ? -q : q);
}

__attribute__((used))
int64_t __moddi3(int64_t a, int64_t b)
{
	uint64_t r;
	udivmod64(abs64(a), abs64(b), &r);
	return (int64_t)((a < 0) ? -r : r);
}

__attribute__((used))
int __ctzsi2(uint32_t x)
{
	if (!x)
		return 32;
	int n = 0;
	while (!(x & 1u)) {
		x >>= 1;
		n++;
	}
	return n;
}

__attribute__((used))
int __ctzdi2(uint64_t x)
{
	uint32_t lo = (uint32_t)x;
	return lo ? __ctzsi2(lo) : 32 + __ctzsi2((uint32_t)(x >> 32));
}

__attribute__((used))
int __popcountsi2(uint32_t x)
{
	int n = 0;
	while (x) {
		x &= x - 1;
		n++;
	}
	return n;
}

__attribute__((used))
int __popcountdi2(uint64_t x)
{
	return __popcountsi2((uint32_t)x) + __popcountsi2((uint32_t)(x >> 32));
}
