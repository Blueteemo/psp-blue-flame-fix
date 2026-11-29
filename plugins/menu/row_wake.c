#include <pspkernel.h>
#include <psploadcore.h>
#include <pspsysevent.h>
#include <pspsysmem_kernel.h>
#include <psputilsforkernel.h>
#include <stdint.h>
#include <string.h>
#include "../../cxmb/upstream/inc_lib/systemctrl.h"
#include "resume_preview.h"
#include "../timing/wake_probe.h"
#include "draw.h"

PSP_MODULE_INFO("BlueFlameRowWake", 0x1000, 1, 1);
PSP_MAIN_THREAD_ATTR(0);

enum {
    PAF_PREVIEW_CALL = 0xe3174,
    PAF_OPACITY_LOAD = 0x128c50,
    PAF_FOCUS_HI = 0xda7c0,
    PAF_FOCUS_LO = 0xda7c4,
    PAF_LIST_VTABLE = 0x18b800,
    PAF_ITEM_VTABLE = 0x18b728,
    PAF_APPEARANCE_VTABLE = 0x18c1b8,
    PAF_APPEARANCE_DRAW = 0x128be8,
    PAF_CLOCK = 0x15ba6c,
    PAF_LABEL_VTABLE = 0x18a298,
    VSH_PREVIEW = 0x329e8,
    VSH_BG_GLOBALS = 0x5c600,
    STABLE_PROBE_GROUP = 0,
    STABLE_PROBE_QUEUE = 0xa4,
    STABLE_PROBE_FRAME = 0x148,
    STABLE_PROBE_REGISTRY = 0x1f4,
    STABLE_PROBE_PREVIEW = 0x298,
    STABLE_PROBE_BIND = 0x33c,
    SUSPEND = 0x400a,
    RESUME_EARLY = 0x1000a,
    RESUME_LATE = 0x00400000,
};

typedef struct {
    uintptr_t clock;
    const volatile uint32_t *bound;
    uint32_t previous, started, pending;
    uintptr_t item;
} DrawGate;

_Static_assert(sizeof(DrawGate) == DRAW_GATE_SIZE, "draw gate size");
_Static_assert(__builtin_offsetof(DrawGate, bound) == DRAW_GATE_BOUND, "bind offset");
_Static_assert(__builtin_offsetof(DrawGate, pending) == DRAW_GATE_PENDING, "pending offset");
_Static_assert(__builtin_offsetof(DrawGate, item) == DRAW_GATE_ITEM, "item offset");

extern const unsigned char row_draw_begin[], row_draw_end[], row_draw_gate[];

static const unsigned char preview_thunk[] = {
#include "../timing/cxmb_thunk.inc"
};
static const uint8_t stable_probe[] = {
#include "stable_probe.inc"
};
_Static_assert(sizeof(stable_probe) == 0x634, "stable probe executable layout");

static volatile DrawGate *gate;
static unsigned slept, resumed;

static const volatile uint32_t *focus_pointer;
static uintptr_t list_vtable, item_vtable;

static int user_range(uintptr_t address, unsigned size)
{
    return !(address & 3) && address >= 0x08800000 && address < 0x0c000000 &&
        size <= 0x0c000000 - address;
}

static uintptr_t field(uintptr_t object, unsigned offset)
{
    return *(const uintptr_t *)(object + offset);
}

static int title_matches(uintptr_t item, const uint16_t *title, unsigned length)
{
    if (!user_range(item, 0x1ec) || field(item, 0) != item_vtable)
        return 0;
    uintptr_t appearance = field(item, 0x1e8);
    if (!user_range(appearance, 0x288) || field(appearance, 4) != item)
        return 0;
    uintptr_t label = field(appearance, 0x284);
    if (!user_range(label, 0x3c) || field(label, 0x38) != length)
        return 0;
    uintptr_t text = field(label, 0x34);
    if (!user_range(text & ~(uintptr_t)3, 2 * length + 2) || (text & 1))
        return 0;
    return !memcmp((const void *)text, title, length * sizeof(*title));
}

