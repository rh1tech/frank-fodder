/*
 * frank-fodder — Cannon Fodder port for Raspberry Pi Pico 2 (RP2350)
 *
 * Copyright (c) 2026 Mikhail Matveev <xtreme@rh1.tech>
 * https://github.com/rh1tech/frank-fodder
 *
 * Licensed under the GNU General Public License v3.0 or later.
 * See LICENSE for the full license text.
 */

/*
 * FatFS stdio wrapper for Duke3D on RP2350
 * Wraps both stdio (fopen, etc) and POSIX (open, etc) file operations
 */
#include "ff.h"
#include "psram_allocator.h"
#include <stdio.h>
#include <errno.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/stat.h>

// Map FILE*/int fd to FIL* for FatFS
#define MAX_OPEN_FILES 16
#define FD_OFFSET 10  // Start file descriptors above stdin/stdout/stderr

typedef struct {
    FIL fil;
    int in_use;
    int is_posix;  // 1 if opened via open(), 0 if via fopen()
} file_handle_t;

static file_handle_t file_handles[MAX_OPEN_FILES];

// Find a free file handle
static int find_free_handle(void) {
    for (int i = 0; i < MAX_OPEN_FILES; i++) {
        if (!file_handles[i].in_use) return i;
    }
    return -1;
}

// Convert FIL* back to FILE* (just cast the address)
static FILE* fil_to_file(FIL *fil) {
    return (FILE*)fil;
}

// Convert FILE* to FIL*
static FIL* file_to_fil(FILE *fp) {
    return (FIL*)fp;
}

// Convert fd to handle index
static int fd_to_handle(int fd) {
    int idx = fd - FD_OFFSET;
    if (idx >= 0 && idx < MAX_OPEN_FILES && file_handles[idx].in_use) {
        return idx;
    }
    return -1;
}

static char resolved_path_buf[128];

static const char *resolve_path(const char *path) {
    while (path[0] == '.' && path[1] == '/') path += 2;
    if (!path[0]) return path;
    if (path[0] == '/') return path;
    snprintf(resolved_path_buf, sizeof(resolved_path_buf), "/blood/%s", path);
    return resolved_path_buf;
}

// ============= POSIX Functions (open, close, read, write, lseek) =============

int __wrap_open(const char *pathname, int flags, ...) {
    pathname = resolve_path(pathname);
    BYTE fatfs_mode = 0;
    FRESULT fr;
    int idx;

    idx = find_free_handle();
    if (idx < 0) {
        errno = ENOMEM;
        return -1;
    }
    
    // Parse flags
    if ((flags & O_ACCMODE) == O_RDONLY) {
        fatfs_mode = FA_READ;
    } else if ((flags & O_ACCMODE) == O_WRONLY) {
        fatfs_mode = FA_WRITE;
        if (flags & O_CREAT) {
            if (flags & O_TRUNC) {
                fatfs_mode |= FA_CREATE_ALWAYS;
            } else {
                fatfs_mode |= FA_OPEN_ALWAYS;
            }
        }
    } else if ((flags & O_ACCMODE) == O_RDWR) {
        fatfs_mode = FA_READ | FA_WRITE;
        if (flags & O_CREAT) {
            if (flags & O_TRUNC) {
                fatfs_mode |= FA_CREATE_ALWAYS;
            } else {
                fatfs_mode |= FA_OPEN_ALWAYS;
            }
        }
    }
    
    if (flags & O_APPEND) {
        fatfs_mode |= FA_OPEN_APPEND;
    }
    
    // Try opening the file, with case fallbacks
    fr = f_open(&file_handles[idx].fil, pathname, fatfs_mode);
    if (fr != FR_OK) {
        char buf[64];
        int len = strlen(pathname);
        if (len < (int)sizeof(buf)) {
            for (int i = 0; i <= len; i++) buf[i] = (pathname[i] >= 'a' && pathname[i] <= 'z') ? pathname[i] - 32 : pathname[i];
            fr = f_open(&file_handles[idx].fil, buf, fatfs_mode);
            if (fr != FR_OK) {
                for (int i = 0; i <= len; i++) buf[i] = (pathname[i] >= 'A' && pathname[i] <= 'Z') ? pathname[i] + 32 : pathname[i];
                fr = f_open(&file_handles[idx].fil, buf, fatfs_mode);
            }
        }
    }
    if (fr != FR_OK) {
        errno = (fr == FR_NO_FILE || fr == FR_NO_PATH) ? ENOENT : EIO;
        return -1;
    }
    
    file_handles[idx].in_use = 1;
    file_handles[idx].is_posix = 1;
    
    return idx + FD_OFFSET;
}

