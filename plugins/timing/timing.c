#ifdef BLUE_FLAME_TIMING_HOST_TEST
#include "host_psp.h"
#else
#include <pspkernel.h>
#include <pspsysmem_kernel.h>
#include <pspsdk.h>
#include <psploadcore.h>
#include <psputilsforkernel.h>
#include <pspsysevent.h>
#include "../../cxmb/upstream/inc_lib/systemctrl.h"
#endif
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "resume_preview.h"
#include "trace_core.h"
#include "wake_probe.h"

PSP_MODULE_INFO("BlueFlameTiming", 0x1000, 1, 0);
PSP_MAIN_THREAD_ATTR(0);

#define THEME_DATA "/vsh/resource/custom_theme.dat"
#define THEME_SIZE 157456
#define THEME_PATH "/PSP/THEME/BLUE_FLAME.ctf"
#define THEME_CONFIG "ms0:/SEPLUGINS/cxmb/conf.txt"
#define CXMB_LOG "/SEPLUGINS/cxmb/blue-flame-resume.log"
#define TIMING_LOG "ms0:/SEPLUGINS/blue-flame-timing.log"

static const unsigned char cxmb_thunk[] = {
#include "cxmb_thunk.inc"
};

extern const unsigned char wake_probe_begin[], wake_probe_end[], wake_probe_data[];
extern const unsigned char wake_probe_group[], wake_probe_queue[], wake_probe_frame[];
extern const unsigned char wake_probe_registry[], wake_probe_preview[], wake_probe_bind[];

static const char *const exact_mark_name[PROBE_MARK_COUNT] = {
    "xmb-group-enter", "xmb-group-return", "xmb-queue-enter", "xmb-queue-return",
    "xmb-frame-enter", "xmb-frame-return", "wallpaper-reg-enter", "wallpaper-reg-return",
    "wallpaper-preview-in", "wallpaper-preview-out", "wallpaper-bind-enter", "wallpaper-bind-return"
};

enum EventId {
    EV_WAKE, EV_FIRST_FRAME, EV_REGISTRY_START, EV_PREVIEW_START, EV_BIND, EV_PREVIEW_END,
    EV_INIT_START, EV_INIT_END, EV_RETRY_START, EV_RETRY_END,
    EV_STAT_START, EV_STAT_END, EV_OPEN_START, EV_OPEN_END, EV_SEEK_START, EV_SEEK_END,
    EV_READ_START, EV_READ_END, EV_CLOSE_START, EV_CLOSE_END,
    EV_LOGGER_OPEN_START, EV_LOGGER_OPEN_END, EV_LOGGER_WRITE_START, EV_LOGGER_WRITE_END,
    EV_LOGGER_CLOSE_START, EV_LOGGER_CLOSE_END, EV_SYSTEM_RESUME, EV_INCOMPLETE,
    EV_CACHE_HIT, EV_CAPACITY_START, EV_CAPACITY_END
};

static const char *const event_name[] = {
    "groups-resumed", "first-ui-frame", "registry-start", "preview-enter",
    "texture-bind", "preview-return", "ms-init-enter", "ms-init-return",
    "ms-retry-enter", "ms-retry-return", "theme-stat-enter", "theme-stat-return",
    "theme-open-enter", "theme-open-return", "theme-seek-enter", "theme-seek-return",
    "theme-read-enter", "theme-read-return", "theme-close-enter", "theme-close-return",
    "cxmb-log-open-enter", "cxmb-log-open-return", "cxmb-log-write-enter",
    "cxmb-log-write-return", "cxmb-log-close-enter", "cxmb-log-close-return",
    "system-resume", "preview-unobserved", "theme-ram-hit",
    "ms-capacity-enter", "ms-capacity-return"
};

enum { RESOURCE_SLOTS = 4, FALLBACK_US = 8000000 };

static TraceBuffer trace;
static TraceEvent export_buffer[TRACE_CAPACITY];
static WakeCycle cycle;
static volatile const uint32_t *volatile cxmb_state;
static volatile uint32_t *volatile probe_state;
static uint32_t export_probe[PROBE_DATA_SIZE / 4];
static int probe_status;
static unsigned capacity_calls;
static volatile int running;
static volatile int active_calls;
static uint32_t call_number;
static uint32_t saved;
static volatile int saved_wakes;
static int retry_status;
static int flash_status;
static int logger_status;
static volatile int observer_status;
static int system_event_status;
static volatile uint32_t system_epoch;
static volatile uint32_t system_time;
static SceUID worker = -1;

static PspIoDrvFuncs *flash;
static PspIoDrvFuncs *fat;
typedef struct {
    PspIoDrvFileArg *arg;
    void *handle;
} ThemeFile;
static ThemeFile theme_files[RESOURCE_SLOTS];
static PspIoDrvFileArg *logger_file;

typedef struct {
    PspIoDrvFileArg *owner;
    int offset;
} CachedFile;
static CachedFile cached_files[RESOURCE_SLOTS];
static unsigned char theme_data[THEME_SIZE] __attribute__((aligned(64)));
static volatile int cache_status;
static int cache_io_result;