static int is_wake_fallback(uintptr_t item)
{
    static const uint16_t savedata[] = {
        'S', 'a', 'v', 'e', 'd', ' ', 'D', 'a', 't', 'a', ' ',
        'U', 't', 'i', 'l', 'i', 't', 'y'
    };
    static const uint16_t camera[] = {'C', 'a', 'm', 'e', 'r', 'a'};
    static const uint16_t sensme[] = {
        'S', 'e', 'n', 's', 'M', 'e', 0x2122, ' ', 'c', 'h', 'a',
        'n', 'n', 'e', 'l', 's'
    };
    return title_matches(item, savedata, sizeof(savedata) / sizeof(*savedata)) ||
        title_matches(item, camera, sizeof(camera) / sizeof(*camera)) ||
        title_matches(item, sensme, sizeof(sensme) / sizeof(*sensme));
}

static uintptr_t fallback_before_memory_stick(void)
{
    static const uint16_t stick_title[] = {
        'M', 'e', 'm', 'o', 'r', 'y', ' ', 'S', 't', 'i', 'c', 'k', 0x2122
    };
    uintptr_t list = *focus_pointer;
    if (!user_range(list, 0x3a4) || field(list, 0) != list_vtable)
        return 0;
    unsigned row = field(list, 0x33c);
    if (!row || row >= field(list, 0x330))
        return 0;

    /* PhXmList stores the selected child in the render window separately
       from the logical selection in the full list. */
    unsigned slot = field(list, 0x338);
    if (!slot || slot >= field(list, 0x334) || slot >= 16)
        return 0;
    uintptr_t head = field(list, 0x3a0);
    if (!user_range(head, 12))
        return 0;
    uintptr_t node = field(head, 4), previous = 0;
    for (unsigned index = 0; index <= slot; ++index) {
        if (!user_range(node, 12) || node == head)
            return 0;
        if (index == slot) {
            uintptr_t selected_item = field(node, 8);
            uintptr_t preceding_item = field(previous, 8);
            if (title_matches(selected_item, stick_title, sizeof(stick_title) / 2) &&
                    is_wake_fallback(preceding_item))
                return preceding_item;
            break;
        }
        previous = node;
        node = field(node, 4);
    }
    return 0;
}

static int power_event(int id, char *name, void *param, int *result)
{
    (void)name;
    (void)param;
    (void)result;
    if (!gate)
        return 0;
    if (id == SUSPEND && (!slept || resumed)) {
        gate->pending = 0;
        gate->previous = *gate->bound;
        gate->item = fallback_before_memory_stick();
        slept = 1;
        resumed = 0;
    } else if ((id == RESUME_EARLY || id == RESUME_LATE) && slept && !resumed) {
        gate->started = sceKernelGetSystemTimeLow();
        gate->pending = gate->item != 0;
        resumed = 1;
    }
    return 0;
}

static PspSysEventHandler power_handler = {
    .size = sizeof(PspSysEventHandler),
    .name = "BlueFlameRowWake",
    .type_mask = 0x00ffff00,
    .handler = power_event,
};

static int selected_theme(void)
{
    static const char choice[] = "/PSP/THEME/BLUE_FLAME.ctf\nms0";
    char config[sizeof(choice)];
    SceUID file = sceIoOpen("ms0:/SEPLUGINS/cxmb/conf.txt", PSP_O_RDONLY, 0);
    if (file < 0)
        return 0;
    int bytes = sceIoRead(file, config, sizeof(config));
    sceIoClose(file);
    return bytes == sizeof(choice) - 1 && !memcmp(config, choice, sizeof(choice) - 1);
}

/* The installed timing recorder can wrap the immutable CXMB preview.
   Verify the wrapper and the underlying firmware targets before using its state. */