int __wrap_close(int fd) {
    int idx = fd_to_handle(fd);
    
    if (idx < 0) {
        errno = EBADF;
        return -1;
    }
    
    f_close(&file_handles[idx].fil);
    file_handles[idx].in_use = 0;
    return 0;
}

/* Check if address is in PSRAM range */
static int is_psram_addr(const void *p) {
    uintptr_t addr = (uintptr_t)p;
    return (addr >= 0x11000000 && addr < 0x11800000);
}

/* Staging buffer in SRAM for SD->PSRAM transfers */
#define STAGING_BUF_SIZE 4096
static uint8_t staging_buf[STAGING_BUF_SIZE];

ssize_t __wrap_read(int fd, void *buf, size_t count) {
    int idx = fd_to_handle(fd);
    UINT br;
    FRESULT fr;

    if (idx < 0) {
        errno = EBADF;
        return -1;
    }

    /* If destination is PSRAM, read via SRAM staging buffer
     * because SD card DMA cannot write directly to PSRAM.
     * For cached PSRAM (0x11xxxxxx), write through cached alias to populate cache.
     * For uncached PSRAM (0x15xxxxxx), write directly. */
    if (is_psram_addr(buf)) {
        size_t total = 0;
        uint8_t *dst = (uint8_t *)buf; /* write to whichever alias was passed */
        while (total < count) {
            size_t chunk = count - total;
            if (chunk > STAGING_BUF_SIZE) chunk = STAGING_BUF_SIZE;
            fr = f_read(&file_handles[idx].fil, staging_buf, chunk, &br);
            if (fr != FR_OK) {
                printf("[rd] ERR fr=%d at %u\n", fr, (unsigned)total);
                errno = EIO;
                return -1;
            }
            if (br == 0) break;
            memcpy(dst + total, staging_buf, br);
            total += br;
        }
        return (ssize_t)total;
    }

    fr = f_read(&file_handles[idx].fil, buf, count, &br);
    if (fr != FR_OK) {
        errno = EIO;
        return -1;
    }

    return (ssize_t)br;
}

ssize_t __wrap_write(int fd, const void *buf, size_t count) {
    int idx = fd_to_handle(fd);
    UINT bw;
    FRESULT fr;
    
    if (idx < 0) {
        // Not a FatFS file, might be stdout/stderr - pass through to real
        // For now, just write to printf
        printf("%.*s", (int)count, (const char*)buf);
        return count;
    }
    
    fr = f_write(&file_handles[idx].fil, buf, count, &bw);
    if (fr != FR_OK) {
        errno = EIO;
        return -1;
    }
    
    return (ssize_t)bw;
}

off_t __wrap_lseek(int fd, off_t offset, int whence) {
    int idx = fd_to_handle(fd);
    FSIZE_t pos;
    
    if (idx < 0) {
        errno = EBADF;
        return (off_t)-1;
    }
    
    FIL *fil = &file_handles[idx].fil;
    
    switch (whence) {
        case SEEK_SET:
            pos = offset;
            break;
        case SEEK_CUR:
            pos = f_tell(fil) + offset;
            break;
        case SEEK_END:
            pos = f_size(fil) + offset;
            break;
        default:
            errno = EINVAL;
            return (off_t)-1;
    }
    
    FRESULT fr_seek = f_lseek(fil, pos);
    if (fr_seek != FR_OK) {
        printf("lseek FAIL: fd=%d pos=%lu err=%d\n", fd, (unsigned long)pos, fr_seek);
        errno = EIO;
        return (off_t)-1;
    }
    
    return (off_t)pos;
}

// filelength - get file size from fd
long filelength(int fd) {
    int idx = fd_to_handle(fd);
    if (idx < 0) return 0;
    return (long)f_size(&file_handles[idx].fil);
}

// ============= STDIO Functions (fopen, fclose, fread, etc) =============

