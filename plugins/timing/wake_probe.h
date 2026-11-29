#ifndef BLUE_FLAME_WAKE_PROBE_H
#define BLUE_FLAME_WAKE_PROBE_H

/* Shared, fixed-size memory between the XMB callbacks and the kernel recorder. */
#define PROBE_CLOCK       0
#define PROBE_GROUP       4
#define PROBE_QUEUE       8
#define PROBE_FRAME      12
#define PROBE_REGISTRY   16
#define PROBE_PREVIEW    20
#define PROBE_BIND       24
#define PROBE_MENU_ROOT  28
#define PROBE_ACTIVE     32
#define PROBE_FOCUS      36
#define PROBE_FOCUS_COUNT 40
#define PROBE_FOCUS_BASE 44
#define PROBE_MARK_BASE  48
#define PROBE_MARK_COUNT 12
#define PROBE_FOCUS_LOG  96
#define PROBE_FOCUS_MAX  24
#define PROBE_DATA_SIZE 288

#define MARK_GROUP_IN     0
#define MARK_GROUP_OUT    1
#define MARK_QUEUE_IN     2
#define MARK_QUEUE_OUT    3
#define MARK_FRAME_IN     4
#define MARK_FRAME_OUT    5
#define MARK_REGISTRY_IN  6
#define MARK_REGISTRY_OUT 7
#define MARK_PREVIEW_IN   8
#define MARK_PREVIEW_OUT  9
#define MARK_BIND_IN     10
#define MARK_BIND_OUT    11

#endif
