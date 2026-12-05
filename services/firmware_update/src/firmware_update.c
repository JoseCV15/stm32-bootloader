#include "firmware_update.h"
#include "byte_utils.h"
#include "flash_config.h"
#include "flash.h"
#include "crc.h"
#include "boot_state.h"

#include "stm32l476xx.h"

static protocol_manager_t update_protocol;

// Firmware size we aim to receive from the host
static uint32_t pending_firmware_length = 0U;
// How many bytes received and saved in flash
static uint32_t received_firmware_length = 0U;
static bool firmware_verified = false;
static bool firmware_reset_requested = false;

static uint32_t firmware_calculate_crc_from_flash(uint32_t address, size_t length)
{
    const uint8_t *flash_data = (const uint8_t *)address;
    return crc32_calculate(flash_data, length);
}


static protocol_result_t firmware_get_info(const packet_t *request, packet_t *response)
{
    if (!request || !response) {
        return PROTOCOL_RESULT_INVALID_ARGUMENT;
    }

    if (request->length != 0U) {
        return PROTOCOL_RESULT_INVALID_ARGUMENT;
    }

    response->length = 13U;
    byte_write_le16(&response->data[0], (DBGMCU->IDCODE & 0x0FFF));
    byte_write_le16(&response->data[2], BOOTLOADER_VERSION);
    byte_write_le32(&response->data[4], APPLICATION_SIZE);
    byte_write_le32(&response->data[8], APPLICATION_START_ADDRESS);
    response->data[12] = 0x01;

    return PROTOCOL_RESULT_OK;
}

static protocol_result_t firmware_erase(const packet_t *request, packet_t *response)
{
    uint32_t firmware_length, n_pages, page;
    status_t update_start;

    if (!request || !response) {
        return PROTOCOL_RESULT_INVALID_ARGUMENT;
    }

    if (request->length != 4U) {
        return PROTOCOL_RESULT_INVALID_LENGTH;
    }

    //if (request->length > APPLICATION_MAX_SIZE) {
     //   return PROTOCOL_RESULT_INVALID_LENGTH;
    //}

    firmware_verified = false;
    firmware_length = byte_read_le32(request->data);
            
    if(!flash_is_application_address(APPLICATION_START_ADDRESS, firmware_length)){
        return PROTOCOL_RESULT_INVALID_ARGUMENT;
    }
    n_pages = (firmware_length + FLASH_PAGE_SIZE - 1U) / FLASH_PAGE_SIZE;

    // Store firmware update in progress in flash
    update_start = boot_state_set(BOOT_STATE_UPDATE_IN_PROGRESS);
    if (update_start != STATUS_OK) {
        return PROTOCOL_RESULT_FLASH_ERROR;
    }

    for(uint32_t i = 0; i < n_pages; i++) {
        page = APPLICATION_FIRST_PAGE + i;

        if (flash_erase_page(page) != STATUS_OK) {
            return PROTOCOL_RESULT_FLASH_ERROR;
        }
    }

    pending_firmware_length = firmware_length;
    received_firmware_length = 0U;

    return PROTOCOL_RESULT_OK;
}

static protocol_result_t firmware_write(const packet_t *request, packet_t *response)
{
    uint32_t offset, data_length, address, padded_length;
    status_t status;
    const uint8_t *firmware_data;

    if (!request || !response) {
        return PROTOCOL_RESULT_INVALID_ARGUMENT;
    }

    if (pending_firmware_length == 0U) {
        return PROTOCOL_RESULT_INVALID_ARGUMENT;
    }

    // Payload must contain at least 4 bytes
    if ((request->length <= PACKET_WRITE_OFFSET_SIZE) || (request->length > PACKET_MAX_PAYLOAD)) {
        return PROTOCOL_RESULT_INVALID_LENGTH;
    }

    // Extract relative offset
    offset = byte_read_le32(request->data);
    // Firmware data
    firmware_data = &request->data[PACKET_WRITE_OFFSET_SIZE];
    data_length = request->length - PACKET_WRITE_OFFSET_SIZE;

    if ((offset % APPLICATION_STACK_ALIGNMENT) != 0U) {
        return PROTOCOL_RESULT_INVALID_ARGUMENT;
    }

    // firmware boundaries
    if ((offset > pending_firmware_length) || 
        (data_length > (pending_firmware_length - offset))) {
        return PROTOCOL_RESULT_INVALID_LENGTH;
    }

    // Last block may have a non-aligned length
    if (((data_length % APPLICATION_STACK_ALIGNMENT) != 0U) && ((offset + data_length) != pending_firmware_length)) {
        return PROTOCOL_RESULT_INVALID_LENGTH;
    }
    
    if (offset != received_firmware_length) {
        return PROTOCOL_RESULT_INVALID_ARGUMENT;
    }

    // convert relative offset to physical address
    address = APPLICATION_START_ADDRESS + offset;
    padded_length = ALIGNED(data_length, APPLICATION_STACK_ALIGNMENT);

    if (!flash_is_application_address(address, padded_length)) {
        return PROTOCOL_RESULT_INVALID_ARGUMENT;
    }

    status = flash_write(address, firmware_data, data_length);
    if (status != STATUS_OK) {
        return PROTOCOL_RESULT_FLASH_ERROR;
    }

    received_firmware_length += data_length;
    // ACK
    response->length = 0U;
    return PROTOCOL_RESULT_OK;

}

