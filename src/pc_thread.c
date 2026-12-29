/* Native PC cooperative threads using Windows Fibers (replaces src/engine/system/thread.c). */

#define WIN32_LEAN_AND_MEAN
#define RECT WIN32_RECT
#include <windows.h>
#undef RECT
#undef LoadImage

#include <string.h>
#include "common.h"
#include "engine/system/thread.h"
#include "engine/system/memory.h"
#include "vtable.h"

#define MAX_PC_THREADS 32

typedef struct PcFiberSlot {
    int used;
    LPVOID fiber;
    void (*func)(Thread *, void *);
    Thread *thread_obj;
    void *arg;
    s32 switch_val;
} PcFiberSlot;

static PcFiberSlot g_slots[MAX_PC_THREADS];
static s32 g_current_id = 0;

static void ensure_main_fiber(void) {
    if (!g_slots[0].used) {
        g_slots[0].used = 1;
        g_slots[0].fiber = ConvertThreadToFiber(NULL);
        if (!g_slots[0].fiber) {
            g_slots[0].fiber = GetCurrentFiber();
        }
    }
}

static VOID CALLBACK pc_fiber_trampoline(PVOID param) {
    PcFiberSlot *slot = (PcFiberSlot *)param;
    slot->func(slot->thread_obj, slot->arg);
    for (;;) {
        SwitchToFiber(g_slots[0].fiber);
    }
}

Thread *threadInit(Thread *this_ptr, void (*func)(), u32 stackSize, void *arg, s32 gp) {
    (void)gp;
    ensure_main_fiber();

    int id = -1;
    for (int i = 1; i < MAX_PC_THREADS; i++) {
        if (!g_slots[i].used) {
            id = i;
            break;
        }
    }
    if (id < 0) {
        return this_ptr;
    }

    memset(&g_slots[id], 0, sizeof(g_slots[id]));
    g_slots[id].used = 1;
    g_slots[id].func = (void (*)(Thread *, void *))func;
    g_slots[id].thread_obj = this_ptr;
    g_slots[id].arg = arg;
    SIZE_T sz = stackSize < 0x10000 ? 0x10000 : stackSize;
    g_slots[id].fiber = CreateFiber(sz, pc_fiber_trampoline, &g_slots[id]);

    this_ptr->id = id;
    this_ptr->stack = NULL;
    this_ptr->caller = g_current_id;
    return this_ptr;
}

void threadDestroy(Thread *this_ptr, s32 flags) {
    int id = this_ptr->id;
    if (id > 0 && id < MAX_PC_THREADS && g_slots[id].used) {
        if (g_slots[id].fiber) {
            DeleteFiber(g_slots[id].fiber);
        }
        memset(&g_slots[id], 0, sizeof(g_slots[id]));
    }
    if (flags & DESTROY_FREE) {
        operatorDelete(this_ptr);
    }
}

s32 switchThread(s32 id, s32 value) {
    ensure_main_fiber();
    if (id < 0 || id >= MAX_PC_THREADS || !g_slots[id].used || !g_slots[id].fiber) {
        return 0;
    }
    g_slots[id].switch_val = value;
    s32 prev = g_current_id;
    g_current_id = id;
    SwitchToFiber(g_slots[id].fiber);
    g_current_id = prev;
    return g_slots[prev].switch_val;
}

s32 threadSwitchTo(Thread *this_ptr, s32 value) {
    this_ptr->caller = g_current_id;
    return switchThread(this_ptr->id, value);
}

s32 threadSwitchBack(Thread *this_ptr, s32 value) {
    return switchThread(this_ptr->caller, value);
}

s32 threadGetId(Thread *this_ptr) {
    return this_ptr->id;
}