FILE *__wrap_fopen(const char *filename, const char *mode) {
    filename = resolve_path(filename);
    BYTE fatfs_mode = 0;
    FRESULT fr;
    int idx;
    
    idx = find_free_handle();
    if (idx < 0) {
        errno = ENOMEM;
        return NULL;
    }
    
    // Parse mode
    if (strchr(mode, 'r')) {
        fatfs_mode = FA_READ;
        if (strchr(mode, '+')) fatfs_mode |= FA_WRITE;
    } else if (strchr(mode, 'w')) {
        fatfs_mode = FA_WRITE | FA_CREATE_ALWAYS;
        if (strchr(mode, '+')) fatfs_mode |= FA_READ;
    } else if (strchr(mode, 'a')) {
        fatfs_mode = FA_WRITE | FA_OPEN_APPEND;
        if (strchr(mode, '+')) fatfs_mode |= FA_READ;
    }
    
    fr = f_open(&file_handles[idx].fil, filename, fatfs_mode);
    
    if (fr != FR_OK) {
        errno = (fr == FR_NO_FILE || fr == FR_NO_PATH) ? ENOENT : EIO;
        return NULL;
    }
    file_handles[idx].in_use = 1;
    file_handles[idx].is_posix = 0;
    return fil_to_file(&file_handles[idx].fil);
}

int __wrap_fclose(FILE *fp) {
    FIL *fil = file_to_fil(fp);
    
    for (int i = 0; i < MAX_OPEN_FILES; i++) {
        if (file_handles[i].in_use && &file_handles[i].fil == fil) {
            f_close(fil);
            file_handles[i].in_use = 0;
            return 0;
        }
    }
    
    return EOF;
}

size_t __wrap_fread(const void *ptr, size_t size, size_t nmemb, FILE *fp) {
    FIL *fil = file_to_fil(fp);
    UINT br;
    FRESULT fr;
    size_t total_bytes = size * nmemb;

    if (is_psram_addr(ptr)) {
        size_t total = 0;
        uint8_t *dst = (uint8_t *)ptr;
        while (total < total_bytes) {
            size_t chunk = total_bytes - total;
            if (chunk > STAGING_BUF_SIZE) chunk = STAGING_BUF_SIZE;
            fr = f_read(fil, staging_buf, chunk, &br);
            if (fr != FR_OK) return total / size;
            if (br == 0) break;
            memcpy(dst + total, staging_buf, br);
            total += br;
        }
        return total / size;
    }

    fr = f_read(fil, (void*)ptr, total_bytes, &br);
    if (fr != FR_OK) return 0;

    return br / size;
}

int __wrap_fgetc(FILE *fp) {
    FIL *fil = file_to_fil(fp);
    UINT br;
    FRESULT fr;
    unsigned char c;
    
    fr = f_read(fil, &c, 1, &br);
    if (fr != FR_OK || br == 0) return EOF;
    
    return (int)c;
}

size_t __wrap_fwrite(const void *ptr, size_t size, size_t nmemb, FILE *fp) {
    FIL *fil = file_to_fil(fp);
    UINT bw;
    FRESULT fr;
    
    fr = f_write(fil, ptr, size * nmemb, &bw);
    if (fr != FR_OK) return 0;
    
    return bw / size;
}

int __wrap_fseek(FILE *fp, long offset, int whence) {
    FIL *fil = file_to_fil(fp);
    FSIZE_t pos;
    
    switch (whence) {
        case SEEK_SET:
            pos = offset;
            break;
        case SEEK_CUR:
            pos = f_tell(fil) + offset;
            break;
        case SEEK_END:
            pos = f_size(fil) + offset;
            break;
        default:
            return -1;
    }
    
    return (f_lseek(fil, pos) == FR_OK) ? 0 : -1;
}

long __wrap_ftell(FILE *fp) {
    FIL *fil = file_to_fil(fp);
    return (long)f_tell(fil);
}

int __wrap_remove(const char *filename) {
    FRESULT fr = f_unlink(filename);
    return (fr == FR_OK) ? 0 : -1;
}

int __wrap_rename(const char *oldname, const char *newname) {
    FRESULT fr = f_rename(oldname, newname);
    return (fr == FR_OK) ? 0 : -1;
}

// Create directory using FatFS
int fatfs_mkdir(const char *path) {
    FRESULT fr = f_mkdir(path);
    return (fr == FR_OK || fr == FR_EXIST) ? 0 : -1;
}

// access() - check file existence using FatFS

