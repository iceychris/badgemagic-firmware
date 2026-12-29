#ifndef __FONT_H__
#define __FONT_H__

#include <stdint.h>

extern const uint8_t font5x7[][6]; // Font 5x7

void fb_putchar(char c, int col, int row);
void fb_puts(char *s, int len, int col, int row);

#endif /* __FONT_H__ */
