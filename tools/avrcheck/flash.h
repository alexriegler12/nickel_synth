/* Object-only Clang AVR verification, not a replacement for avr-libc.
 * clang's AVR backend here lacks PROGMEM attribute support. Use an explicit
 * section and LPM to exercise near-flash accesses in the object build. */
#ifndef NICKEL_CHECK_FLASH_H
#define NICKEL_CHECK_FLASH_H
#include <stddef.h>
#define NICKEL_ROM __attribute__((section(".progmem.data")))
static __inline__ unsigned char check_read(const void *p)
{
    unsigned char b;
    __asm__ volatile("lpm %0, Z" : "=r"(b) : "z"(p));
    return b;
}
static __inline__ void check_copy(void *d, const void *s, size_t n)
{
    unsigned char *dst = (unsigned char *)d;
    const unsigned char *src = (const unsigned char *)s;
    while (n--) *dst++ = check_read(src++);
}
#define NICKEL_ROM_BYTE(p) check_read(p)
#define NICKEL_ROM_COPY(d,s,n) check_copy(d,s,n)
#endif
