#define BLUE_FLAME_TIMING_HOST_TEST
#include "timing.c"
#include <assert.h>
#include <CommonCrypto/CommonDigest.h>

static uint32_t time_now;
static uint32_t finish_time;
static uint32_t state[PREVIEW_STATE_SIZE / 4];
static int nosuspend;
static unsigned stage;
static int output_open;
static int fallback_case;
static char output[20000];
static size_t output_size;
static unsigned char fixture[THEME_SIZE];
static const char *config_path, *ctf_path;
static FILE *preload_file;
static int preload_reads, wrong_theme, short_ctf, failed_seek, bad_ctf, failed_close, bad_header;

int sceKernelCpuSuspendIntr(void) { return nosuspend++; }
void sceKernelCpuResumeIntr(int original) { assert(nosuspend-- == original + 1); }
uint32_t sceKernelGetSystemTimeLow(void) { return time_now; }
uintptr_t sctrlHENFindFunction(char *module, char *lib, uint32_t nid)
{
    (void)module; (void)lib; (void)nid; return 0;
}
int sceKernelRegisterSysEventHandler(PspSysEventHandler *handler)
{
    assert(handler->type_mask == 0x00ff0000); return 0;
}
SceModule *sceKernelFindModuleByName(const char *name) { (void)name; return NULL; }
PspIoDrv *sctrlHENFindDriver(char *name) { (void)name; return NULL; }
SceUID sceKernelAllocPartitionMemory(int p, const char *name, int type, SceSize size, void *addr)
{
    (void)p; (void)name; (void)type; (void)size; (void)addr;
    return -1;
}
void *sceKernelGetBlockHeadAddr(SceUID id) { (void)id; return NULL; }
int sceKernelFreePartitionMemory(SceUID id) { (void)id; return 0; }
void sceKernelDcacheWritebackInvalidateAll(void) {}
void sceKernelIcacheInvalidateAll(void) {}
int sceKernelCreateThread(const char *name, int (*fn)(SceSize, void *), int prio, int stack, int flags, void *opt)
{
    (void)name; (void)fn; (void)prio; (void)stack; (void)flags; (void)opt;
    return -1;
}
int sceKernelStartThread(SceUID tid, SceSize size, void *arg) { (void)tid; (void)size; (void)arg; return -1; }
int sceKernelDeleteThread(SceUID tid) { (void)tid; return 0; }

SceUID sceIoOpen(const char *name, int flags, SceMode mode)
{
    (void)mode;
    if (!strcmp(name, THEME_CONFIG) || !strcmp(name, "ms0:" THEME_PATH)) {
        assert(flags == PSP_O_RDONLY && !nosuspend);
        assert(!preload_file);
        int theme = !strcmp(name, "ms0:" THEME_PATH);
        preload_file = fopen(theme ? ctf_path : config_path, "rb");
        assert(preload_file);
        return theme ? 9 : 8;
    }
    assert(!strcmp(name, TIMING_LOG));
    assert(flags & PSP_O_APPEND);
    assert(time_now >= finish_time + (fallback_case ? FALLBACK_US : SETTLE_US) && !active_calls);
    assert(!nosuspend);
    ++output_open;
    return 7;
}
int sceIoClose(SceUID fd)
{
    assert(!nosuspend);
    if (fd == 7)
        return 0;
    assert((fd == 8 || fd == 9) && preload_file);
    assert(!fclose(preload_file));
    preload_file = NULL;
    return fd == 9 && failed_close ? -1 : 0;
}
int sceIoRead(SceUID fd, void *dst, int len)
{
    assert((fd == 8 || fd == 9) && preload_file && !nosuspend);
    int reading_header = fd == 9 && ftello(preload_file) == 0x10;
    if (fd == 9 && !reading_header && short_ctf)
        return 0;
    if (fd == 9 && len > 8192)
        len = 8192;
    int received = fread(dst, 1, len, preload_file);
    assert(!ferror(preload_file));
    if (received && ((fd == 8 && wrong_theme) || (fd == 9 && !reading_header && bad_ctf)))
        *(char *)dst ^= 1;
    if (received >= 8 && reading_header && bad_header)
        ((char *)dst)[4] ^= 1;
    ++preload_reads;
    return received;
}
SceOff sceIoLseek(SceUID fd, SceOff offset, int whence)
{
    assert(fd == 9 && preload_file && whence == PSP_SEEK_SET && !nosuspend);
    if (failed_seek)
        return -1;
    assert(!fseeko(preload_file, offset, SEEK_SET));
    return ftello(preload_file);
}
int sceKernelUtilsSha1Digest(unsigned char *data, unsigned int size, unsigned char *digest)
{
    return CC_SHA1(data, size, digest) ? 0 : -1;
}
int sceIoWrite(SceUID fd, const void *src, int len)
{
    assert(fd == 7 && !nosuspend && output_size + len < sizeof(output));
    memcpy(output + output_size, src, len);
    output_size += len;
    return len;
}

