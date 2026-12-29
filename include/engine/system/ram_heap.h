#ifndef DTBE_SYSTEM_RAM_HEAP_H
#define DTBE_SYSTEM_RAM_HEAP_H

#include "common.h"

EXTERN_C_BEGIN

extern u8 g_pc_ram_arena[];
extern u8 D_1[];
#define RAM g_pc_ram_arena
#define RAM_END (g_pc_ram_arena + 0x400000)

extern u32 STACK_SIZE;
extern u32 RAM_SIZE;

void initRamHeap(void);

EXTERN_C_END

#endif /* DTBE_SYSTEM_RAM_HEAP_H */
