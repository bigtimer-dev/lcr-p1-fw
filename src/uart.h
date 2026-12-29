/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef UART_H
#define UART_H

void uart_init(void);
void uart_putc(char c);
void uart_puts(const char *s);
int uart_getc(void);                    /* -1 if nothing received */
void uart_poll(void);                   /* move a received byte into the buffer: call from busy waits */
/* tiny printf: %d %u %x %s %c, optional width with 0 / space padding */
extern int uart_quiet;                   /* 1: uprintf() prints nothing */
void uprintf(const char *fmt, ...);
int fmt(char *out, int size, const char *f, ...);

#endif
