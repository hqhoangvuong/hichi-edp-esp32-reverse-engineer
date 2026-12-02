#pragma once

// DNS answers for the captive portal: every A question gets the station's own
// address, so that the phone opens the setup page. Plain C.

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Answers one query into out. address is in network byte order, the TTL is 0.
// Types other than A get an answer with no records. 0 for a malformed,
// truncated or non-query packet, or when out is too small. Anything after the
// question (such as EDNS options) is ignored.
size_t station_dns_reply(const uint8_t *query, size_t len, const uint8_t address[4], uint8_t *out,
                         size_t size);

#ifdef __cplusplus
}
#endif