static int (*flash_stat)(PspIoDrvFileArg *, const char *, SceIoStat *);
static int (*flash_open)(PspIoDrvFileArg *, char *, int, SceMode);
static SceOff (*flash_seek)(PspIoDrvFileArg *, SceOff, int);
static int (*flash_read)(PspIoDrvFileArg *, char *, int);
static int (*flash_close)(PspIoDrvFileArg *);
static int (*flash_ioctl)(PspIoDrvFileArg *, unsigned int, void *, int, void *, int);
static int (*flash_unk21)(PspIoDrvFileArg *);
static int (*fat_open)(PspIoDrvFileArg *, char *, int, SceMode);
static int (*fat_write)(PspIoDrvFileArg *, const char *, int);
static int (*fat_close)(PspIoDrvFileArg *);
static int (*fat_devctl)(PspIoDrvFileArg *, const char *, unsigned int, void *, int, void *, int);

static volatile uint32_t *init_site;
static volatile uint32_t *retry_site;
static uint32_t init_word;
static uint32_t retry_word;
static int (*ms_init)(int);
static int (*ms_delay)(uint32_t);

static uint32_t now_us(void)
{
    return sceKernelGetSystemTimeLow();
}

static void record_at(uint32_t now, enum EventId event, int result, uint32_t detail)
{
    int intr = sceKernelCpuSuspendIntr();
    add_event(&trace, (TraceEvent){ now, event, result, detail });
    sceKernelCpuResumeIntr(intr);
}

static int watched(void);

static int resume_event(int id, char *name, void *param, int *result)
{
    (void)name;
    (void)param;
    (void)result;
    if (id == 0x00400000 && watched()) {
        int intr = sceKernelCpuSuspendIntr();
        system_time = now_us();
        ++system_epoch;
        volatile uint32_t *probe = probe_state;
        if (probe) {
            capacity_calls = 0;
            probe[PROBE_FOCUS_COUNT / 4] = 0;
            probe[PROBE_FOCUS_BASE / 4] = probe[PROBE_FOCUS / 4];
            for (int i = 0; i < PROBE_MARK_COUNT; ++i)
                probe[PROBE_MARK_BASE / 4 + i] = 0;
            probe[PROBE_ACTIVE / 4] = system_epoch;
        }
        add_event(&trace, (TraceEvent){ system_time, EV_SYSTEM_RESUME, 0, system_epoch });
        sceKernelCpuResumeIntr(intr);
    }
    return 0;
}

static PspSysEventHandler wake_handler = {
    .size = sizeof(PspSysEventHandler),
    .name = "BlueFlameTiming",
    .type_mask = 0x00ff0000,
    .handler = resume_event
};

static uint32_t begin_call(enum EventId event, int argument)
{
    int intr = sceKernelCpuSuspendIntr();
    ++active_calls;
    uint32_t id = ++call_number;
    if (!id)
        id = ++call_number;
    add_event(&trace, (TraceEvent){ now_us(), event, argument, id });
    sceKernelCpuResumeIntr(intr);
    return id;
}

static void finish_call(enum EventId start, uint32_t id, int result)
{
    int intr = sceKernelCpuSuspendIntr();
    add_event(&trace, (TraceEvent){ now_us(), start + 1, result, id });
    --active_calls;
    sceKernelCpuResumeIntr(intr);
}

static int watched(void)
{
    return running && saved_wakes < MAX_WAKES;
}

static int is_theme(PspIoDrvFileArg *arg, const char *file)
{
    return arg->fs_num == 0 && file && !strcmp(file, THEME_DATA);
}

static int tracked(PspIoDrvFileArg *arg)
{
    int intr = sceKernelCpuSuspendIntr();
    int result = 0;
    for (int slot = 0; slot < RESOURCE_SLOTS; ++slot)
        result |= theme_files[slot].arg &&
            (theme_files[slot].arg == arg || (arg->arg && theme_files[slot].handle == arg->arg));
    sceKernelCpuResumeIntr(intr);
    return result;
}

static void track(PspIoDrvFileArg *arg)
{
    int intr = sceKernelCpuSuspendIntr();
    int empty = -1;
    for (int slot = 0; slot < RESOURCE_SLOTS; ++slot) {
        if (theme_files[slot].arg == arg) {
            theme_files[slot].handle = arg->arg;
            goto done;
        }
        if (!theme_files[slot].arg && empty < 0)
            empty = slot;
    }
    if (empty >= 0)
        theme_files[empty] = (ThemeFile){ arg, arg->arg };
done:
    sceKernelCpuResumeIntr(intr);
}

static void forget(PspIoDrvFileArg *arg)
{
    int intr = sceKernelCpuSuspendIntr();
    for (int slot = 0; slot < RESOURCE_SLOTS; ++slot) {
        if (theme_files[slot].arg == arg || (arg->arg && theme_files[slot].handle == arg->arg))
            theme_files[slot] = (ThemeFile){ 0 };
    }
    sceKernelCpuResumeIntr(intr);
}

/* Directory signatures distinguish the two validated layouts of custom_theme.dat. */
static int theme_data_offset(const uint32_t header[2])
{
    if (header[0] != 0xdead0660)
        return 0;
    switch (header[1]) {
    case 0x527131c7: return 4111890; /* Brightness and wake CTF. */
    case 0x1af170b5: return 4118826; /* ISO transition CTF. */
    default: return 0;
    }
}

