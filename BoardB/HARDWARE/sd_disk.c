/* Board SDIO driver. One-bit native SD bus, DMA2 ch4, one 512-byte sector
   per transaction. All hardware waits have deadlines; long waits call the
   non-storage scheduler. No re-entry into FatFs is permitted from that pump. */
#include "board.h"
#include "ff.h"
#include "diskio.h"
#include <string.h>

static DSTATUS state = STA_NOINIT;
static uint32_t rca, sector_buf[128], last_yield;
static int sdhc;
#define CMD_FLAGS (SDIO_FLAG_CCRCFAIL | SDIO_FLAG_CTIMEOUT | SDIO_FLAG_CMDREND | SDIO_FLAG_CMDSENT)
#define DATA_ERR (SDIO_FLAG_DCRCFAIL | SDIO_FLAG_DTIMEOUT | SDIO_FLAG_TXUNDERR | SDIO_FLAG_RXOVERR | SDIO_FLAG_STBITERR)
#define R1_ERR 0xFDFFE008u

static void yield_io(void)
{
    uint32_t now = g_sys_ms;
    if (last_yield != now) {
        last_yield = now;
        gateway_pump();
    }
}
static void pause_ms(uint32_t ms)
{
    uint32_t t = g_sys_ms;
    while (g_sys_ms - t < ms) yield_io();
}

static int command(unsigned cmd, uint32_t arg, uint32_t response)
{
    uint32_t s, start = g_sys_ms;
    SDIO->ICR = CMD_FLAGS;
    SDIO->ARG = arg;
    SDIO->CMD = cmd | response | SDIO_CMD_CPSMEN;
    do {
        s = SDIO->STA;
        if (s & CMD_FLAGS) break;
        if (g_sys_ms - start >= 10) return 0;
        /* Command polling is normally over in microseconds. Continue to
           service time slices on a missing or marginal card too. */
        yield_io();
    } while (1);
    SDIO->ICR = CMD_FLAGS;
    if (s & SDIO_FLAG_CTIMEOUT) return 0;
    if (response == SDIO_Response_No) return (s & SDIO_FLAG_CMDSENT) != 0;
    if (cmd == 41) return 1; /* OCR has no CRC */
    if (s & SDIO_FLAG_CCRCFAIL) return 0;
    return response == SDIO_Response_Long || SDIO->RESPCMD == cmd;
}
static int r1(unsigned cmd, uint32_t arg)
{
    return command(cmd, arg, SDIO_Response_Short) && !(SDIO->RESP1 & R1_ERR);
}
static int ready(void)
{
    uint32_t t = g_sys_ms;
    do {
        if (!r1(13, rca)) return 0;
        if ((SDIO->RESP1 & 0x1F00) == 0x0900) return 1; /* READY_FOR_DATA, TRAN */
        yield_io();
    } while (g_sys_ms - t < 500);
    return 0;
}

DSTATUS disk_initialize(BYTE drive)
{
    uint32_t arg = 0x00FF8000, t;
    if (drive) return STA_NOINIT;
    state = STA_NOINIT;
    RCC_AHBPeriphClockCmd(RCC_AHBPeriph_SDIO | RCC_AHBPeriph_DMA2, ENABLE);
    DMA_Cmd(DMA2_Channel4, DISABLE);
    SDIO_DeInit();
    pin(GPIOC, GPIO_Pin_8 | GPIO_Pin_12, GPIO_Mode_AF_PP);
    pin(GPIOC, GPIO_Pin_9 | GPIO_Pin_10 | GPIO_Pin_11, GPIO_Mode_IPU);
    pin(GPIOD, GPIO_Pin_2, GPIO_Mode_AF_PP);
    SDIO_SetPowerState(SDIO_PowerState_ON);
    SDIO->CLKCR = SDIO_CLKCR_CLKEN | 178u; /* 72 MHz / 180 */
    pause_ms(3);
    if (!command(0, 0, SDIO_Response_No)) return state;
    pause_ms(1);
    if (command(8, 0x1AA, SDIO_Response_Short)) {
        if ((SDIO->RESP1 & 0xFFF) != 0x1AA) return state;
        arg |= 0x40000000;
    }
    t = g_sys_ms;
    for (;;) {
        if (!r1(55, 0) || !command(41, arg, SDIO_Response_Short)) return state;
        if (SDIO->RESP1 & 0x80000000u) break;
        if (g_sys_ms - t >= 1100) return state;
        pause_ms(2);
    }
    sdhc = (SDIO->RESP1 & 0x40000000) != 0;
    if (!command(2, 0, SDIO_Response_Long) || !command(3, 0, SDIO_Response_Short)) return state;
    rca = SDIO->RESP1 & 0xFFFF0000;
    if (!rca || !command(9, rca, SDIO_Response_Long) || !r1(7, rca)) return state;
    SDIO->CLKCR = SDIO_CLKCR_CLKEN | 6u; /* 9 MHz, no ACMD6 needed */
    if (!ready() || (!sdhc && !r1(16, 512))) return state;
    state = 0;
    return state;
}

