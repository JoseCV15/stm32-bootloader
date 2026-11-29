#ifndef BYTE_UTILS_H
#define BYTE_UTILS_H

#include <stdint.h>

#define ALIGNED(address, byte)       (((address) + ((byte) - 1)) & ~((byte) - 1))
#define IS_ALIGNED(address, byte)    (((address) % (byte)) == 0U)

void byte_write_le16(uint8_t *buffer, uint16_t value);
void byte_write_le32(uint8_t *buffer, uint32_t value);
uint16_t byte_read_le16(const uint8_t *buffer);
uint32_t byte_read_le32(const uint8_t *buffer);


#endif // BYTE_UTILS_H