static int stable_probe_wraps_preview(const volatile uint32_t *state,
        uintptr_t cxmb, uintptr_t paf, uintptr_t vsh)
{
    uintptr_t base = state[PREVIEW_NATIVE / 4] - STABLE_PROBE_PREVIEW;
    if (!user_range(base, sizeof(stable_probe) + PROBE_DATA_SIZE) ||
            memcmp((const void *)base, stable_probe, sizeof(stable_probe)))
        return 0;
    const volatile uint32_t *probe = (const volatile uint32_t *)(base + sizeof(stable_probe));
    uint32_t bind_call = 0x0c000000 | (((base + STABLE_PROBE_BIND) >> 2) & 0x03ffffff);
    uint32_t queue_call = 0x0c000000 | (((base + STABLE_PROBE_QUEUE) >> 2) & 0x03ffffff);
    return state[PREVIEW_GROUP_RESUME / 4] == base + STABLE_PROBE_GROUP &&
        state[PREVIEW_FRAME_UPDATE / 4] == base + STABLE_PROBE_FRAME &&
        state[PREVIEW_REG_OPEN / 4] == base + STABLE_PROBE_REGISTRY &&
        probe[PROBE_CLOCK / 4] == vsh + 0x3ee68 &&
        probe[PROBE_GROUP / 4] == vsh + 0x3f118 &&
        probe[PROBE_QUEUE / 4] == paf + 0xdaa88 &&
        probe[PROBE_FRAME / 4] == paf + 0xdaea8 &&
        probe[PROBE_REGISTRY / 4] == vsh + 0x3fc20 &&
        probe[PROBE_PREVIEW / 4] == vsh + VSH_PREVIEW &&
        probe[PROBE_BIND / 4] == cxmb + 0x194 &&
        field(vsh, 0x322bc) == bind_call && field(paf, 0xe3138) == queue_call;
}

static const volatile uint32_t *find_wallpaper_bind(uintptr_t paf, uintptr_t vsh)
{
    uintptr_t site = paf + PAF_PREVIEW_CALL;
    uint32_t instruction = *(const uint32_t *)site;
    if (instruction >> 26 != 3)
        return NULL;
    uintptr_t frame = (site & 0xf0000000) | ((instruction & 0x03ffffff) << 2);
    uintptr_t blob = frame - 0x40;
    if (blob < 0x08800000 || blob > 0x0c000000 - sizeof(preview_thunk) - PREVIEW_STATE_SIZE)
        return NULL;
    if (memcmp((const void *)blob, preview_thunk, sizeof(preview_thunk)))
        return NULL;
    const volatile uint32_t *state = (const volatile uint32_t *)(blob + sizeof(preview_thunk));
    if (state[PREVIEW_BG_GLOBALS / 4] != vsh + VSH_BG_GLOBALS)
        return NULL;
    if (state[PREVIEW_NATIVE / 4] != vsh + VSH_PREVIEW &&
            !stable_probe_wraps_preview(state, blob, paf, vsh))
        return NULL;
    return &state[PREVIEW_BOUND / 4];
}