/* Read the CTF directly at startup, independent of CXMB's flash redirection. */
static int preload_theme(void)
{
    static const char selected[] = THEME_PATH "\nms0";
    static const unsigned char expected[20] = {
        0x3b, 0x14, 0x80, 0xa9, 0x85, 0x3b, 0x11, 0x33, 0x57, 0xcd,
        0x4e, 0x3d, 0xa1, 0x05, 0x41, 0x1b, 0x2c, 0xa5, 0xee, 0x28
    };
    char conf[sizeof(selected)];
    SceUID fd = sceIoOpen(THEME_CONFIG, PSP_O_RDONLY, 0);
    cache_io_result = fd;
    if (fd < 0)
        return -1;
    cache_io_result = sceIoRead(fd, conf, sizeof(conf));
    int closed = sceIoClose(fd);
    if (cache_io_result != (int)sizeof(selected) - 1 ||
        memcmp(conf, selected, sizeof(selected) - 1))
        return -2;
    if (closed < 0) {
        cache_io_result = closed;
        return -3;
    }
    fd = sceIoOpen("ms0:" THEME_PATH, PSP_O_RDONLY, 0);
    cache_io_result = fd;
    if (fd < 0)
        return -4;
    SceOff pos = sceIoLseek(fd, 0x10, PSP_SEEK_SET);
    if (pos != 0x10) {
        cache_io_result = (int)pos;
        sceIoClose(fd);
        return -5;
    }
    uint32_t header[2];
    cache_io_result = sceIoRead(fd, header, sizeof(header));
    int offset = cache_io_result == sizeof(header) ? theme_data_offset(header) : 0;
    if (!offset) {
        sceIoClose(fd);
        return -9;
    }
    pos = sceIoLseek(fd, offset, PSP_SEEK_SET);
    if (pos != offset) {
        cache_io_result = (int)pos;
        sceIoClose(fd);
        return -5;
    }
    for (int total = 0; total < THEME_SIZE; ) {
        int request = THEME_SIZE - total;
        if (request > 16384)
            request = 16384;
        int received = sceIoRead(fd, theme_data + total, request);
        if (received <= 0 || received > request) {
            cache_io_result = received;
            sceIoClose(fd);
            return -6;
        }
        total += received;
    }
    cache_io_result = sceIoClose(fd);
    if (cache_io_result < 0)
        return -7;
    unsigned char digest[20];
    cache_io_result = sceKernelUtilsSha1Digest(theme_data, THEME_SIZE, digest);
    if (cache_io_result < 0 || memcmp(digest, expected, sizeof(digest)))
        return -8;
    cache_io_result = THEME_SIZE;
    return 1;
}

static int open_cached(PspIoDrvFileArg *arg, int flags)
{
    const volatile uint32_t *s = cxmb_state;
    if (cache_status != 1 || !s || flags != PSP_O_RDONLY)
        return 0;
    int intr = sceKernelCpuSuspendIntr();
    uint32_t wake = s[PREVIEW_WAKE / 4];
    int opened = 0;
    if (wake && s[PREVIEW_REFRESHING / 4] == wake && s[PREVIEW_MODE / 4] == 2) {
        for (int i = 0; i < RESOURCE_SLOTS; ++i) {
            CachedFile *entry = &cached_files[i];
            if (!entry->owner) {
                *entry = (CachedFile){ arg, 0 };
                arg->arg = entry;
                opened = 1;
                break;
            }
        }
    }
    sceKernelCpuResumeIntr(intr);
    return opened;
}

static CachedFile *cached_file(PspIoDrvFileArg *arg)
{
    for (int i = 0; i < RESOURCE_SLOTS; ++i) {
        CachedFile *entry = &cached_files[i];
        if (arg->arg == entry && entry->owner)
            return entry;
    }
    return NULL;
}

static SceOff seek_cached(CachedFile *entry, SceOff offset, int whence)
{
    int base;
    switch (whence) {
        case PSP_SEEK_SET: base = 0; break;
        case PSP_SEEK_CUR: base = entry->offset; break;
        case PSP_SEEK_END: base = THEME_SIZE; break;
        default: return (int)0x80010016; /* EINVAL */
    }
    /* CXMB clamps redirected seeks to the bounds of the CTF entry. */
    if (offset < -base)
        offset = -base;
    if (offset > THEME_SIZE - base)
        offset = THEME_SIZE - base;
    entry->offset = base + (int)offset;
    return entry->offset;
}

static int read_cached(CachedFile *entry, char *data, int size)
{
    if (size < 0)
        return (int)0x80010016; /* EINVAL */
    int remaining = THEME_SIZE - entry->offset;
    if (size > remaining)
        size = remaining;
    if (size)
        memcpy(data, theme_data + entry->offset, size);
    entry->offset += size;
    return size;
}

static int close_cached(PspIoDrvFileArg *arg, CachedFile *entry)
{
    int intr = sceKernelCpuSuspendIntr();
    entry->owner->arg = NULL;
    arg->arg = NULL;
    entry->owner = NULL;
    sceKernelCpuResumeIntr(intr);
    return 0;
}

static int cached_ioctl(PspIoDrvFileArg *arg, unsigned int cmd, void *indata, int inlen,
    void *outdata, int outlen)
{
    if (cached_file(arg))
        return (int)0x80010019; /* ENOTTY */
    return flash_ioctl(arg, cmd, indata, inlen, outdata, outlen);
}