static int sector_io(LBA_t sector, int write)
{
    DMA_InitTypeDef d;
    uint32_t start, status, address = sdhc ? sector : sector * 512u;
    int ok = 0;
    if (!ready()) return 0;
    SDIO->DCTRL = 0;
    SDIO->ICR = 0x5FF;
    DMA_Cmd(DMA2_Channel4, DISABLE);
    DMA2->IFCR = DMA_IFCR_CGIF4;
    DMA_StructInit(&d);
    d.DMA_PeripheralBaseAddr = (uint32_t)&SDIO->FIFO;
    d.DMA_MemoryBaseAddr = (uint32_t)sector_buf;
    d.DMA_DIR = write ? DMA_DIR_PeripheralDST : DMA_DIR_PeripheralSRC;
    d.DMA_BufferSize = 128;
    d.DMA_MemoryInc = DMA_MemoryInc_Enable;
    d.DMA_PeripheralDataSize = DMA_PeripheralDataSize_Word;
    d.DMA_MemoryDataSize = DMA_MemoryDataSize_Word;
    d.DMA_Priority = DMA_Priority_VeryHigh;
    DMA_Init(DMA2_Channel4, &d);
    SDIO->DTIMER = 4500000u;
    SDIO->DLEN = 512;
    DMA_Cmd(DMA2_Channel4, ENABLE);
    if (write && !r1(24, address)) goto done;
    SDIO->DCTRL = SDIO_DataBlockSize_512b | SDIO_DCTRL_DMAEN | SDIO_DCTRL_DTEN |
                  (write ? 0u : SDIO_DCTRL_DTDIR);
    if (!write && !r1(17, address)) goto done;
    start = g_sys_ms;
    do {
        status = SDIO->STA;
        if ((status & DATA_ERR) || (DMA2->ISR & DMA_ISR_TEIF4)) break;
        if ((status & SDIO_FLAG_DATAEND) && (DMA2->ISR & DMA_ISR_TCIF4)) {
            ok = 1;
            break;
        }
        yield_io();
    } while (g_sys_ms - start < 600);
done:
    SDIO->DCTRL = 0;
    DMA_Cmd(DMA2_Channel4, DISABLE);
    return ok && (!write || ready());
}

DSTATUS disk_status(BYTE drive) { return drive ? STA_NOINIT : state; }

DRESULT disk_read(BYTE drive, BYTE *buf, LBA_t sector, UINT count)
{
    if (drive || !count) return RES_PARERR;
    if (state) return RES_NOTRDY;
    while (count--) {
        if (!sector_io(sector++, 0)) { state = STA_NOINIT; return RES_ERROR; }
        memcpy(buf, sector_buf, 512);
        buf += 512;
        yield_io();
    }
    return RES_OK;
}
DRESULT disk_write(BYTE drive, const BYTE *buf, LBA_t sector, UINT count)
{
    if (drive || !count) return RES_PARERR;
    if (state) return RES_NOTRDY;
    while (count--) {
        memcpy(sector_buf, buf, 512);
        if (!sector_io(sector++, 1)) { state = STA_NOINIT; return RES_ERROR; }
        buf += 512;
        yield_io();
    }
    return RES_OK;
}

DRESULT disk_ioctl(BYTE drive, BYTE cmd, void *buf)
{
    if (drive || state) return RES_NOTRDY;
    if (cmd == CTRL_SYNC) return ready() ? RES_OK : RES_ERROR;
    if (cmd == GET_SECTOR_SIZE) { *(WORD *)buf = 512; return RES_OK; }
    if (cmd == GET_BLOCK_SIZE) { *(DWORD *)buf = 1; return RES_OK; }
    return RES_PARERR;
}
