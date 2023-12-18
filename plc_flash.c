#include <plc_flash.h>
#include <stdio.h>
#include <unistd.h>

#define BUFFER_LEN 4

uint32_t i, failAddr, failDat;

uint32_t pflashBlockBase = 0;
uint32_t pflashTotalSize = 0;
uint32_t pflashSectorSize = 0;
uint32_t dflashTotalSize = 0;
uint32_t dflashBlockBase = 0;
uint32_t eepromTotalSize = 0;

/*******************************************************************************
 * Prototypes
 ******************************************************************************/

void error_trap(void);
static void flash_erase_hal(uint32_t destAdrss);
static void flash_write_hal(uint32_t destAdrss, uint32_t *buffer, uint32_t len);

FILE *g_tmpBinFile = NULL;

int plc_flash_init(void)
{
    g_tmpBinFile = fopen("./tmp.bin", "rb");
    if (g_tmpBinFile == NULL)
        return -1;

    return 0;
}

void error_trap(void)
{
    //PRINTF("\r\n\r\n\r\n\t---- HALTED DUE TO FLASH ERROR! ----");
    while (1) {
    }
}

void PLC_ERASE_FLASH(uint32_t lengthInByte)
{
    (void) lengthInByte;
}

void PLC_WRITE_FLASH(uint32_t *buffer, uint32_t len)
{
    if (g_tmpBinFile)
        fwrite(buffer, len, 1, g_tmpBinFile);
}

void PLC_WRITE_ADDITION(uint32_t *buffer)
{
    if (g_tmpBinFile)
        fwrite(buffer, sizeof(uint64_t), 1, g_tmpBinFile);
}

void PLC_READ_ADDITION(uint32_t num, uint64_t *data)
{
    (void) num;
    if (g_tmpBinFile) {
        int result = fseek(g_tmpBinFile, -4L, SEEK_END);
        if (result != 0)
            fread(data, sizeof(char), 4, g_tmpBinFile);
    }
}

static void flash_erase_hal(uint32_t destAdrss)
{
    (void) destAdrss;
}

static void flash_write_hal(uint32_t destAdrss, uint32_t *buffer, uint32_t len)
{
    (void) destAdrss;
    (void) buffer;
    (void) len;
}

