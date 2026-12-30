#ifdef DEBUG

#include <stdarg.h>
#include <stdint.h>

#include "CH58x_common.h"

static void putch(char c)
{
#if DEBUG == Debug_UART0
	while (R8_UART0_TFC == UART_FIFO_SIZE)
		;
	R8_UART0_THR = c;
#elif DEBUG == Debug_UART1
	while (R8_UART1_TFC == UART_FIFO_SIZE)
		;
	R8_UART1_THR = c;
#elif DEBUG == Debug_UART2
	while (R8_UART2_TFC == UART_FIFO_SIZE)
		;
	R8_UART2_THR = c;
#elif DEBUG == Debug_UART3
	while (R8_UART3_TFC == UART_FIFO_SIZE)
		;
	R8_UART3_THR = c;
#endif
}

static void put_uint(uint32_t v, unsigned base, int width, char pad, int upper)
{
	char buf[10];
	int n = 0;

	do {
		unsigned d = v % base;
		buf[n++] = d < 10 ? '0' + d : (upper ? 'A' : 'a') + d - 10;
		v /= base;
	} while (v);

	while (n < width)
		buf[n++] = pad;
	while (n--)
		putch(buf[n]);
}

// Lightweight printf/puts/putchar so DEBUG=1 PRINT() logs straight to the
// debug UART without pulling newlib's stdio (~3.6 KB flash, ~400 B RAM).
__attribute__((used))
int putchar(int c)
{
	putch((char)c);
	return (unsigned char)c;
}

__attribute__((used))
int puts(const char *s)
{
	while (*s)
		putch(*s++);
	putch('\n');
	return 0;
}

__attribute__((used))
int printf(const char *fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);

	for (; *fmt; fmt++) {
		if (*fmt != '%') {
			putch(*fmt);
			continue;
		}
		fmt++;
		char pad = ' ';
		int width = 0;
		if (*fmt == '0') {
			pad = '0';
			fmt++;
		}
		while (*fmt >= '0' && *fmt <= '9') {
			width = width * 10 + (*fmt - '0');
			fmt++;
		}
		switch (*fmt) {
		case 'd':
		case 'i': {
			int32_t v = va_arg(ap, int32_t);
			uint32_t u = v < 0 ? -(uint32_t)v : (uint32_t)v;
			if (v < 0) {
				putch('-');
				if (width > 0)
					width--;
			}
			put_uint(u, 10, width, pad, 0);
			break;
		}
		case 'u':
			put_uint(va_arg(ap, uint32_t), 10, width, pad, 0);
			break;
		case 'x':
		case 'X':
			put_uint(va_arg(ap, uint32_t), 16, width, pad, *fmt == 'X');
			break;
		case 's': {
			const char *s = va_arg(ap, const char *);
			if (!s)
				s = "(null)";
			while (*s)
				putch(*s++);
			break;
		}
		case 'c':
			putch((char)va_arg(ap, int));
			break;
		case '%':
			putch('%');
			break;
		case '\0':
			goto done;
		default:
			putch('%');
			putch(*fmt);
			break;
		}
	}
done:
	va_end(ap);
	return 0;
}

#endif