static protocol_result_t firmware_verify(const packet_t *request, packet_t *response)
{
    uint32_t crc, calc_crc;
    status_t update_status;

    if (!request || !response) {
        return PROTOCOL_RESULT_INVALID_ARGUMENT;
    }

    if (request->length != 4U) {
        return PROTOCOL_RESULT_INVALID_LENGTH;
    }

    if (pending_firmware_length == 0U) {
        return PROTOCOL_RESULT_INVALID_ARGUMENT;
    }

    if (received_firmware_length != pending_firmware_length) {
        return PROTOCOL_RESULT_INVALID_LENGTH;
    }

    crc = byte_read_le32(request->data);
    calc_crc = firmware_calculate_crc_from_flash(APPLICATION_START_ADDRESS, pending_firmware_length);

    if (crc != calc_crc) {
        return PROTOCOL_RESULT_FLASH_ERROR;
    }

    // Store firmware update in flash
    update_status = boot_state_set(BOOT_STATE_UPDATE_COMPLETED);
    if (update_status != STATUS_OK) {
        return PROTOCOL_RESULT_FLASH_ERROR;
    }

    response->length = 0U;
    firmware_verified = true;

    return PROTOCOL_RESULT_OK;
}

static protocol_result_t firmware_reset(const packet_t *request, packet_t *response)
{
    if (!request || !response) {
        return PROTOCOL_RESULT_INVALID_ARGUMENT;
    }

    if (request->length != 0U) {
        return PROTOCOL_RESULT_INVALID_LENGTH;
    }

    if (!firmware_verified) {
        return PROTOCOL_RESULT_INVALID_ARGUMENT;
    }
    
    response->length = 0U;
    firmware_reset_requested = true;
    
    return PROTOCOL_RESULT_OK;
}



static protocol_result_t firmware_update_handle_command(
    const packet_t *packet, packet_t *response, void *context)
{
   // status_t status;
    (void)context;

    if (!packet || !response) {
        return PROTOCOL_RESULT_INVALID_ARGUMENT;
    }

    switch (packet->command)
    {
        case PACKET_CMD_SYNC:
        {
            if (packet->length != 0U) {
                return PROTOCOL_RESULT_INVALID_ARGUMENT;
            }

            return PROTOCOL_RESULT_OK;
        }

        case PACKET_CMD_GET_INFO:
        {
            return firmware_get_info(packet, response);
        }

        case PACKET_CMD_ERASE:
        {
            return firmware_erase(packet, response);
        }

        case PACKET_CMD_WRITE:
        {
            return firmware_write(packet, response);
        }

        case PACKET_CMD_VERIFY:
        {
            return firmware_verify(packet, response);
        }

        case PACKET_CMD_RESET:
        {
            return firmware_reset(packet, response);
        }

        default:
        {
            return PROTOCOL_RESULT_UNKNOWN_COMMAND;
        }
    }
}


/* Initialize Firmware Update Service */
status_t firmware_update_init(const protocol_transport_t *transport)
{
    return protocol_manager_init(&update_protocol, transport,
        firmware_update_handle_command, NULL);
}


/* Process communication */
status_t firmware_update_process(void) {
    return protocol_manager_process(&update_protocol);
}

bool firmware_update_reset_requested(void)
{
    return firmware_reset_requested;
}
