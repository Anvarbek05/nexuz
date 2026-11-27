/* Text helpers: make any bytes safe to put inside an XML file. */
#ifndef NX_XML_H
#define NX_XML_H
#include <stddef.h>
#include "buf.h"

/* Append s[0..n) to out, escaped for XML. Broken UTF-8 becomes U+FFFD, characters that XML 1.0 forbids
 * (most control characters, U+FFFE, U+FFFF) are dropped. If `attr` is non-zero, quotes are escaped too. */
void xml_text(Buf *out, const char *s, size_t n, int attr);

/* Number of Unicode characters in s[0..n) (counts every byte that is not a UTF-8 continuation byte). */
size_t utf8_chars(const char *s, size_t n);

/* Number of bytes that make up the first `chars` characters of s[0..n). */
size_t utf8_prefix(const char *s, size_t n, size_t chars);

#endif