int __wrap_access(const char *pathname, int mode) {
    (void)mode;
    pathname = resolve_path(pathname);
    if (!pathname[0]) return -1;
    FILINFO fno;
    FRESULT fr = f_stat(pathname, &fno);
    if (fr != FR_OK) {
        // Try case variations
        char buf[64];
        int len = strlen(pathname);
        if (len < (int)sizeof(buf)) {
            // Try uppercase
            for (int i = 0; i <= len; i++) buf[i] = (pathname[i] >= 'a' && pathname[i] <= 'z') ? pathname[i] - 32 : pathname[i];
            fr = f_stat(buf, &fno);
            if (fr != FR_OK) {
                // Try lowercase
                for (int i = 0; i <= len; i++) buf[i] = (pathname[i] >= 'A' && pathname[i] <= 'Z') ? pathname[i] + 32 : pathname[i];
                fr = f_stat(buf, &fno);
            }
        }
    }
    return (fr == FR_OK) ? 0 : -1;
}

// stat() - get file info using FatFS
int __wrap_stat(const char *pathname, struct stat *buf) {
    pathname = resolve_path(pathname);
    FILINFO fno;
    FRESULT fr = f_stat(pathname, &fno);
    if (fr != FR_OK) {
        errno = ENOENT;
        return -1;
    }
    if (buf) {
        memset(buf, 0, sizeof(*buf));
        buf->st_size = fno.fsize;
        buf->st_mode = (fno.fattrib & AM_DIR) ? S_IFDIR : S_IFREG;
    }
    return 0;
}

// fstat() - get file info from an open FatFS fd
int __wrap_fstat(int fd, struct stat *buf) {
    int idx = fd_to_handle(fd);
    if (idx < 0) {
        errno = EBADF;
        return -1;
    }
    if (buf) {
        memset(buf, 0, sizeof(*buf));
        buf->st_size = f_size(&file_handles[idx].fil);
        buf->st_mode = S_IFREG;
    }
    return 0;
}

// ============= malloc/free wrappers - SRAM with PSRAM fallback =============

extern void *__real_malloc(size_t size);
extern void __real_free(void *ptr);
extern void *__real_calloc(size_t nmemb, size_t size);
extern void *__real_realloc(void *ptr, size_t size);

// Large allocations that fail in SRAM spill to PSRAM.
// Small allocations stay in SRAM where free/realloc work properly.
#define PSRAM_SPILL_THRESHOLD 0

// Allocations >= this size skip SRAM entirely and go straight to PSRAM.
// Set just above the 128 KB cSurface buffer so the most-used game surface
// (mSurface) lands in SRAM where blits/memcpys are 5-10x faster, while
// larger asset caches (e.g., 600+ KB tile data) jump straight to PSRAM
// without first fragmenting the SRAM heap.
#define PSRAM_DIRECT_THRESHOLD (200 * 1024)

void *__wrap_malloc(size_t size) {
    if (size >= PSRAM_DIRECT_THRESHOLD) {
        return psram_malloc(size);
    }
    void *p = __real_malloc(size);
    if (!p && size >= PSRAM_SPILL_THRESHOLD) {
        printf("[malloc] SRAM fail size=%lu caller=%p\n",
               (unsigned long)size, __builtin_return_address(0));
        p = psram_malloc(size);
    }
    return p;
}

void __wrap_free(void *ptr) {
    if (is_psram_addr(ptr)) {
        psram_free(ptr);
        return;
    }
    __real_free(ptr);
}

void *__wrap_calloc(size_t nmemb, size_t size) {
    size_t total = nmemb * size;
    if (total >= PSRAM_DIRECT_THRESHOLD) {
        void *p = psram_malloc(total);
        if (p) memset(p, 0, total);
        return p;
    }
    void *p = __real_calloc(nmemb, size);
    if (!p && total >= PSRAM_SPILL_THRESHOLD) {
         printf("[calloc] SRAM fail nmemb=%lu size=%lu total=%lu caller=%p\n",
               (unsigned long)nmemb, (unsigned long)size, (unsigned long)total,
             __builtin_return_address(0));
        p = psram_malloc(total);
        if (p) memset(p, 0, total);
    }
    return p;
}

void *__wrap_realloc(void *ptr, size_t size) {
    if (is_psram_addr(ptr)) {
        return psram_realloc(ptr, size);
    }
    void *p = __real_realloc(ptr, size);
    if (!p && size > 0) {
         printf("[realloc] SRAM fail ptr=%p size=%lu caller=%p\n",
             ptr, (unsigned long)size, __builtin_return_address(0));
        p = psram_malloc(size);
        if (p && ptr) {
            memcpy(p, ptr, size);
            __real_free(ptr);
        }
    }
    return p;
}

// Initialize file handles
void stdio_fatfs_init(void) {
    for (int i = 0; i < MAX_OPEN_FILES; i++) {
        file_handles[i].in_use = 0;
        file_handles[i].is_posix = 0;
    }
}
