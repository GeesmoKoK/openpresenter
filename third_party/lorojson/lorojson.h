// The deep value of a Loro snapshot as JSON. See src/lib.rs.
#pragma once
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif
enum { LOROJSON_OK = 0, LOROJSON_BAD_ARGUMENT = 1, LOROJSON_BAD_SNAPSHOT = 2, LOROJSON_TOO_LARGE = 3, LOROJSON_PANIC = 4 };
int32_t lorojson_read(const uint8_t *data, size_t len, size_t max, uint8_t **out, size_t *out_len);
void lorojson_free(uint8_t *data, size_t len);
#ifdef __cplusplus
}
#endif
