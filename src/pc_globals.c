/* Exact C definitions of all runtime .bss / zero-initialized .data globals
 * (replacing splat's split-label .bss.s so every struct has its exact sizeof()). */

#include "common.h"
#include "engine/cd/read.h"
#include "engine/cd/xa_player.h"
#include "engine/game/game_state.h"
#include "engine/game/sequencer.h"
#include "engine/gfx/display.h"
#include "engine/gfx/fade.h"
#include "engine/gfx/ordering_table.h"
#include "engine/lib/heap.h"
#include "engine/math/random.h"
#include "engine/pad/pad.h"
#include "engine/sound/sound.h"
#include "engine/sound/sound_control.h"
#include "engine/sound/sound_effect.h"
#include "engine/system/globals.h"
#include "engine/system/handle_table.h"
#include "engine/system/main.h"
#include "engine/system/memory.h"
#include "engine/task/entity.h"
#include "engine/task/task.h"

/* Core engine globals */
u8 g_pc_scratchpad[0x400];
u8 SYSTEM_CONTEXT[64];
Scheduler SCHEDULER;
MersenneTwister RANDOM;
OrderingTable FRAME_OT;
/* D_8005F844 is FRAME_OT.firstDrawn (offset 0x10 inside FRAME_OT) */
__asm__(".globl _D_8005F844\n.set _D_8005F844, _FRAME_OT + 16\n");
FadeControl FADE_CONTROL;
SoundControl SOUND_CONTROL;
GameState GAME_STATE;

/* Display & primitive buffers */
Display DISPLAY;
u8 PRIM_BUFFER_MEMORY[0x2D000];
s32 MESH_CULL_COUNT;
s32 MESH_OUT_OF_VIEW_COUNT;
u8 CLIP_OUTCODES[256];

/* Memory & heaps */
Heap MAIN_HEAP;
Heap DEBUG_HEAP;
Heap ENTITY_HEAP;
u8 ENTITY_HEAP_MEMORY[0xC000];
HandleTable ENTITY_HANDLE_TABLE;
HandleTable *ENTITY_HANDLES;
HandleTable *TASK_HANDLES;
u32 APP_SEQUENCER_HANDLE;

/* Pads */
struct PadManager { u8 _raw[16]; };
PadManager PAD_MANAGER;
PadManager *PAD_MANAGER_INSTANCE;
Pad PADS[2];
s32 PADS_PAUSED;

/* Sound & XA */
SoundSystem SOUND_SYSTEM;
HandleTable SOUND_EFFECT_HANDLES;
XaPlayer XA_PLAYER;
XaStream XA_STREAM;
XaTrack XA_TRACKS[128];

/* CDFS & text buffers */
Cdfs CDFS;
CdfsRead CDFS_READ;
u8 CDFS_HEAD_BUFFER[CD_SECTOR_SIZE];
u8 CDFS_TAIL_BUFFER[CD_SECTOR_SIZE];
char LAST_LOADED_PATH[256];
char CONSOLE_FORMAT_BUFFER[1024];
char PRINTER_FORMAT_BUFFER[1024];

/* Misc BSS scalars */
u32 D_80116914;
u32 D_8011A2D0;
u32 D_8011A2D4;
u32 D_8011A2D8;
u32 D_8011A2DC;
u32 D_8011A2E0;
u32 D_8011A2E4[2];
u32 D_8011A2EC;
u32 D_8011A2F0;
u32 D_8011A2F4;
u32 D_8011A2F8[2];
