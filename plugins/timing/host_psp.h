#ifndef BLUE_FLAME_TIMING_HOST_PSP_H
#define BLUE_FLAME_TIMING_HOST_PSP_H

#include <stddef.h>
#include <stdint.h>
#define PSP_MODULE_INFO(...)
#define PSP_MAIN_THREAD_ATTR(...)
#define PSP_O_RDONLY 1
#define PSP_SMEM_Low 0
#define PSP_O_WRONLY 2
#define PSP_SEEK_SET 0
#define PSP_SEEK_CUR 1
#define PSP_SEEK_END 2
#define PSP_O_CREAT 0x200
#define PSP_O_APPEND 0x100

typedef int SceUID;
typedef unsigned int SceSize;
typedef unsigned int SceMode;
typedef int64_t SceOff;
typedef struct { int unused; } SceIoStat;
typedef struct { int fs_num; void *arg; } PspIoDrvFileArg;
typedef struct {
    int (*IoGetstat)(PspIoDrvFileArg *, const char *, SceIoStat *);
    int (*IoOpen)(PspIoDrvFileArg *, char *, int, SceMode);
    SceOff (*IoLseek)(PspIoDrvFileArg *, SceOff, int);
    int (*IoRead)(PspIoDrvFileArg *, char *, int);
    int (*IoWrite)(PspIoDrvFileArg *, const char *, int);
    int (*IoClose)(PspIoDrvFileArg *);
    int (*IoIoctl)(PspIoDrvFileArg *, unsigned int, void *, int, void *, int);
    int (*IoUnk21)(PspIoDrvFileArg *);
    int (*IoDevctl)(PspIoDrvFileArg *, const char *, unsigned int, void *, int, void *, int);
} PspIoDrvFuncs;
typedef struct { PspIoDrvFuncs *funcs; } PspIoDrv;
typedef struct { uintptr_t text_addr; uint32_t text_size, segmentsize[4]; } SceModule;

int sceKernelCpuSuspendIntr(void);
void sceKernelCpuResumeIntr(int);
uint32_t sceKernelGetSystemTimeLow(void);
typedef struct {
    int size;
    char *name;
    int type_mask;
    int (*handler)(int, char *, void *, int *);
} PspSysEventHandler;
int sceKernelRegisterSysEventHandler(PspSysEventHandler*);
uintptr_t sctrlHENFindFunction(char *, char *, uint32_t);
SceModule *sceKernelFindModuleByName(const char *);
PspIoDrv *sctrlHENFindDriver(char *);
void sceKernelDcacheWritebackInvalidateAll(void);
void sceKernelIcacheInvalidateAll(void);
int sceKernelCreateThread(const char *, int (*)(SceSize, void *), int, int, int, void *);
int sceKernelStartThread(SceUID, SceSize, void *);
int sceKernelDeleteThread(SceUID);
int sceKernelDelayThread(unsigned int);
SceUID sceIoOpen(const char *, int, SceMode);
int sceIoClose(SceUID);
int sceIoRead(SceUID, void *, int);
SceOff sceIoLseek(SceUID, SceOff, int);
int sceIoWrite(SceUID, const void *, int);
SceUID sceKernelAllocPartitionMemory(int, const char *, int, SceSize, void *);
void *sceKernelGetBlockHeadAddr(SceUID);
int sceKernelFreePartitionMemory(SceUID);
int sceKernelUtilsSha1Digest(unsigned char *, unsigned int, unsigned char *);

#endif
