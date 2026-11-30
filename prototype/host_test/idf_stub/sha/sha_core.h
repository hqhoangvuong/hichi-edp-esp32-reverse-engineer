#pragma once
#include <stddef.h>
typedef enum { SHA1, SHA2_224, SHA2_256 } esp_sha_type;
void esp_sha(esp_sha_type type, const unsigned char *input, size_t ilen, unsigned char *output);