static int cached_unk21(PspIoDrvFileArg *arg)
{
    return cached_file(arg) ? 0 : flash_unk21(arg);
}

static int timed_stat(PspIoDrvFileArg *arg, const char *file, SceIoStat *stat)
{
    if (!watched() || !is_theme(arg, file))
        return flash_stat(arg, file, stat);
    uint32_t id = begin_call(EV_STAT_START, 0);
    int result = flash_stat(arg, file, stat);
    finish_call(EV_STAT_START, id, result);
    return result;
}

static int timed_open(PspIoDrvFileArg *arg, char *file, int flags, SceMode mode)
{
    if (!is_theme(arg, file))
        return flash_open(arg, file, flags, mode);
    uint32_t id = watched() ? begin_call(EV_OPEN_START, flags) : 0;
    int cached = open_cached(arg, flags);
    int result = cached ? 0 : flash_open(arg, file, flags, mode);
    if (result >= 0)
        track(arg);
    if (id && cached)
        record_at(now_us(), EV_CACHE_HIT, THEME_SIZE, id);
    if (id)
        finish_call(EV_OPEN_START, id, result);
    return result;
}

static SceOff timed_seek(PspIoDrvFileArg *arg, SceOff offset, int whence)
{
    CachedFile *entry = cached_file(arg);
    uint32_t id = watched() && (entry || tracked(arg)) ?
        begin_call(EV_SEEK_START, (int)offset) : 0;
    SceOff result = entry ? seek_cached(entry, offset, whence) : flash_seek(arg, offset, whence);
    if (id)
        finish_call(EV_SEEK_START, id, (int)result);
    return result;
}

static int timed_read(PspIoDrvFileArg *arg, char *data, int size)
{
    CachedFile *entry = cached_file(arg);
    uint32_t id = watched() && (entry || tracked(arg)) ? begin_call(EV_READ_START, size) : 0;
    int result = entry ? read_cached(entry, data, size) : flash_read(arg, data, size);
    if (id)
        finish_call(EV_READ_START, id, result);
    return result;
}

static int timed_close(PspIoDrvFileArg *arg)
{
    CachedFile *entry = cached_file(arg);
    if (!entry && !tracked(arg))
        return flash_close(arg);
    forget(arg);
    uint32_t id = watched() ? begin_call(EV_CLOSE_START, 0) : 0;
    int result = entry ? close_cached(arg, entry) : flash_close(arg);
    if (id)
        finish_call(EV_CLOSE_START, id, result);
    return result;
}

static int timed_log_open(PspIoDrvFileArg *arg, char *file, int flags, SceMode mode)
{
    if (!watched() || !file || strcmp(file, CXMB_LOG))
        return fat_open(arg, file, flags, mode);
    uint32_t id = begin_call(EV_LOGGER_OPEN_START, flags);
    int result = fat_open(arg, file, flags, mode);
    if (result >= 0)
        logger_file = arg;
    finish_call(EV_LOGGER_OPEN_START, id, result);
    return result;
}

static int timed_log_write(PspIoDrvFileArg *arg, const char *data, int size)
{
    if (!watched() || logger_file != arg)
        return fat_write(arg, data, size);
    uint32_t id = begin_call(EV_LOGGER_WRITE_START, size);
    int result = fat_write(arg, data, size);
    finish_call(EV_LOGGER_WRITE_START, id, result);
    return result;
}

static int timed_log_close(PspIoDrvFileArg *arg)
{
    if (logger_file != arg)
        return fat_close(arg);
    logger_file = NULL;
    uint32_t id = watched() ? begin_call(EV_LOGGER_CLOSE_START, 0) : 0;
    int result = fat_close(arg);
    if (id)
        finish_call(EV_LOGGER_CLOSE_START, id, result);
    return result;
}

static int timed_devctl(PspIoDrvFileArg *arg, const char *device, unsigned int cmd,
    void *in, int inlen, void *out, int outlen)
{
    volatile uint32_t *probe = probe_state;
    uint32_t id = 0;
    if (cmd == 0x02425818 && probe && probe[PROBE_ACTIVE / 4] && watched()) {
        int intr = sceKernelCpuSuspendIntr();
        if (capacity_calls < 16) {
            ++capacity_calls;
            id = begin_call(EV_CAPACITY_START, cmd);
        }
        sceKernelCpuResumeIntr(intr);
    }
    int result = fat_devctl(arg, device, cmd, in, inlen, out, outlen);
    if (id)
        finish_call(EV_CAPACITY_START, id, result);
    return result;
}

static int timed_ms_init(int slot)
{
    if (!watched())
        return ms_init(slot);
    uint32_t id = begin_call(EV_INIT_START, slot);
    int result = ms_init(slot);
    finish_call(EV_INIT_START, id, result);
    return result;
}

static int timed_ms_retry(uint32_t delay)
{
    if (!watched())
        return ms_delay(delay);
    uint32_t id = begin_call(EV_RETRY_START, delay);
    int result = ms_delay(delay);
    finish_call(EV_RETRY_START, id, result);
    return result;
}

static uint32_t jal(uintptr_t address)
{
    return 0x0c000000 | ((address >> 2) & 0x03ffffff);
}

static int in_module(const SceModule *module, uintptr_t address)
{
    return (uint32_t)((address & 0x1fffffff) - (module->text_addr & 0x1fffffff))
        < module->text_size;
}

