#ifndef CXMB_RESUME_PREVIEW_H
#define CXMB_RESUME_PREVIEW_H

/* Byte offsets in the shared kernel/user PreviewState. */
#define PREVIEW_GROUP_RESUME    0
#define PREVIEW_FRAME_UPDATE    4
#define PREVIEW_NATIVE          8
#define PREVIEW_WAKE           12
#define PREVIEW_DEFERRED       16
#define PREVIEW_ATTEMPTED      20
#define PREVIEW_FINISHED       24
#define PREVIEW_MODE           28
#define PREVIEW_RESULT         32
#define PREVIEW_REFRESHING     36
#define PREVIEW_BG_GLOBALS     40
#define PREVIEW_CATEGORY       44
#define PREVIEW_REG_OPEN       48
#define PREVIEW_KEY            52
#define PREVIEW_REG_GET        56
#define PREVIEW_REG_CLOSE      60
#define PREVIEW_BOUND          64
#define PREVIEW_INVOKED        68
#define PREVIEW_STATE_SIZE     72

#ifndef __ASSEMBLER__
void resumePreviewModuleStarted(const char *name, unsigned int text);
void resumePreviewTrace(void (*trace)(const char *, int, unsigned int));
#endif

#endif
