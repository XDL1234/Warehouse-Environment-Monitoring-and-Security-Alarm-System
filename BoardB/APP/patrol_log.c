#include "gateway.h"
#include "patrol_log.h"
#include "ff.h"
#include <string.h>
#include <stdio.h>

static FATFS fs;
static FIL file;
static uint32_t committed, next_try;
static int first, retry;

DWORD get_fattime(void)
{
    const uint8_t *d = gw.clock;
    return ((DWORD)(d[0]+20) << 25) | ((DWORD)d[1] << 21) | ((DWORD)d[2] << 16) |
           ((DWORD)d[3] << 11) | ((DWORD)d[4] << 5) | (d[5] >> 1);
}

static FRESULT write_text(const char *s)
{
    UINT actual = 0, length = (UINT)strlen(s);
    FRESULT r = f_write(&file, s, length, &actual);
    return r == FR_OK && actual != length ? FR_DISK_ERR : r;
}

static FRESULT append(const char *line)
{
    FRESULT r = f_open(&file, "0:/PATROL.CSV", FA_OPEN_APPEND | FA_WRITE);
    FRESULT close_result;
    if (r != FR_OK) return r;
    if (f_size(&file) == 0) r = write_text(LOG_HEADER);
    if (r == FR_OK) r = write_text(line);
    if (r == FR_OK) r = f_sync(&file);
    close_result = f_close(&file);
    return r == FR_OK ? close_result : r;
}

void log_storage_init(void)
{
    first = retry = 1;
    committed = 0;
    gw.sd = 0;
}
void log_storage_retry(void) { retry = 1; }

void log_storage_poll(uint32_t now)
{
    char copy[CSV_BYTES];
    FRESULT r;
    if (!gw.sd || retry) {
        if (!retry && !ELAPSED(now, next_try, 10000)) return;
        next_try = now;
        retry = 0;
        r = f_mount(&fs, "0:", 1);
        gw.sd = r == FR_OK;
        if (gw.sd) {
            gw_debug("[SD] Mounted\r\n");
            gw_event();
        }
        else if (first) gw_debug("[SD] Fallback to RAM\r\n");
        first = 0;
        return;
    }
    if (gw.log_total == committed) return;
    if (gw.log_total - committed > LOG_COUNT) {
        committed = gw.log_total - LOG_COUNT;
        gw_debug("[SD] Old unsaved events overwritten in RAM\r\n");
    }
    /* The radio may produce another event while DMA is transferring this one. */
    memcpy(copy, gw.logs[committed % LOG_COUNT], sizeof copy);
    r = append(copy);
    if (r == FR_OK) committed++;
    else {
        char msg[70];
        gw.sd = 0;
        gw_event();
        next_try = now;
        f_mount(NULL, "0:", 0);
        snprintf(msg, sizeof msg, "[SD] Write error %u, fallback to RAM\r\n", (unsigned)r);
        gw_debug(msg);
    }
}