static int attach_flash(SceModule *cxmb)
{
    PspIoDrv *drv = sctrlHENFindDriver("flashfat");
    if (!drv || !drv->funcs)
        return -1;
    PspIoDrvFuncs *funcs = drv->funcs;
    if (!in_module(cxmb, (uintptr_t)funcs->IoGetstat) ||
        !in_module(cxmb, (uintptr_t)funcs->IoOpen) ||
        !in_module(cxmb, (uintptr_t)funcs->IoLseek) ||
        !in_module(cxmb, (uintptr_t)funcs->IoRead) ||
        !in_module(cxmb, (uintptr_t)funcs->IoClose) ||
        !in_module(cxmb, (uintptr_t)funcs->IoIoctl))
        return -2;

    int intr = sceKernelCpuSuspendIntr();
    flash = funcs;
    flash_stat = funcs->IoGetstat;
    flash_open = funcs->IoOpen;
    flash_seek = funcs->IoLseek;
    flash_read = funcs->IoRead;
    flash_close = funcs->IoClose;
    flash_ioctl = funcs->IoIoctl;
    flash_unk21 = funcs->IoUnk21;
    funcs->IoGetstat = timed_stat;
    funcs->IoOpen = timed_open;
    funcs->IoLseek = timed_seek;
    funcs->IoRead = timed_read;
    funcs->IoClose = timed_close;
    funcs->IoIoctl = cached_ioctl;
    if (flash_unk21)
        funcs->IoUnk21 = cached_unk21;
    sceKernelCpuResumeIntr(intr);
    return 0;
}

static int attach_logger(SceModule *cxmb)
{
    PspIoDrv *drv = sctrlHENFindDriver("fatms");
    if (!drv || !drv->funcs || !in_module(cxmb, (uintptr_t)drv->funcs->IoOpen) ||
        !drv->funcs->IoWrite || !drv->funcs->IoClose)
        return -1;

    int intr = sceKernelCpuSuspendIntr();
    fat = drv->funcs;
    fat_open = fat->IoOpen;
    fat_write = fat->IoWrite;
    fat_close = fat->IoClose;
    fat_devctl = fat->IoDevctl;
    fat->IoOpen = timed_log_open;
    fat->IoWrite = timed_log_write;
    fat->IoClose = timed_log_close;
    if (fat_devctl)
        fat->IoDevctl = timed_devctl;
    sceKernelCpuResumeIntr(intr);
    return 0;
}

static int attach_retry(void)
{
    SceModule *ms = sceKernelFindModuleByName("sceMSstor_Driver");
    if (!ms || ms->segmentsize[0] <= 0xe2d4)
        return -1;
    uintptr_t base = ms->text_addr;
    volatile uint32_t *text = (volatile uint32_t *)base;
    if (text[0xa5a8 / 4] != jal(base + 0xa608) || text[0xa5ac / 4] != 0x02202021 ||
        text[0xa654 / 4] != 0x2411001e || text[0xa67c / 4] != 0x348486a0 ||
        text[0xa690 / 4] != jal(base + 0xe2d4) || text[0xa694 / 4] != 0)
        return -2;
    if ((((uintptr_t)timed_ms_init ^ base) | ((uintptr_t)timed_ms_retry ^ base)) & 0xf0000000)
        return -3;

    int intr = sceKernelCpuSuspendIntr();
    init_site = &text[0xa5a8 / 4];
    retry_site = &text[0xa690 / 4];
    init_word = *init_site;
    retry_word = *retry_site;
    ms_init = (void *)(base + 0xa608);
    ms_delay = (void *)(base + 0xe2d4);
    *init_site = jal((uintptr_t)timed_ms_init);
    *retry_site = jal((uintptr_t)timed_ms_retry);
    sceKernelDcacheWritebackInvalidateAll();
    sceKernelIcacheInvalidateAll();
    sceKernelCpuResumeIntr(intr);
    return 0;
}

static const volatile uint32_t *find_cxmb_state(void)
{
    SceModule *paf = sceKernelFindModuleByName("scePaf_Module");
    SceModule *vsh = sceKernelFindModuleByName("vsh_module");
    if (!paf || !vsh) {
        observer_status = -1;
        return NULL;
    }
    if (paf->segmentsize[0] <= 0xe3178 || vsh->segmentsize[0] <= 0x329e8) {
        observer_status = -2;
        return NULL;
    }

    uintptr_t site = paf->text_addr + 0xe3174;
    uint32_t instruction = *(const uint32_t *)site;
    if (instruction >> 26 != 3) {
        observer_status = -3;
        return NULL;
    }
    uintptr_t frame = (site & 0xf0000000) | ((instruction & 0x03ffffff) << 2);
    uintptr_t base = frame - 0x40;
    if (base < 0x08800000 || base > 0x0c000000 - sizeof(cxmb_thunk) - PREVIEW_STATE_SIZE) {
        observer_status = -4;
        return NULL;
    }
    if (memcmp((const void *)base, cxmb_thunk, sizeof(cxmb_thunk))) {
        observer_status = -5;
        return NULL;
    }
    const volatile uint32_t *state = (const volatile uint32_t *)(base + sizeof(cxmb_thunk));
    if (state[PREVIEW_NATIVE / 4] != vsh->text_addr + 0x329e8 ||
        state[PREVIEW_FRAME_UPDATE / 4] != paf->text_addr + 0xdaea8 ||
        state[PREVIEW_GROUP_RESUME / 4] != vsh->text_addr + 0x3f118) {
        observer_status = -6;
        return NULL;
    }
    observer_status = 1;
    return state;
}