static int original_open(PspIoDrvFileArg *arg, char *file, int flags, SceMode mode)
{
    (void)file; (void)mode;
    assert(flags == 1 && !nosuspend);
    arg->arg = arg;
    time_now += 2500;
    return 0;
}
static int original_read(PspIoDrvFileArg *arg, char *buf, int len)
{
    (void)arg; (void)buf;
    assert(!nosuspend && active_calls);
    time_now += 2700000;
    assert(!export_cycle() && !output_open);
    return len;
}
static int original_close(PspIoDrvFileArg *arg)
{
    (void)arg;
    assert(!nosuspend);
    return 0;
}
static int original_delay(uint32_t usec)
{
    assert(usec == 100000 && active_calls == 2 && !nosuspend);
    time_now += usec;
    return 0;
}
static int original_init(int slot)
{
    assert(slot == 0 && active_calls == 1);
    assert(timed_ms_retry(100000) == 0);
    assert(timed_ms_retry(100000) == 0);
    return 23;
}

static void pause_then_read(void)
{
    PspIoDrvFileArg fd = { 0 };
    char buf[2];
    assert(timed_ms_init(0) == 23);
    uint32_t prev = trace.next;
    assert(!timed_open(&fd, "/vsh/other.dat", 1, 0) && trace.next == prev);
    assert(!timed_open(&fd, THEME_DATA, 1, 0));
    PspIoDrvFileArg alias = fd;
    assert(timed_read(&alias, buf, 2) == 2);
    assert(!timed_close(&alias) && !tracked(&fd));
    assert(!timed_log_open(&fd, CXMB_LOG, 1, 0));
    assert(timed_log_write(&fd, "x", 1) == 1);
    assert(!timed_log_close(&fd) && !logger_file);
}

static int original_write(PspIoDrvFileArg *arg, const char *data, int size)
{
    (void)arg; (void)data;
    assert(active_calls && !nosuspend);
    time_now += 10300;
    return size;
}

int sceKernelDelayThread(unsigned int delay)
{
    assert(delay == POLL_US && !nosuspend);
    time_now += delay;
    if (fallback_case) {
        if (stage == 0) {
            assert(!resume_event(0x1000d, NULL, NULL, NULL) && !system_epoch);
            assert(!resume_event(0x00400000, NULL, NULL, NULL) && system_epoch == 1);
            finish_time = system_time;
        } else if (stage == 1)
            pause_then_read();
        if (saved_wakes)
            running = 0;
        ++stage;
        return 0;
    }
    switch (stage++) {
        case 0: state[PREVIEW_WAKE / 4] = 1; break;
        case 1: state[PREVIEW_DEFERRED / 4] = 1; break;
        case 2: state[PREVIEW_ATTEMPTED / 4] = 1; break;
        case 3: state[PREVIEW_INVOKED / 4] = 1; state[PREVIEW_MODE / 4] = 2; break;
        case 4:
            pause_then_read();
            finish_time = time_now;
            state[PREVIEW_BOUND / 4] = 1;
            state[PREVIEW_FINISHED / 4] = 1;
            break;
        default:
            if (saved_wakes)
                running = 0;
    }
    return 0;
}

static int card_calls, card_offset, card_open_delay;

static int slow_card_open(PspIoDrvFileArg *arg, char *file, int flags, SceMode mode)
{
    (void)file; (void)flags; (void)mode;
    ++card_calls;
    card_offset = 0;
    arg->arg = arg;
    time_now += card_open_delay;
    return 0;
}

