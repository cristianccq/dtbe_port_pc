/* C++ destructor bridges between modern Clang++ C++ classes and C-implemented base destructors. */

#include "common.h"
#include "engine/system/memory.h"
#include "engine/task/task.h"
#include "engine/text/font.h"
#include "engine/math/shuffle.h"

extern "C" {
    void pc_call_taskDestroy(Task *t, s32 flags) __asm__("_._4Task");
    void pc_call_printerDestroy(Printer *p, s32 flags) __asm__("_._7Printer");
    void pc_call_shuffleDestroy(Shuffle *s, s32 flags) __asm__("_._7Shuffle");
}

Task::~Task() {
    pc_call_taskDestroy(this, 0);
}

void Task::update(s32 arg) {
    taskUpdate(this, arg);
}

s32 Task::survives() {
    return taskSurvives(this);
}

void operator delete(void *ptr) noexcept {
    if (ptr) operatorDelete(ptr);
}

void *operator new(unsigned int size) {
    return operatorNew((s32)size);
}

Printer::~Printer() {
    pc_call_printerDestroy(this, 0);
}

Shuffle::~Shuffle() {
    pc_call_shuffleDestroy(this, 0);
}
