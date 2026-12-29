/* PC override of src/engine/task/task.c:
 * - Uses offsetof(Task, link) since vtable is at offset 0x00 on PC
 * - Supports both GCC 2.95 C vtables (first dword == 0) and Clang++ Itanium C++ vtables (first dword != 0). */

#include "common.h"
#include "engine/task/task.h"
#include "engine/lib/list.h"
#include "engine/system/handle_table.h"
#include "engine/system/memory.h"
#include "vtable.h"

#define TASK_FROM_LINK(node) ((Task *)((u8 *)(node) - offsetof(Task, link)))

static int is_cpp_vtable(const TaskVtable *vt) {
    return vt != NULL && ((const u32 *)vt)[0] != 0;
}

static void call_task_destroy(Task *task) {
    extern int printf(const char *, ...);
    extern int fflush(void *);
    printf("[DTBE-PC] destroy task '%s' ptr=%p vtable=%p is_cpp=%d\n",
           task->name ? task->name : "(null)", (void *)task, (void *)task->vtable, is_cpp_vtable(task->vtable));
    fflush(NULL);
    const TaskVtable *vt = task->vtable;
    if (!vt) return;
    if (is_cpp_vtable(vt)) {
        /* Itanium ABI: slot 1 is the deleting destructor (~Derived() + operator delete) */
        typedef void (__attribute__((thiscall)) *CppDelDtor)(void *);
        ((CppDelDtor)((const u32 *)vt)[1])(task);
    } else {
        vt->destroy.func((u8 *)task + vt->destroy.delta, DESTROY_DELETE);
    }
}

static void call_task_update(Task *task, s32 arg) {
    const TaskVtable *vt = task->vtable;
    if (!vt) return;
    if (is_cpp_vtable(vt)) {
        /* Itanium ABI: slot 2 is virtual void update(s32 arg) */
        typedef void (__attribute__((thiscall)) *CppUpdate)(void *, s32);
        ((CppUpdate)((const u32 *)vt)[2])(task, arg);
    } else {
        vt->update.func((u8 *)task + vt->update.delta, arg);
    }
}

static s32 call_task_survives(Task *task) {
    const TaskVtable *vt = task->vtable;
    if (!vt) return 0;
    if (is_cpp_vtable(vt)) {
        /* Itanium ABI: slot 3 is virtual s32 survives() */
        typedef s32 (__attribute__((thiscall)) *CppSurvives)(void *);
        return ((CppSurvives)((const u32 *)vt)[3])(task);
    } else {
        return vt->survives.func((u8 *)task + vt->survives.delta);
    }
}

void setTaskHandles(HandleTable *table) {
    TASK_HANDLES = table;
}

Task *taskInit(Task *this_ptr, s32 priority, char *name) {
    this_ptr->vtable = &TASK_VTABLE.entries;
    this_ptr->link.next = &this_ptr->link;
    this_ptr->link.prev = &this_ptr->link;
    if (TASK_HANDLES == NULL) {
        setTaskHandles(handleTableInit(operatorNew(sizeof(HandleTable)), 8));
    }
    this_ptr->name = name;
    this_ptr->handle = handleTableAdd(TASK_HANDLES, this_ptr);
    this_ptr->priority = priority;
    this_ptr->scheduler = NULL;
    this_ptr->killed = 0;
    return this_ptr;
}

void taskDestroy(Task *this_ptr, s32 flags) {
    this_ptr->vtable = &TASK_VTABLE.entries;
    handleTableRemove(TASK_HANDLES, this_ptr->handle);
    taskLeaveScheduler(this_ptr);
    listRemove(&this_ptr->link);
    if (flags & DESTROY_FREE) {
        operatorDelete(this_ptr);
    }
}

void taskLeaveScheduler(Task *this_ptr) {
    if (this_ptr->scheduler != NULL) {
        schedulerRemoveTask(this_ptr->scheduler, this_ptr);
        this_ptr->scheduler = NULL;
    }
}

s32 taskSurvives(Task *this_ptr) {
    (void)this_ptr;
    return 0;
}

void taskKill(Task *this_ptr) {
    this_ptr->killed = 1;
}