static int slow_card_read(PspIoDrvFileArg *arg, char *data, int len)
{
    assert(arg->arg == arg && card_offset + len <= THEME_SIZE);
    ++card_calls;
    memcpy(data, fixture + card_offset, len);
    card_offset += len;
    return len;
}

static SceOff slow_card_seek(PspIoDrvFileArg *arg, SceOff offset, int whence)
{
    assert(arg->arg == arg && whence == PSP_SEEK_SET);
    ++card_calls;
    card_offset = offset;
    return card_offset;
}

static int slow_card_close(PspIoDrvFileArg *arg)
{
    assert(arg->arg == arg);
    ++card_calls;
    arg->arg = NULL;
    return 0;
}

static int original_ioctl(PspIoDrvFileArg *arg, unsigned int cmd, void *in, int inlen,
    void *out, int outlen)
{
    (void)arg; (void)cmd; (void)in; (void)inlen; (void)out; (void)outlen;
    return 23;
}

static const struct { int offset, length; } replay[] = {
    { 0, 0x100 }, { -1, 0x20 }, { 0x120, 0x20 }, { 0xc4b8, 0x20 }, { 0xc4d8, 0x1a238 }
};

static void replay_preview(unsigned char *bytes)
{
    PspIoDrvFileArg fd = { 0 };
    assert(!timed_open(&fd, THEME_DATA, PSP_O_RDONLY, 0));
    for (size_t i = 0; i < sizeof(replay) / sizeof(*replay); ++i) {
        if (i && replay[i].offset >= 0)
            assert(timed_seek(&fd, replay[i].offset, PSP_SEEK_SET) == replay[i].offset);
        assert(timed_read(&fd, (char *)bytes, replay[i].length) == replay[i].length);
        bytes += replay[i].length;
    }
    assert(!timed_close(&fd));
}

