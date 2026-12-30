#ifndef PLC_IMAGE_H
#define PLC_IMAGE_H

#include <plc/plc_abi.h>
#include <string.h>

/* Protocol selects the driver. X accepts a flat bit or byte.bit.
 * B/W/D/L addresses count elements of their declared width. */
typedef struct {
    uint32_t byte;
    uint8_t bit;
    uint8_t width; /* zero for a single bit */
} plc_image_address_t;

static inline bool plc_image_address(plc_loc_tbl_t loc, uint32_t capacity,
                                     plc_image_address_t *address)
{
    if (!loc || !loc->v_buf || !loc->a_data || !loc->a_size ||
        (loc->v_type != PLC_LT_I && loc->v_type != PLC_LT_Q))
        return false;

    uint32_t index = loc->a_data[0];
    if (loc->v_size == PLC_LSZ_X) {
        if (loc->a_size > 2 || (loc->a_size == 2 && loc->a_data[1] >= 8))
            return false;
        address->byte = loc->a_size == 2 ? index : index / 8;
        address->bit = loc->a_size == 2 ? loc->a_data[1] : index % 8;
        address->width = 0;
        return address->byte < capacity;
    }

    if (loc->a_size != 1 || loc->v_size < PLC_LSZ_B || loc->v_size > PLC_LSZ_L)
        return false;
    address->width = 1u << (loc->v_size - PLC_LSZ_B);
    if (index >= capacity / address->width)
        return false;
    address->byte = index * address->width;
    address->bit = 0;
    return true;
}

static inline uint32_t plc_image_order(plc_image_address_t address)
{
    return address.byte * 8u + address.bit;
}

static inline void plc_image_read(const uint8_t *image, plc_image_address_t address,
                                  void *value)
{
    if (address.width)
        memcpy(value, image + address.byte, address.width);
    else
        *(IEC_BOOL *)value = (image[address.byte] >> address.bit) & 1u;
}

static inline void plc_image_write(uint8_t *image, plc_image_address_t address,
                                   const void *value)
{
    if (address.width)
        memcpy(image + address.byte, value, address.width);
    else if (*(const IEC_BOOL *)value)
        image[address.byte] |= (uint8_t)(1u << address.bit);
    else
        image[address.byte] &= (uint8_t)~(1u << address.bit);
}

#endif