void killTaskByHandle(u32 handle) {
    Task *task = handleTableGet(TASK_HANDLES, handle);
    if (task != NULL) {
        taskKill(task);
    }
}

Scheduler *schedulerInit(Scheduler *this_ptr) {
    this_ptr->tasks.next = &this_ptr->tasks;
    this_ptr->tasks.prev = &this_ptr->tasks;
    this_ptr->killed.next = &this_ptr->killed;
    this_ptr->killed.prev = &this_ptr->killed;
    this_ptr->count = 0;
    this_ptr->killingAll = 0;
    this_ptr->cursor = &this_ptr->tasks;
    return this_ptr;
}

void schedulerDestroy(Scheduler *this_ptr, s32 flags) {
    ListNode *killed;
    schedulerDestroyTasks(this_ptr);
    killed = &this_ptr->killed;
    this_ptr->killed.next->prev = this_ptr->killed.prev;
    killed->prev->next = this_ptr->killed.next;
    this_ptr->killed.next = killed;
    this_ptr->killed.prev = killed;
    this_ptr->tasks.next->prev = this_ptr->tasks.prev;
    this_ptr->tasks.prev->next = this_ptr->tasks.next;
    this_ptr->tasks.next = &this_ptr->tasks;
    this_ptr->tasks.prev = &this_ptr->tasks;
    if (flags & DESTROY_FREE) {
        operatorDelete(this_ptr);
    }
}

void schedulerDestroyTasks(Scheduler *this_ptr) {
    destroyTaskList(&this_ptr->tasks);
    destroyTaskList(&this_ptr->killed);
}

void destroyTaskList(ListNode *list) {
    ListNode *node;
    ListNode *next;
    Task *task;

    for (node = list->next; node != list; node = next) {
        next = node->next;
        task = TASK_FROM_LINK(node);
        if (task != NULL) {
            call_task_destroy(task);
        }
    }
}

void schedulerRunTasks(Scheduler *this_ptr, s32 arg) {
    ListNode *killed = &this_ptr->killed;
    ListNode *node;
    Task *task;

    destroyTaskList(killed);
    for (node = this_ptr->tasks.next; node != &this_ptr->tasks; node = this_ptr->cursor) {
        this_ptr->cursor = node->next;
        task = TASK_FROM_LINK(node);
        call_task_update(task, arg);
        if ((this_ptr->killingAll || task->killed) && !call_task_survives(task)) {
            listRemove(&task->link);
            task->link.next = killed;
            task->link.prev = this_ptr->killed.prev;
            killed->prev->next = &task->link;
            this_ptr->killed.prev = &task->link;
        }
    }
    if (this_ptr->killingAll && this_ptr->count == 0) {
        this_ptr->killingAll = 0;
    }
}

void schedulerRemoveTask(Scheduler *this_ptr, Task *task) {
    if (&task->link == this_ptr->cursor) {
        this_ptr->cursor = task->link.next;
    }
    this_ptr->count--;
}

void schedulerInsertTask(Scheduler *this_ptr, Task *task) {
    extern int printf(const char *, ...);
    extern int fflush(void *);
    printf("[DTBE-PC] insert task '%s' ptr=%p vtable=%p is_cpp=%d\n",
           task->name ? task->name : "(null)", (void *)task, (void *)task->vtable, is_cpp_vtable(task->vtable));
    fflush(NULL);
    ListNode *node;

    for (node = this_ptr->tasks.next; node != &this_ptr->tasks; node = node->next) {
        if (task->priority < TASK_FROM_LINK(node)->priority) {
            break;
        }
    }
    task->link.next = node;
    task->link.prev = node->prev;
    node->prev->next = &task->link;
    node->prev = &task->link;
    task->scheduler = this_ptr;
    this_ptr->count++;
}

void schedulerKillAll(Scheduler *this_ptr) {
    this_ptr->killingAll = 1;
}

void taskUpdate(Task *this_ptr, s32 arg) {
    (void)this_ptr;
    (void)arg;
}

const TaskVtableData TASK_VTABLE VTABLE_ALIGN = {
    {
        VTABLE_START(0),
        { 0, 0, taskDestroy },
        { 0, 0, taskUpdate },
        { 0, 0, taskSurvives },
    },
    VTABLE_END,
};
