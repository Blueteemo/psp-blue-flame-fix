#include <pspkernel.h>
#include <psploadcore.h>
#include <psputilsforkernel.h>
#include <stdint.h>
#include <string.h>
#include <systemctrl.h>

PSP_MODULE_INFO("BlueFlameISOTransition", PSP_MODULE_KERNEL, 1, 0);

enum {
    OPENING_WARNING_COUNT_LUI = 0xaec,
    OPENING_WARNING_COUNT_LW = 0xaf0,
    OPENING_PAGE_CALL = 0xb14,
    OPENING_PAGE_IMPORT = 0x29d0,
    GAME_PATH_LUI = 0x3d60,
    GAME_PATH_ADDIU = 0x3d64,
    GAME_LAUNCH_CALLBACK = 0x194b0,
    GAME_LOAD_PATH_LUI = 0x195f0,
    GAME_LOAD_PATH_ADDIU = 0x195f8,
    PAF_CREATE_PAGE = 0x37088,
    PAF_FIND_PAGE = 0x676f4,
};

struct GateParameters {
    uint32_t warning_count;
    uint32_t launch_path;
    uint32_t original_page;
    uint32_t find_page;
    uint32_t launch_callback;
};

extern const unsigned char page_gate_start[], page_gate_parameters[], page_gate_end[];
static unsigned char *gate;
static STMOD_HANDLER previous_handler;

static uint32_t instruction(uint32_t text, unsigned offset)
{
    return *(const uint32_t *)(uintptr_t)(text + offset);
}

static uint32_t address_from_pair(uint32_t high, uint32_t low)
{
    return (high << 16) + (int16_t)low;
}

static uint32_t jal(uint32_t address)
{
    return 0x0c000000 | ((address >> 2) & 0x03ffffff);
}

static int in_module(const SceModule *module, uint32_t address, uint32_t size)
{
    for (unsigned i = 0; i < module->nsegment && i < 4; ++i) {
        const uint32_t base = module->segmentaddr[i];
        const uint32_t length = module->segmentsize[i];
        if (address >= base && length >= size && address - base <= length - size)
            return 1;
    }
    return 0;
}