static void verify_cache(const char *filename)
{
    FILE *fp = fopen(filename, "rb");
    assert(fp);
    assert(fread(fixture, 1, sizeof(fixture), fp) == THEME_SIZE && !fclose(fp));
    cache_status = preload_theme();
    assert(cache_status == 1 && preload_reads > 2 && !memcmp(theme_data, fixture, THEME_SIZE));
    wrong_theme = 1;
    assert(preload_theme() == -2);
    wrong_theme = 0;
    failed_seek = 1;
    assert(preload_theme() == -5 && cache_io_result == -1);
    failed_seek = 0;
    short_ctf = 1;
    assert(preload_theme() == -6 && cache_io_result == 0);
    short_ctf = 0;
    failed_close = 1;
    assert(preload_theme() == -7 && cache_io_result == -1);
    failed_close = 0;
    bad_ctf = 1;
    assert(preload_theme() == -8);
    bad_ctf = 0;
    bad_header = 1;
    assert(preload_theme() == -9);
    bad_header = 0;
    assert(preload_theme() == 1);

    cxmb_state = state;
    state[PREVIEW_WAKE / 4] = 7;
    state[PREVIEW_REFRESHING / 4] = 7;
    state[PREVIEW_MODE / 4] = 2;
    running = 1;
    saved_wakes = 0;
    flash_open = slow_card_open;
    flash_read = slow_card_read;
    flash_seek = slow_card_seek;
    flash_close = slow_card_close;
    flash_ioctl = original_ioctl;
    static unsigned char native[0x1a398], cached[sizeof(native)];
    const int slow_opens[] = { 2913634, 2935599, 2922144, 2889443, 2860832 };
    for (size_t i = 0; i < sizeof(slow_opens) / sizeof(*slow_opens); ++i) {
        const uint32_t start = time_now;
        card_open_delay = slow_opens[i];
        card_calls = 0;
        cache_status = -3;
        replay_preview(native);
        assert(time_now - start == (uint32_t)card_open_delay && card_calls == 10);
        const uint32_t after_native = time_now;
        const uint32_t next = trace.next;
        cache_status = 1;
        replay_preview(cached);
        assert(time_now == after_native && card_calls == 10);
        assert(!memcmp(native, cached, sizeof(native)));
        assert(trace.event[(next + 1) % TRACE_CAPACITY].event == EV_CACHE_HIT);
    }
    puts("PASS replay of actual PSP reads: same bytes, none of the five blocked card opens called");

    PspIoDrvFileArg files[RESOURCE_SLOTS + 1] = { 0 };
    char data[33];
    for (int i = 0; i < RESOURCE_SLOTS; ++i) {
        assert(!timed_open(&files[i], THEME_DATA, PSP_O_RDONLY, 0));
        assert(cached_file(&files[i]));
    }
    assert(!timed_open(&files[RESOURCE_SLOTS], THEME_DATA, PSP_O_RDONLY, 0));
    assert(!cached_file(&files[RESOURCE_SLOTS]));
    assert(cached_ioctl(&files[RESOURCE_SLOTS], 0, NULL, 0, NULL, 0) == 23);
    assert(!timed_close(&files[RESOURCE_SLOTS]));
    assert(cached_ioctl(&files[0], 0, NULL, 0, NULL, 0) == (int)0x80010019);
    assert(!cached_unk21(&files[0]));
    assert(timed_seek(&files[0], INT64_MIN, PSP_SEEK_SET) == 0);
    assert(timed_seek(&files[0], -7, PSP_SEEK_END) == THEME_SIZE - 7);
    assert(timed_read(&files[0], data, sizeof(data)) == 7);
    assert(!memcmp(data, fixture + THEME_SIZE - 7, 7));
    assert(timed_read(&files[0], data, sizeof(data)) == 0);
    assert(timed_seek(&files[0], INT64_MAX, PSP_SEEK_CUR) == THEME_SIZE);
    assert(timed_read(&files[1], data, sizeof(data)) == sizeof(data));
    assert(!memcmp(data, fixture, sizeof(data)));
    PspIoDrvFileArg alias = files[0];
    assert(!timed_close(&alias) && !cached_file(&files[0]));
    for (int i = 1; i < RESOURCE_SLOTS; ++i)
        assert(!timed_close(&files[i]));
    state[PREVIEW_MODE / 4] = 1;
    assert(!open_cached(&files[0], PSP_O_RDONLY));
    state[PREVIEW_MODE / 4] = 2;
    assert(!open_cached(&files[0], PSP_O_WRONLY));
    state[PREVIEW_REFRESHING / 4] = 6;
    assert(!open_cached(&files[0], PSP_O_RDONLY));
    state[PREVIEW_REFRESHING / 4] = 0;
    assert(!open_cached(&files[0], PSP_O_RDONLY));
    puts("PASS startup from the active card configuration and CTF, bad-data fallback, independent cursors and wake gate");
}

static int card_capacity(PspIoDrvFileArg *arg, const char *device, unsigned int cmd,
    void *in, int inlen, void *out, int outlen)
{
    (void)arg; (void)device; (void)cmd; (void)in; (void)inlen; (void)out; (void)outlen;
    ++card_calls;
    time_now += 2500;
    return 42;
}