static int attach(void)
{
    SceModule *paf = sceKernelFindModuleByName("scePaf_Module");
    SceModule *vsh = sceKernelFindModuleByName("vsh_module");
    if (!paf || !vsh)
        return -1;
    if (paf->segmentsize[0] < PAF_APPEARANCE_VTABLE + 0x90 ||
            vsh->segmentsize[0] < VSH_PREVIEW + 4)
        return -2;

    uintptr_t text = paf->text_addr;
    volatile uint32_t *site = (void *)(text + PAF_OPACITY_LOAD);
    const uint32_t *appearance = (const void *)(text + PAF_APPEARANCE_VTABLE);
    const uint32_t *clock = (const void *)(text + PAF_CLOCK);
    uint32_t hi = *(const uint32_t *)(text + PAF_FOCUS_HI);
    uint32_t lo = *(const uint32_t *)(text + PAF_FOCUS_LO);
    uintptr_t focus = ((hi & 0xffff) << 16) + (int16_t)lo;
    uintptr_t data_base = paf->segmentaddr[1];
    if ((hi >> 16) != 0x3c02 || (lo >> 16) != 0x8c43 ||
            !user_range(focus, 4) || paf->nsegment < 2 ||
            paf->segmentsize[1] < 4 || focus < data_base ||
            focus - data_base > paf->segmentsize[1] - 4 ||
            site[-1] != 0xafa3000c || site[0] != 0xc4c10208 ||
            site[1] != 0xc7a0000c || site[2] != 0x46010002 ||
            appearance[0x8c / 4] != text + PAF_APPEARANCE_DRAW ||
            clock[0] != 0x03e00008)
        return -2;
    const volatile uint32_t *bound = find_wallpaper_bind(text, vsh->text_addr);
    if (!bound)
        return -1;

    uintptr_t size = row_draw_end - row_draw_begin;
    SceUID block = sceKernelAllocPartitionMemory(2, "bf-row-render", PSP_SMEM_Low, size, NULL);
    if (block < 0)
        return -3;
    unsigned char *code = sceKernelGetBlockHeadAddr(block);
    if (!user_range((uintptr_t)code, size) || (((uintptr_t)code ^ text) & 0xf0000000)) {
        sceKernelFreePartitionMemory(block);
        return -3;
    }
    memcpy(code, row_draw_begin, size);
    DrawGate *data = (void *)(code + (row_draw_gate - row_draw_begin));
    *data = (DrawGate){ .clock = (uintptr_t)clock, .bound = bound };

    sceKernelDcacheWritebackInvalidateRange(code, size);
    sceKernelIcacheInvalidateRange(code, size);
    int interrupts = sceKernelCpuSuspendIntr();
    if (*site != 0xc4c10208) {
        sceKernelCpuResumeIntr(interrupts);
        sceKernelFreePartitionMemory(block);
        return -2;
    }
    *site = 0x0c000000 | (((uintptr_t)code >> 2) & 0x03ffffff);
    sceKernelDcacheWritebackInvalidateRange((const void *)site, sizeof(*site));
    sceKernelIcacheInvalidateRange((const void *)site, sizeof(*site));
    focus_pointer = (const volatile uint32_t *)focus;
    list_vtable = text + PAF_LIST_VTABLE;
    item_vtable = text + PAF_ITEM_VTABLE;
    gate = data;
    sceKernelCpuResumeIntr(interrupts);
    return 0;
}

static int startup_thread(SceSize size, void *arg)
{
    (void)size;
    (void)arg;
    for (unsigned i = 0; i < 60; ++i) {
        if (attach() != -1)
            break;
        sceKernelDelayThread(100000);
    }
    if (!gate)
        sceKernelUnregisterSysEventHandler(&power_handler);
    sceKernelExitDeleteThread(0);
    return 0;
}

int module_start(SceSize size, void *arg)
{
    (void)size;
    (void)arg;
    /* ARK may report 6.60 through the kernel import. */
    int (*devkit)(void) = (void *)(uintptr_t)sctrlHENFindFunction(
        "sceSystemMemoryManager", "SysMemUserForUser", 0x3fc9ae6a);
    if (!devkit || devkit() != 0x06060110 || !selected_theme())
        return -1;
    SceUID thread = sceKernelCreateThread("bf-row-start", startup_thread, 0x40, 0x1000, 0, NULL);
    if (thread < 0)
        return thread;
    int result = sceKernelRegisterSysEventHandler(&power_handler);
    if (result >= 0) {
        result = sceKernelStartThread(thread, 0, NULL);
        if (result < 0)
            sceKernelUnregisterSysEventHandler(&power_handler);
    }
    if (result < 0)
        sceKernelDeleteThread(thread);
    return result;
}

/* The live PAF call site and the callback stay resident for this VSH session. */
int module_stop(SceSize size, void *arg)
{
    (void)size;
    (void)arg;
    return -1;
}