static void patch_opening(SceModule *opening)
{
    const SceModule *game = sceKernelFindModuleByName("game_plugin_module");
    const SceModule *paf = sceKernelFindModuleByName("scePaf_Module");
    if (!game || !paf ||
        opening->text_size < OPENING_PAGE_IMPORT + 8 ||
        game->text_size < GAME_LOAD_PATH_ADDIU + 4 ||
        paf->text_size < PAF_FIND_PAGE + 0x70)
        return;

    const uint32_t open_text = opening->text_addr;
    const uint32_t game_text = game->text_addr;
    const uint32_t paf_text = paf->text_addr;
    const uint32_t gate_address = (uint32_t)(uintptr_t)gate;
    if (((open_text ^ gate_address) >> 28) ||
        instruction(open_text, OPENING_PAGE_CALL) != jal(open_text + OPENING_PAGE_IMPORT) ||
        (instruction(open_text, OPENING_PAGE_CALL + 4) >> 16) != 0xac60 ||
        instruction(open_text, 0xb00) != 0x1060ffee ||
        (instruction(open_text, 0xb0c) >> 16) != 0x8c44 ||
        instruction(game_text, 0x3d80) != jal(game_text + 0x1d9dc) ||
        instruction(game_text, GAME_LAUNCH_CALLBACK) != 0x27bdfff0 ||
        instruction(paf_text, PAF_CREATE_PAGE + 0x24) != 0x8c820058 ||
        instruction(paf_text, PAF_CREATE_PAGE + 0x48) != jal(paf_text + PAF_FIND_PAGE) ||
        instruction(paf_text, PAF_FIND_PAGE) != 0x27bdffe0 ||
        instruction(paf_text, PAF_FIND_PAGE + 0x6c) != 0x1440fff4)
        return;

    const uint32_t count_high = instruction(open_text, OPENING_WARNING_COUNT_LUI);
    const uint32_t count_low = instruction(open_text, OPENING_WARNING_COUNT_LW);
    const uint32_t path_high = instruction(game_text, GAME_PATH_LUI);
    const uint32_t path_low = instruction(game_text, GAME_PATH_ADDIU);
    const uint32_t load_high = instruction(game_text, GAME_LOAD_PATH_LUI);
    const uint32_t load_low = instruction(game_text, GAME_LOAD_PATH_ADDIU);
    if ((count_high >> 16) != 0x3c02 || (count_low >> 16) != 0x8c43 ||
        (path_high >> 16) != 0x3c10 || (path_low >> 16) != 0x2610 ||
        (load_high >> 16) != 0x3c04 || (load_low >> 16) != 0x2484)
        return;

    const uint32_t warning_count = address_from_pair(count_high, count_low);
    const uint32_t launch_path = address_from_pair(path_high, path_low);
    if (warning_count - 0x2c != address_from_pair(
            instruction(open_text, 0xb08), instruction(open_text, 0xb0c)) ||
        warning_count + 4 != address_from_pair(
            instruction(open_text, 0xb10), instruction(open_text, OPENING_PAGE_CALL + 4)) ||
        launch_path != address_from_pair(load_high, load_low) ||
        !in_module(game, launch_path, 0x123) ||
        !in_module(opening, warning_count - 12, 24) ||
        (warning_count & 3))
        return;

    struct GateParameters parameters = {
        .warning_count = warning_count,
        .launch_path = launch_path,
        .original_page = open_text + OPENING_PAGE_IMPORT,
        .find_page = paf_text + PAF_FIND_PAGE,
        .launch_callback = game_text + GAME_LAUNCH_CALLBACK,
    };
    const unsigned size = (uintptr_t)page_gate_end - (uintptr_t)page_gate_start;
    const unsigned data_offset = (uintptr_t)page_gate_parameters - (uintptr_t)page_gate_start;
    volatile uint32_t *site = (volatile uint32_t *)(uintptr_t)(open_text + OPENING_PAGE_CALL);
    const int interrupts = sceKernelCpuSuspendIntr();
    memcpy(gate, page_gate_start, size);
    memcpy(gate + data_offset, &parameters, sizeof(parameters));
    sceKernelDcacheWritebackInvalidateRange(gate, size);
    sceKernelIcacheInvalidateRange(gate, size);
    *site = jal(gate_address);
    sceKernelDcacheWritebackInvalidateRange((const void *)site, sizeof(*site));
    sceKernelIcacheInvalidateRange((const void *)site, sizeof(*site));
    sceKernelCpuResumeIntr(interrupts);
}

static int opening_started(SceModule *module)
{
    const int result = previous_handler ? previous_handler(module) : 0;
    if (module && !strcmp(module->modname, "opening_plugin_module"))
        patch_opening(module);
    return result;
}

int module_start(SceSize size, void *arg)
{
    (void)size;
    (void)arg;
    /* ARK's kernel import can report 6.60 on a 6.61 PSP. */
    int (*devkit)(void) = (void *)(uintptr_t)sctrlHENFindFunction(
        "sceSystemMemoryManager", "SysMemUserForUser", 0x3fc9ae6a);
    if (!devkit || devkit() != 0x06060110)
        return -1;

    const unsigned length = (uintptr_t)page_gate_end - (uintptr_t)page_gate_start;
    SceUID block = sceKernelAllocPartitionMemory(2, "bf-iso-page", PSP_SMEM_Low, length, NULL);
    if (block < 0)
        return block;
    gate = sceKernelGetBlockHeadAddr(block);
    if (!gate) {
        sceKernelFreePartitionMemory(block);
        return -1;
    }

    const int interrupts = sceKernelCpuSuspendIntr();
    previous_handler = sctrlHENSetStartModuleHandler(opening_started);
    sceKernelCpuResumeIntr(interrupts);
    SceModule *opening = sceKernelFindModuleByName("opening_plugin_module");
    if (opening)
        patch_opening(opening);
    return 0;
}

int module_stop(SceSize size, void *arg)
{
    (void)size;
    (void)arg;
    /* The installed call and chained handler live until VSH restarts. */
    return -1;
}