static void verify_probe_export(void)
{
    static uint32_t user_probe[PROBE_DATA_SIZE / 4];
    probe_state = user_probe;
    probe_status = 1;
    user_probe[PROBE_FOCUS / 4] = 0x0502001c;
    trace = (TraceBuffer){0};
    saved = output_open = output_size = saved_wakes = 0;
    memset(output, 0, sizeof(output));
    fallback_case = 0;
    running = 1;
    assert(!resume_event(0x00400000, NULL, NULL, NULL));
    assert(user_probe[PROBE_FOCUS_BASE / 4] == 0x0502001c);
    uint32_t start = time_now;
    start_cycle(&cycle, 1, start);
    user_probe[PROBE_MARK_BASE / 4 + MARK_FRAME_IN] = start + 23000;
    user_probe[PROBE_MARK_BASE / 4 + MARK_BIND_OUT] = start + 1600000;
    user_probe[PROBE_FOCUS_COUNT / 4] = 2;
    user_probe[PROBE_FOCUS_LOG / 4] = start + 24000;
    user_probe[PROBE_FOCUS_LOG / 4 + 1] = 0x05010018;
    user_probe[PROBE_FOCUS_LOG / 4 + 2] = start + 1610000;
    user_probe[PROBE_FOCUS_LOG / 4 + 3] = 0x0502001c;
    fat_devctl = card_capacity;
    time_now = start + 1700000;
    for (int i = 0; i < 32; ++i)
        assert(timed_devctl(NULL, "fatms0:", 0x02425818, NULL, 0, NULL, 0) == 42);
    assert(capacity_calls == 16);
    finish_time = start + 1600000;
    cycle.finished = 1;
    cycle.finished_at = finish_time;
    time_now = finish_time + SETTLE_US;
    assert(export_cycle() && !user_probe[PROBE_ACTIVE / 4]);
    assert(strstr(output, "BFT5 wake=1") && strstr(output, "probe=1"));
    assert(strstr(output, "xmb-frame-enter") && strstr(output, "wallpaper-bind-return"));
    assert(strstr(output, "xmb-focus-before       col=05 row=02 type=001c"));
    assert(strstr(output, "xmb-focus-change       col=05 row=01 type=0018"));
    assert(strstr(output, "xmb-focus-change       col=05 row=02 type=001c"));
    assert(strstr(output, "ms-capacity-enter") && strstr(output, "ms-capacity-return"));
    puts("PASS exact stage and focus timeline export, bounded capacity tracing, delayed card logging");
}

int main(int argc, char **argv)
{
    WakeCycle wrap;
    start_cycle(&wrap, 1, UINT32_MAX - 50);
    update_poll_gap(&wrap, 50);
    assert(wrap.max_poll == 101);
    wrap.finished = 1;
    wrap.finished_at = UINT32_MAX - 20;
    assert(!ready_to_flush(&wrap, 5));
    assert(ready_to_flush(&wrap, SETTLE_US));

    TraceBuffer buffer = {0};
    for (uint32_t k = 0; k < 800; ++k)
        add_event(&buffer, (TraceEvent){ .time = k });
    assert(first_available(&buffer, 0) == 288);
    assert(first_available(&buffer, 700) == 700);
    assert(buffer.event[288].time == 288);

    flash_read = original_read;
    flash_open = fat_open = original_open;
    flash_close = fat_close = original_close;
    fat_write = original_write;
    ms_init = original_init;
    ms_delay = original_delay;
    cxmb_state = state;
    running = 1;
    assert(!timing_worker(0, NULL));
    assert(saved_wakes == 1 && !active_calls && output_open == 1);
    assert(strstr(output, "texture-bind") && strstr(output, "END wake=1"));
    assert(strstr(output, "registry-start") && strstr(output, "cxmb-log-write-return"));
    assert(strstr(output, "ms-init-return") && strstr(output, "ms-retry-return"));

    for (uint32_t i = 0; i < trace.next; ++i) {
        TraceEvent event = trace.event[i];
        if (event.event == EV_READ_START) {
            TraceEvent end = trace.event[i+1];
            assert(end.event == EV_READ_END && end.detail == event.detail);
            assert(end.time - event.time == 2700000 && end.result == 2);
            puts("PASS exact 2.7s resource read and paired retry/log timestamps");
        }
    }
    puts("PASS exact-resource filtering, descriptor aliases and close");
    puts("PASS RAM-only sampling through restore, one complete export after settling");
    puts("PASS ring overwrite and 32-bit clock wrap");

    trace = (TraceBuffer){0};
    cycle = (WakeCycle){0};
    cxmb_state = NULL;
    saved = 0;
    saved_wakes = 0;
    stage = 0;
    output_open = 0;
    output_size = 0;
    memset(output, 0, sizeof(output));
    running = 1;
    fallback_case = 1;
    assert(!timing_worker(0, NULL));
    assert(saved_wakes == 1 && output_open == 1 && !active_calls);
    assert(strstr(output, "system-resume") && strstr(output, "preview-unobserved"));
    assert(strstr(output, "theme-read-return") && strstr(output, "ms-retry-return"));
    assert(!strstr(output, "texture-bind"));
    puts("PASS independent system resume capture when CXMB markers are unavailable");
    assert(argc == 4);
    config_path = argv[1];
    ctf_path = argv[2];
    verify_cache(argv[3]);
    verify_probe_export();
    return 0;
}
