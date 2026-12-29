#ifndef DTBE_SYSTEM_MAIN_H
#define DTBE_SYSTEM_MAIN_H

/* PC override of dtbe_decomp/include/engine/system/main.h (avoids `void main(void)` in C++). */

#include "common.h"
#include "engine/math/random.h"
#include "engine/system/handle_table.h"
#include "engine/system/thread.h"

EXTERN_C_BEGIN

extern char BUILD_NAME[];

extern u8 PRIM_BUFFER_MEMORY[0x2D000];
extern u8 ENTITY_HEAP_MEMORY[0xC000];
extern HandleTable ENTITY_HANDLE_TABLE;
#define ENTITY_HANDLE_CAPACITY 0x200

extern char VFS_PATH[];
extern char VFS_MOUNT_POINT[];

void game_main(void);
void runFramesThread(Thread *thread);
void runFrame(void);
void seedRandom(MersenneTwister *random);
void startSystem(void);
void func_8001B314(void);
void *allocForCdfs(void *opaque, s32 items, s32 size);
void freeForCdfs(void *opaque, void *ptr);
void initOrDestroyMainGlobals(s32 initialize, s32 priority);
void initMainGlobals(void);
void destroyMainGlobals(void);

EXTERN_C_END

#endif /* DTBE_SYSTEM_MAIN_H */