static void install_probe(const volatile uint32_t *state)
{
    SceModule *vsh = sceKernelFindModuleByName("vsh_module");
    SceModule *paf = sceKernelFindModuleByName("scePaf_Module");
    if (!vsh || !paf || vsh->segmentsize[0] < 0x3ee70 || paf->segmentsize[0] < 0xe317c) {
        probe_status = -1;
        return;
    }
    uintptr_t v = vsh->text_addr, p = paf->text_addr;
    uintptr_t old_blob = (uintptr_t)state - sizeof(cxmb_thunk);
    volatile uint32_t *queue = (void *)(p + 0xe3138);
    volatile uint32_t *bind = (void *)(v + 0x322bc);
    const uint32_t queue_word = jal(p + 0xdaa88);
    const uint32_t bind_word = jal(old_blob + 0x194);
    const uint32_t *clock = (void *)(v + 0x3ee68);
    uintptr_t root = v + 0x5b84c;
    const uint32_t *root_ref = (void *)(v + 0x166f0);
    uint32_t root_hi = 0x3c110000 | (((root + 0x8000) >> 16) & 0xffff);
    uint32_t root_lo = 0x8e240000 | (root & 0xffff);
    if (queue[0] != queue_word || queue[1] != 0x26100001 ||
        bind[0] != bind_word || bind[1] != 0x00003021 ||
        root_ref[0] != root_hi || root_ref[1] != root_lo ||
        *(const uint32_t *)(v + 0x21664) != 0x8c840a6c ||
        state[PREVIEW_REG_OPEN / 4] != v + 0x3fc20 ||
        !((clock[0] == 0x03e00008 && (clock[1] & 0xfc00003f) == 12 && clock[1] != 12) ||
          ((clock[0] & 0xfc000000) == 0x08000000 && !clock[1]))) {
        probe_status = -2;
        return;
    }

    size_t bytes = wake_probe_end - wake_probe_begin;
    SceUID ram = sceKernelAllocPartitionMemory(2, "blue_flame_probe", PSP_SMEM_Low, bytes, NULL);
    if (ram < 0) {
        probe_status = ram;
        return;
    }
    unsigned char *code = sceKernelGetBlockHeadAddr(ram);
    uintptr_t addr = (uintptr_t)code;
    if (!code || ((addr ^ v) & 0xf0000000) || ((addr ^ p) & 0xf0000000)) {
        sceKernelFreePartitionMemory(ram);
        probe_status = -3;
        return;
    }
    memcpy(code, wake_probe_begin, bytes);
    volatile uint32_t *probe = (void *)(code + (wake_probe_data - wake_probe_begin));
    probe[PROBE_CLOCK / 4] = (uintptr_t)clock;
    probe[PROBE_GROUP / 4] = state[PREVIEW_GROUP_RESUME / 4];
    probe[PROBE_QUEUE / 4] = p + 0xdaa88;
    probe[PROBE_FRAME / 4] = state[PREVIEW_FRAME_UPDATE / 4];
    probe[PROBE_REGISTRY / 4] = state[PREVIEW_REG_OPEN / 4];
    probe[PROBE_PREVIEW / 4] = state[PREVIEW_NATIVE / 4];
    probe[PROBE_BIND / 4] = old_blob + 0x194;
    probe[PROBE_MENU_ROOT / 4] = root;
    probe[PROBE_FOCUS / 4] = UINT32_MAX;
    probe[PROBE_FOCUS_BASE / 4] = UINT32_MAX;

    volatile uint32_t *hooks = (volatile uint32_t *)state;
    int intr = sceKernelCpuSuspendIntr();
    if (*queue != queue_word || *bind != bind_word ||
        hooks[PREVIEW_GROUP_RESUME / 4] != probe[PROBE_GROUP / 4] ||
        hooks[PREVIEW_FRAME_UPDATE / 4] != probe[PROBE_FRAME / 4] ||
        hooks[PREVIEW_REG_OPEN / 4] != probe[PROBE_REGISTRY / 4] ||
        hooks[PREVIEW_NATIVE / 4] != probe[PROBE_PREVIEW / 4]) {
        sceKernelCpuResumeIntr(intr);
        sceKernelFreePartitionMemory(ram);
        probe_status = -2;
        return;
    }
    hooks[PREVIEW_GROUP_RESUME / 4] = addr + (wake_probe_group - wake_probe_begin);
    hooks[PREVIEW_FRAME_UPDATE / 4] = addr + (wake_probe_frame - wake_probe_begin);
    hooks[PREVIEW_REG_OPEN / 4] = addr + (wake_probe_registry - wake_probe_begin);
    hooks[PREVIEW_NATIVE / 4] = addr + (wake_probe_preview - wake_probe_begin);
    *queue = jal(addr + (wake_probe_queue - wake_probe_begin));
    *bind = jal(addr + (wake_probe_bind - wake_probe_begin));
    probe_state = probe;
    probe_status = 1;
    sceKernelDcacheWritebackInvalidateAll();
    sceKernelIcacheInvalidateAll();
    sceKernelCpuResumeIntr(intr);
}

