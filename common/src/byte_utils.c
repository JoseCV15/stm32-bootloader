#include "byte_utils.h"

void byte_write_le16(uint8_t *buffer, uint16_t value)
{
    buffer[0] = (uint8_t)(value & 0xFF);
    buffer[1] = (uint8_t)((value >> 8U) & 0xFF);
}

void byte_write_le32(uint8_t *buffer, uint32_t value)
{
    buffer[0] = (uint8_t)(value & 0xFF);
    buffer[1] = (uint8_t)((value >> 8U) & 0xFF);
    buffer[2] = (uint8_t)((value >> 16U) & 0xFF);
    buffer[3] = (uint8_t)((value >> 24U) & 0xFF);
}

uint16_t byte_read_le16(const uint8_t *buffer)
{
    return (((uint16_t)buffer[1] << 8U) | (uint16_t)buffer[0]);
}

uint32_t byte_read_le32(const uint8_t *buffer)
{
    return (((uint32_t)buffer[3] << 24U) | ((uint32_t)buffer[2] << 16U) |
           ((uint16_t)buffer[1] << 8U)  | (uint32_t)buffer[0]);
}