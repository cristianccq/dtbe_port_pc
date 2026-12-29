#ifndef DTBE_TASK_TASK_H
#define DTBE_TASK_TASK_H

/* PC override of dtbe_decomp/include/engine/task/task.h:
 * - Aligns C struct Task vtable pointer to offset 0x00 (matching Clang++ Itanium ABI)
 * - Uses __attribute__((cdecl)) on C++ Task methods so C and C++ share calling convention. */

#include "common.h"
#include "vtable.h"
#include "engine/lib/list.h"
#include "engine/system/handle_table.h"

struct Scheduler;

#ifdef __cplusplus

class Task {
public:
    /* 0x00: vptr (placed here by Itanium C++ ABI) */
    /* 0x04 */ ListNode link;
    /* 0x0C */ char *name;
    /* 0x10 */ u32 handle;
    /* 0x14 */ s32 priority;
    /* 0x18 */ struct Scheduler *scheduler;
    /* 0x1C */ s32 killed;

    __attribute__((cdecl)) Task(s32 priority, char *name) __asm__("taskInit");
    virtual ~Task();
    virtual void update(s32 arg);
    virtual s32 survives();
};

#else

typedef struct TaskVtable {
    /* 0x00 */ VtableEntry unused;
    /* 0x08 */ VtableEntry destroy;
    /* 0x10 */ VtableEntry update;
    /* 0x18 */ VtableEntryS32 survives;
} TaskVtable;

typedef struct TaskVtableData {
    /* 0x00 */ TaskVtable entries;
    /* 0x20 */ VtableEntry end;
} TaskVtableData;

typedef struct Task {
    /* 0x00 */ const TaskVtable *vtable;
    /* 0x04 */ ListNode link;
    /* 0x0C */ char *name;
    /* 0x10 */ u32 handle;
    /* 0x14 */ s32 priority;
    /* 0x18 */ struct Scheduler *scheduler;
    /* 0x1C */ s32 killed;
} Task;

#endif /* __cplusplus */

EXTERN_C_BEGIN

typedef struct Scheduler {
    /* 0x00 */ ListNode tasks;
    /* 0x08 */ ListNode killed;
    /* 0x10 */ s32 count;
    /* 0x14 */ s32 killingAll;
    /* 0x18 */ ListNode *cursor;
} Scheduler;

extern HandleTable *TASK_HANDLES;
extern Scheduler SCHEDULER;
#ifndef __cplusplus
extern const TaskVtableData TASK_VTABLE;
#endif

void setTaskHandles(HandleTable *table);
Task *taskInit(Task *task, s32 priority, char *name);
void taskDestroy(Task *task, s32 flags) __asm__("_._4Task");
void taskLeaveScheduler(Task *task);
s32 taskSurvives(Task *task);
void taskKill(Task *task);
void killTaskByHandle(u32 handle);
Scheduler *schedulerInit(Scheduler *scheduler);
void schedulerDestroy(Scheduler *scheduler, s32 flags);
void schedulerDestroyTasks(Scheduler *scheduler);
void destroyTaskList(ListNode *list);
void schedulerRunTasks(Scheduler *scheduler, s32 arg);
void schedulerRemoveTask(Scheduler *scheduler, Task *task);
void schedulerInsertTask(Scheduler *scheduler, Task *task);
void schedulerKillAll(Scheduler *scheduler);
void taskUpdate(Task *task, s32 arg);

EXTERN_C_END

#endif /* DTBE_TASK_TASK_H */
