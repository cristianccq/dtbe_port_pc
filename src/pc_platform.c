/* PC entry point, RAM arena, and overlay memory symbols for Milestone 1. */

#define WIN32_LEAN_AND_MEAN
#define RECT WIN32_RECT
#include <windows.h>
#undef RECT
#undef LoadImage

#include "common.h"
#include "engine/system/ram_heap.h"
#include "engine/system/memory.h"
#include "gte.h"
#include <stdlib.h>

extern int printf(const char *fmt, ...);
extern int fflush(void *stream);

static LONG WINAPI pc_crash_handler(EXCEPTION_POINTERS *ep) {
    DWORD base = (DWORD)(uintptr_t)GetModuleHandleA(NULL);
    DWORD code = ep->ExceptionRecord->ExceptionCode;
    DWORD eip = ep->ContextRecord->Eip;
    DWORD esp = ep->ContextRecord->Esp;
    ULONG_PTR addr = ep->ExceptionRecord->NumberParameters >= 2 ? ep->ExceptionRecord->ExceptionInformation[1] : 0;
    printf("[DTBE-PC] CRASH code=0x%08lX base=0x%08lX EIP=0x%08lX (vma=0x%08lX) FaultAddr=0x%08lX\n",
           (unsigned long)code, (unsigned long)base, (unsigned long)eip,
           (unsigned long)(eip - base + 0x00400000u), (unsigned long)addr);
    DWORD *sp = (DWORD *)(uintptr_t)esp;
    for (int i = 0; i < 16; i++) {
        DWORD v = sp[i];
        if (v >= base && v < base + 0x00200000u) {
            printf("  ret[%d] = 0x%08lX (vma=0x%08lX)\n", i, (unsigned long)v, (unsigned long)(v - base + 0x00400000u));
        }
    }
    fflush(NULL);
    return EXCEPTION_EXECUTE_HANDLER;
}

/* Simulated 4MB RAM arena for initRamHeap & seedRandom */
u8 g_pc_ram_arena[4 * 1024 * 1024];
/* D_1 is defined by the linker as the absolute address 1 (see pc_aliases.S), as on the PS1 */

void breakForever(void) {
    printf("[DTBE-PC] breakForever() called!\n");
    exit(1);
}

u8 OVERLAY_MEMORY[64];
u8 STAGE_OVERLAY_MEMORY[64];

u32 STACK_SIZE = 0x800;
u32 RAM_SIZE = sizeof(g_pc_ram_arena);

void initRamHeap(void) {
    mainHeapInit(g_pc_ram_arena, sizeof(g_pc_ram_arena));
}

extern void (*const STATIC_CONSTRUCTORS[5])(void);
extern void game_main(void);

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    SetUnhandledExceptionFilter(pc_crash_handler);
    printf("[DTBE-PC] Native executable started!\n");
    fflush(NULL);

    pc_gte_init();
    { extern void pc_mods_init(void); pc_mods_init(); }
    initRamHeap();
    fflush(NULL);

    /* Run the game's static constructors (same order as PS1 crt0) */
    for (int i = 0; i < 5; i++) {
        if (STATIC_CONSTRUCTORS[i]) {
            STATIC_CONSTRUCTORS[i]();
        }
    }

    printf("[DTBE-PC] Static constructors complete. Entering game_main()...\n");
    fflush(NULL);
    game_main();
    return 0;
}
