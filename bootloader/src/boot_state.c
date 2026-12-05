#include "boot_state.h"
#include "flash_config.h"
#include "flash.h"
#include "crc.h"

#define BOOT_STATE_MAGIC          0x42535441UL
#define BOOT_STATE_METADATA_SIZE  16U
// Number of registers
#define BOOT_STATE_DATA_COUNT 2U

// start of reserved metadata each occupies 16 bytes
#define BOOT_STATE_METADATA_0_ADDRESS   UPDATE_METADATA_ADDRESS
#define BOOT_STATE_METADATA_1_ADDRESS   (UPDATE_METADATA_ADDRESS + BOOT_STATE_METADATA_SIZE)
#define BOOT_STATE_INITIAL_SEQUENCE     1U
#define BOOT_STATE_COMPLETED_SEQUENCE   2U

typedef struct 
{
    uint32_t magic_number;
    uint32_t seq_number;
    uint32_t state;
    uint32_t crc;
} boot_metadata_t;


static void boot_state_read_metadata(uint32_t address, boot_metadata_t *data)
{
    const volatile uint32_t *flash_data = (const volatile uint32_t *)address;
    
    data->magic_number = flash_data[0];
    data->seq_number = flash_data[1];
    data->state = flash_data[2];
    data->crc = flash_data[3];
}

static bool boot_state_metadata_is_erased(const boot_metadata_t *data)
{
    return ((data->magic_number == 0xFFFFFFFFUL) && 
            (data->seq_number == 0xFFFFFFFFUL) &&
            (data->state == 0xFFFFFFFFUL) &&
            (data->crc == 0xFFFFFFFFUL));
}

static bool boot_state_metadata_is_valid(const boot_metadata_t *data)
{
    uint32_t expected_crc;

    if (data->magic_number != BOOT_STATE_MAGIC) {
        return false;
    }

    if ((data->state != BOOT_STATE_UPDATE_IN_PROGRESS) && 
        (data->state != BOOT_STATE_UPDATE_COMPLETED)) {
            return false;
    }

    expected_crc = crc32_calculate((const uint8_t *)data, 3U * sizeof(uint32_t));
    if (data->crc != expected_crc) {
        return false;
    }

    return true;

}


static const boot_metadata_t *boot_state_get_latest(const boot_metadata_t *meta_0, 
                                                    const boot_metadata_t *meta_1)
{
    bool valid_0 = boot_state_metadata_is_valid(meta_0);
    bool valid_1 = boot_state_metadata_is_valid(meta_1);

    if (!valid_0 && !valid_1) {
        return NULL;
    }

    if (!valid_0) {
        return meta_1;
    }
    if (!valid_1) {
        return meta_0;
    }

    return ((meta_1->seq_number > meta_0->seq_number) ? meta_1 : meta_0);
}


static status_t boot_state_write_metadata(uint32_t address, uint32_t seq, boot_state_t state)
{
    status_t status;
    boot_metadata_t data;
    boot_metadata_t verify_data;

    data.magic_number = BOOT_STATE_MAGIC;
    data.seq_number = seq;
    data.state = (uint32_t)state;
    data.crc = crc32_calculate((const uint8_t *)&data, 3U * sizeof(uint32_t));

    status = flash_write(address, (const uint8_t *)&data, sizeof(data));
    if (status != STATUS_OK) {
        return status;
    }

    // read back
    boot_state_read_metadata(address, &verify_data);
    if (!boot_state_metadata_is_valid(&verify_data)) {
        return STATUS_ERROR;
    }

    if ((verify_data.seq_number != seq) || (verify_data.state != (uint32_t)state)) {
        return STATUS_ERROR;
    }

    return STATUS_OK;

}

boot_state_t boot_state_get(void)
{
    boot_metadata_t meta_0, meta_1;
    const boot_metadata_t *latest;

    boot_state_read_metadata(BOOT_STATE_METADATA_0_ADDRESS, &meta_0);
    boot_state_read_metadata(BOOT_STATE_METADATA_1_ADDRESS, &meta_1);

    latest = boot_state_get_latest(&meta_0, &meta_1);

    if (!latest) {
        return BOOT_STATE_UNKNOWN;
    }

    return (boot_state_t)latest->state;

}


status_t boot_state_set(boot_state_t state)
{
    status_t status;
    boot_state_t current_state;
    boot_metadata_t meta_1;

    switch (state)
    {
    case BOOT_STATE_UPDATE_IN_PROGRESS:
        /* Start new 
        * Erase the metada page so that the new update starts with clean state
        */
       status = flash_erase_metadata_page();
       if (status != STATUS_OK) {
        return status;
       }
       
       return boot_state_write_metadata(BOOT_STATE_METADATA_0_ADDRESS,
                                        BOOT_STATE_INITIAL_SEQUENCE, 
                                        BOOT_STATE_UPDATE_IN_PROGRESS);
    
    case BOOT_STATE_UPDATE_COMPLETED:
        current_state = boot_state_get();

        if (current_state == BOOT_STATE_UPDATE_COMPLETED) {
            return STATUS_OK;
        }

        if (current_state != BOOT_STATE_UPDATE_IN_PROGRESS) {
            return STATUS_ERROR;
        }

        boot_state_read_metadata(BOOT_STATE_METADATA_1_ADDRESS, &meta_1);
        if (!boot_state_metadata_is_erased(&meta_1)) {
            return STATUS_ERROR;
        }
       
        return boot_state_write_metadata(BOOT_STATE_METADATA_1_ADDRESS,
                                         BOOT_STATE_COMPLETED_SEQUENCE,
                                         BOOT_STATE_UPDATE_COMPLETED);

    default:
        return STATUS_INVALID_ARGUMENT;
    }
}