static unsigned int hook_mask(void)
{
    unsigned int mask = 0;
    if (flash) {
        mask |= (flash->IoGetstat == timed_stat) << 0;
        mask |= (flash->IoOpen == timed_open) << 1;
        mask |= (flash->IoLseek == timed_seek) << 2;
        mask |= (flash->IoRead == timed_read) << 3;
        mask |= (flash->IoClose == timed_close) << 4;
        mask |= (flash->IoIoctl == cached_ioctl) << 10;
    }
    if (fat) {
        mask |= (fat->IoOpen == timed_log_open) << 5;
        mask |= (fat->IoWrite == timed_log_write) << 6;
        mask |= (fat->IoClose == timed_log_close) << 7;
        mask |= (fat->IoDevctl == timed_devctl) << 11;
    }
    if (init_site && *init_site == jal((uintptr_t)timed_ms_init))
        mask |= 1 << 8;
    if (retry_site && *retry_site == jal((uintptr_t)timed_ms_retry))
        mask |= 1 << 9;
    return mask;
}

static int write_line(SceUID fd, const char *line, int size)
{
    return sceIoWrite(fd, line, size) == size;
}

static int export_cycle(void)
{
    int intr = sceKernelCpuSuspendIntr();
    if (active_calls) {
        sceKernelCpuResumeIntr(intr);
        return 0;
    }
    uint32_t stop = trace.next;
    uint32_t first = first_available(&trace, saved);
    for (uint32_t i = first; i != stop; ++i)
        export_buffer[i - first] = trace.event[i % TRACE_CAPACITY];
    volatile uint32_t *probe = probe_state;
    for (unsigned i = 0; probe && i < sizeof(export_probe) / sizeof(*export_probe); ++i)
        export_probe[i] = probe[i];
    sceKernelCpuResumeIntr(intr);

    SceUID fd = sceIoOpen(TIMING_LOG, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_APPEND, 0666);
    if (fd < 0)
        return 0;
    char line[176];
    int length = snprintf(line, sizeof(line),
        "\nBFT5 wake=%u clock=%08x poll_gap_us=%u hooks=%03x flash=%d logger=%d ms=%d sys=%d observer=%d cache=%d probe=%d lost=%u\n",
        (unsigned)cycle.epoch, (unsigned)cycle.wake_at, (unsigned)cycle.max_poll,
        hook_mask(), flash_status, logger_status, retry_status,
        system_event_status, observer_status, cache_status, probe_status, (unsigned)(first - saved));
    int ok = write_line(fd, line, length);
    for (uint32_t i = 0; ok && i < stop - first; ++i) {
        TraceEvent event = export_buffer[i];
        int relative = (int32_t)(event.time - cycle.wake_at);
        if (relative < -EARLY_WINDOW_US)
            continue;
        length = snprintf(line, sizeof(line), "%+9d %-22s result=%08x detail=%08x\n", relative,
            event_name[event.event], (unsigned)event.result, (unsigned)event.detail);
        ok = write_line(fd, line, length);
    }
    if (ok && probe && export_probe[PROBE_ACTIVE / 4]) {
        for (unsigned i = 0; ok && i < PROBE_MARK_COUNT; ++i) {
            uint32_t t = export_probe[PROBE_MARK_BASE / 4 + i];
            if (!t)
                continue;
            length = snprintf(line, sizeof(line), "%+9d %-22s exact=1\n",
                (int)(int32_t)(t - cycle.wake_at), exact_mark_name[i]);
            ok = write_line(fd, line, length);
        }
        uint32_t focus = export_probe[PROBE_FOCUS_BASE / 4];
        length = snprintf(line, sizeof(line), "%+9d xmb-focus-before       col=%02x row=%02x type=%04x\n",
            0, (unsigned)(focus >> 24), (unsigned)((focus >> 16) & 255), (unsigned)(focus & 65535));
        if (ok)
            ok = write_line(fd, line, length);
        unsigned n = export_probe[PROBE_FOCUS_COUNT / 4];
        for (unsigned i = 0; ok && i < n && i < PROBE_FOCUS_MAX; ++i) {
            uint32_t t = export_probe[PROBE_FOCUS_LOG / 4 + i * 2];
            focus = export_probe[PROBE_FOCUS_LOG / 4 + i * 2 + 1];
            length = snprintf(line, sizeof(line), "%+9d xmb-focus-change       col=%02x row=%02x type=%04x\n",
                (int)(int32_t)(t - cycle.wake_at), (unsigned)(focus >> 24),
                (unsigned)((focus >> 16) & 255), (unsigned)(focus & 65535));
            ok = write_line(fd, line, length);
        }
    }
    length = snprintf(line, sizeof(line), "END wake=%u\n", (unsigned)cycle.epoch);
    if (ok)
        ok = write_line(fd, line, length);
    int close_result = sceIoClose(fd);
    if (ok && close_result >= 0) {
        saved = stop;
        if (probe)
            probe[PROBE_ACTIVE / 4] = 0;
        return 1;
    }
    return 0;
}

