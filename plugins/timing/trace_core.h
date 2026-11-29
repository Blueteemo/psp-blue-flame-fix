#ifndef BLUE_FLAME_TRACE_CORE_H
#define BLUE_FLAME_TRACE_CORE_H

#include <stdint.h>

enum {
    TRACE_CAPACITY = 512,
    MAX_WAKES = 3,
    SETTLE_US = 5000000,
    EARLY_WINDOW_US = 6000000,
    POLL_US = 10000
};

typedef struct {
    uint32_t time;
    uint32_t event;
    int32_t result;
    uint32_t detail;
} TraceEvent;

typedef struct {
    TraceEvent event[TRACE_CAPACITY];
    uint32_t next;
} TraceBuffer;

typedef struct {
    uint32_t epoch;
    uint32_t wake_at;
    uint32_t last_poll;
    uint32_t max_poll;
    uint32_t finished_at;
    int finished;
} WakeCycle;

static inline void add_event(TraceBuffer *buffer, TraceEvent event)
{
    buffer->event[buffer->next % TRACE_CAPACITY] = event;
    ++buffer->next;
}

static inline void start_cycle(WakeCycle *cycle, uint32_t epoch, uint32_t now)
{
    *cycle = (WakeCycle){ .epoch = epoch, .wake_at = now, .last_poll = now };
}

static inline void update_poll_gap(WakeCycle *cycle, uint32_t now)
{
    uint32_t gap = now - cycle->last_poll;
    if (gap > cycle->max_poll)
        cycle->max_poll = gap;
    cycle->last_poll = now;
}

static inline int ready_to_flush(const WakeCycle *cycle, uint32_t now)
{
    return cycle->epoch && cycle->finished && now - cycle->finished_at >= SETTLE_US;
}

static inline uint32_t first_available(const TraceBuffer *buffer, uint32_t saved)
{
    return buffer->next - saved > TRACE_CAPACITY ? buffer->next - TRACE_CAPACITY : saved;
}

#endif