static int timing_worker(SceSize arguments, void *argp)
{
    (void)arguments;
    (void)argp;
    uint32_t sequence = 0, seen_sys = 0, attach_time = 0;
    uint32_t seen_wake = 0, seen_frame = 0, seen_attempt = 0;
    uint32_t seen_preview = 0, seen_bind = 0, seen_finish = 0;
    while (running && saved_wakes < MAX_WAKES) {
        uint32_t now = now_us();
        if (!cxmb_state && now - attach_time >= 100000) {
            cxmb_state = find_cxmb_state();
            if (cxmb_state)
                install_probe(cxmb_state);
            attach_time = now;
        }
        int intr = sceKernelCpuSuspendIntr();
        now = now_us();
        const volatile uint32_t *s = cxmb_state;
        uint32_t sys = system_epoch;
        uint32_t sys_time = system_time;
        uint32_t wake = s ? s[PREVIEW_WAKE / 4] : 0;
        uint32_t frame = s ? s[PREVIEW_DEFERRED / 4] : 0;
        uint32_t attempt = s ? s[PREVIEW_ATTEMPTED / 4] : 0;
        uint32_t preview = s ? s[PREVIEW_INVOKED / 4] : 0;
        uint32_t bind = s ? s[PREVIEW_BOUND / 4] : 0;
        uint32_t finish = s ? s[PREVIEW_FINISHED / 4] : 0;
        uint32_t mode = s ? s[PREVIEW_MODE / 4] : 0;
        int result = s ? s[PREVIEW_RESULT / 4] : 0;
        sceKernelCpuResumeIntr(intr);
        if (sys != seen_sys) {
            seen_sys = sys;
            start_cycle(&cycle, ++sequence, sys_time);
        }
        if (wake != seen_wake) {
            seen_wake = wake;
            if (!cycle.epoch || cycle.finished)
                start_cycle(&cycle, ++sequence, now);
            record_at(now, EV_WAKE, 0, wake);
        }
        if (cycle.epoch && !cycle.finished)
            update_poll_gap(&cycle, now);
        if (frame != seen_frame) {
            seen_frame = frame;
            record_at(now, EV_FIRST_FRAME, 0, frame);
        }
        if (attempt != seen_attempt) {
            seen_attempt = attempt;
            record_at(now, EV_REGISTRY_START, 0, attempt);
        }
        if (preview != seen_preview) {
            seen_preview = preview;
            record_at(now, EV_PREVIEW_START, mode, preview);
        }
        if (bind != seen_bind) {
            seen_bind = bind;
            record_at(now, EV_BIND, mode, bind);
        }
        if (finish != seen_finish) {
            seen_finish = finish;
            record_at(now, EV_PREVIEW_END, result, finish);
            if (cycle.epoch && finish == seen_wake) {
                cycle.finished = 1;
                cycle.finished_at = now;
            }
        }
        int fallback = cycle.epoch && !cycle.finished && now - cycle.wake_at >= FALLBACK_US;
        if (fallback && !active_calls) {
            cycle.finished = 1;
            cycle.finished_at = now - SETTLE_US;
            record_at(now, EV_INCOMPLETE, observer_status, cycle.epoch);
        }
        if (ready_to_flush(&cycle, now) && export_cycle()) {
            ++saved_wakes;
            cycle.epoch = 0;
        }
        sceKernelDelayThread(POLL_US);
    }
    return 0;
}

/* ARK reloads VSH plugins with VSH. Keep callbacks resident until the reboot. */
int module_stop(SceSize arguments, void *argp)
{
    (void)arguments;
    (void)argp;
    return -1;
}

static void startup_log(const char *stage, int value)
{
    SceUID fd = sceIoOpen(TIMING_LOG, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_APPEND, 0666);
    if (fd < 0)
        return;
    char line[128];
    int size = snprintf(line, sizeof(line),
        "BFT5 startup %s=%08x flash=%d logger=%d ms=%d sys=%d cache=%d io=%08x\n",
        stage, (unsigned)value, flash_status, logger_status, retry_status, system_event_status,
        cache_status, (unsigned)cache_io_result);
    if (size > 0 && size < (int)sizeof(line))
        write_line(fd, line, size);
    sceIoClose(fd);
}

int module_start(SceSize arguments, void *argp)
{
    (void)arguments;
    (void)argp;
    int (*version)(void) = (void *)(uintptr_t)sctrlHENFindFunction(
        "sceSystemMemoryManager", "SysMemUserForUser", 0x3fc9ae6a);
    int sdk = version ? version() : -1;
    startup_log("devkit", sdk);
    if (sdk != 0x06060110)
        return -1;
    SceModule *cxmb = sceKernelFindModuleByName("cxmb");
    if (!cxmb) {
        startup_log("cxmb-lookup", -1);
        return -1;
    }

    worker = sceKernelCreateThread("bf_timing", timing_worker, 0x40, 0x1800, 0, NULL);
    if (worker < 0) {
        startup_log("worker-create", worker);
        return worker;
    }
    running = 1;
    int started = sceKernelStartThread(worker, 0, NULL);
    if (started < 0) {
        running = 0;
        sceKernelDeleteThread(worker);
        startup_log("worker-start", started);
        return started;
    }
    flash_status = attach_flash(cxmb);
    if (!flash_status)
        cache_status = preload_theme();
    logger_status = attach_logger(cxmb);
    retry_status = attach_retry();
    system_event_status = sceKernelRegisterSysEventHandler(&wake_handler);
    startup_log("hooks", hook_mask());
    return 0;
}
