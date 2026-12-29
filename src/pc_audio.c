/* Native PC PS1 SPU + VAB ADPCM audio engine (44100 Hz 16-bit stereo via Win32 waveOut).
 * Decodes real PS1 .vh/.vb VAB banks (UI SFX, battle hits, announcer, and all Digimon voices)
 * and mixes up to 24 polyphonic voices in real time with zero external DLL dependencies. */

#define WIN32_LEAN_AND_MEAN
#define RECT WIN32_RECT
#include <windows.h>
#include <mmsystem.h>
#undef RECT
#undef LoadImage

#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "common.h"
#include "libspu.h"
#include "libsnd.h"
#include "libcd.h"

extern int printf(const char *fmt, ...);

#define PC_AUDIO_RATE     44100
#define PC_AUDIO_BUFS     4
#define PC_AUDIO_SAMPLES  1024
#define PC_MAX_VABS       16
#define PC_MAX_VAGS       256
#define PC_MAX_VOICES     24

/* ---- PS1 SPU ADPCM Filter Table (fixed-point / 64) ---- */
static const int SPU_K0[5] = { 0, 60, 115,  98, 122 };
static const int SPU_K1[5] = { 0,  0, -52, -55, -60 };

typedef struct PcVagSample {
    s16 *pcm;
    int length;
    int loop_start;
    int loop_end;
    int has_loop;
} PcVagSample;

typedef struct PcVabTone {
    u8 vol;
    u8 pan;
    u8 center;
    u8 shift;
    u8 min_note;
    u8 max_note;
    u16 vag_idx; /* 1-based in VAB */
} PcVabTone;

typedef struct PcVabProg {
    u8 tones;
    u8 vol;
    u8 pan;
    PcVabTone tone[16];
} PcVabProg;

typedef struct PcVabBank {
    int used;
    int num_progs;
    int num_vags;
    u16 vag_sizes[PC_MAX_VAGS]; /* in 8-byte units */
    PcVabProg progs[128];
    PcVagSample samples[PC_MAX_VAGS];
} PcVabBank;

typedef struct PcVoice {
    int active;
    int vab_id;
    int vag_idx;
    double pos;
    double step;
    float vol_l;
    float vol_r;
    int looping;
} PcVoice;

static PcVabBank g_vabs[PC_MAX_VABS];
static PcVoice g_voices[PC_MAX_VOICES];
static CRITICAL_SECTION g_audio_cs;
static int g_audio_inited = 0;
static volatile int g_audio_muted = 0;
static float g_master_vol_l = 1.0f;
static float g_master_vol_r = 1.0f;

static HWAVEOUT g_hwo = NULL;
static WAVEHDR g_whdr[PC_AUDIO_BUFS];
static s16 g_wave_buf[PC_AUDIO_BUFS][PC_AUDIO_SAMPLES * 2];
static HANDLE g_audio_thread = NULL;
static HANDLE g_audio_event = NULL;
static volatile int g_audio_running = 0;

/* ---- Decode a single PS1 SPU ADPCM stream into 16-bit PCM ---- */
static void decode_vag_adpcm(const u8 *src, int src_bytes, PcVagSample *out) {
    memset(out, 0, sizeof(*out));
    if (!src || src_bytes < 16) return;

    int max_blocks = src_bytes / 16;
    if (max_blocks > 65536) max_blocks = 65536;
    s16 *pcm = (s16 *)malloc((size_t)max_blocks * 28 * sizeof(s16));
    if (!pcm) return;

    int s_1 = 0, s_2 = 0;
    int sample_count = 0;
    int loop_start = -1;
    int has_loop = 0;

    for (int b = 0; b < max_blocks; b++) {
        const u8 *blk = src + b * 16;
        int shift = blk[0] & 0x0F;
        if (shift > 12) shift = 9;
        int filter = (blk[0] >> 4) & 0x07;
        if (filter > 4) filter = 0;
        u8 flags = blk[1];

        if (flags == 7) {
            break; /* End marker block */
        }
        if (flags & 4) {
            loop_start = sample_count;
        }

        int k0 = SPU_K0[filter];
        int k1 = SPU_K1[filter];

        for (int i = 0; i < 14; i++) {
            u8 byte = blk[2 + i];
            for (int n = 0; n < 2; n++) {
                int nib = (n == 0) ? (byte & 0x0F) : (byte >> 4);
                s16 signed_nib = (s16)(nib << 12); /* sign-extend 4-bit to 16-bit */
                int s = (signed_nib >> shift) + ((s_1 * k0 + s_2 * k1 + 32) >> 6);
                if (s > 32767) s = 32767;
                if (s < -32768) s = -32768;
                s_2 = s_1;
                s_1 = s;
                pcm[sample_count++] = (s16)s;
            }
        }

        if (flags & 1) {
            if ((flags & 2) && loop_start >= 0) {
                has_loop = 1;
            }
            break;
        }
    }

    if (sample_count <= 0) {
        free(pcm);
        return;
    }

    out->pcm = pcm;
    out->length = sample_count;
    out->loop_start = (loop_start >= 0 && loop_start < sample_count) ? loop_start : 0;
    out->loop_end = sample_count;
    out->has_loop = has_loop;
}

static void free_vab_bank(PcVabBank *bank) {
    for (int i = 0; i < PC_MAX_VAGS; i++) {
        if (bank->samples[i].pcm) {
            free(bank->samples[i].pcm);
            bank->samples[i].pcm = NULL;
        }
    }
    memset(bank, 0, sizeof(*bank));
}

/* ---- Software 24-voice mixer ---- */
static void mix_audio_buffer(s16 *out, int frames) {
    memset(out, 0, (size_t)frames * 2 * sizeof(s16));
    if (g_audio_muted) return;

    EnterCriticalSection(&g_audio_cs);
    for (int i = 0; i < frames; i++) {
        float acc_l = 0.0f;
        float acc_r = 0.0f;

        for (int v = 0; v < PC_MAX_VOICES; v++) {
            PcVoice *vc = &g_voices[v];
            if (!vc->active) continue;
            if (vc->vab_id < 0 || vc->vab_id >= PC_MAX_VABS || !g_vabs[vc->vab_id].used) {
                vc->active = 0;
                continue;
            }
            PcVagSample *smp = &g_vabs[vc->vab_id].samples[vc->vag_idx];
            if (!smp->pcm || smp->length <= 0) {
                vc->active = 0;
                continue;
            }

            int idx = (int)vc->pos;
            if (idx >= smp->length) {
                if (vc->looping && smp->has_loop && smp->loop_end > smp->loop_start) {
                    vc->pos = (double)smp->loop_start + fmod(vc->pos - smp->loop_start, (double)(smp->loop_end - smp->loop_start));
                    idx = (int)vc->pos;
                } else {
                    vc->active = 0;
                    continue;
                }
            }

            float s = (float)smp->pcm[idx];
            acc_l += s * vc->vol_l;
            acc_r += s * vc->vol_r;
            vc->pos += vc->step;
        }

        acc_l *= g_master_vol_l;
        acc_r *= g_master_vol_r;
        if (acc_l > 32767.0f) acc_l = 32767.0f; else if (acc_l < -32768.0f) acc_l = -32768.0f;
        if (acc_r > 32767.0f) acc_r = 32767.0f; else if (acc_r < -32768.0f) acc_r = -32768.0f;
        out[i * 2 + 0] = (s16)acc_l;
        out[i * 2 + 1] = (s16)acc_r;
    }
    LeaveCriticalSection(&g_audio_cs);
}

static DWORD WINAPI pc_audio_thread_proc(LPVOID param) {
    (void)param;
    while (g_audio_running) {
        for (int i = 0; i < PC_AUDIO_BUFS; i++) {
            if (g_whdr[i].dwFlags & WHDR_DONE) {
                mix_audio_buffer(g_wave_buf[i], PC_AUDIO_SAMPLES);
                waveOutWrite(g_hwo, &g_whdr[i], sizeof(WAVEHDR));
            }
        }
        WaitForSingleObject(g_audio_event, 15);
    }
    return 0;
}

static void pc_audio_ensure_init(void) {
    if (g_audio_inited) return;
    g_audio_inited = 1;
    InitializeCriticalSection(&g_audio_cs);
    g_audio_event = CreateEventA(NULL, FALSE, FALSE, NULL);

    WAVEFORMATEX wfx;
    memset(&wfx, 0, sizeof(wfx));
    wfx.wFormatTag = WAVE_FORMAT_PCM;
    wfx.nChannels = 2;
    wfx.nSamplesPerSec = PC_AUDIO_RATE;
    wfx.wBitsPerSample = 16;
    wfx.nBlockAlign = 4;
    wfx.nAvgBytesPerSec = PC_AUDIO_RATE * 4;

    if (waveOutOpen(&g_hwo, WAVE_MAPPER, &wfx, (DWORD_PTR)g_audio_event, 0, CALLBACK_EVENT) != MMSYSERR_NOERROR) {
        printf("[DTBE-PC] Audio: waveOutOpen failed (running muted)\n");
        g_hwo = NULL;
        return;
    }

    g_audio_running = 1;
    for (int i = 0; i < PC_AUDIO_BUFS; i++) {
        memset(&g_whdr[i], 0, sizeof(WAVEHDR));
        memset(g_wave_buf[i], 0, sizeof(g_wave_buf[i]));
        g_whdr[i].lpData = (LPSTR)g_wave_buf[i];
        g_whdr[i].dwBufferLength = sizeof(g_wave_buf[i]);
        waveOutPrepareHeader(g_hwo, &g_whdr[i], sizeof(WAVEHDR));
        waveOutWrite(g_hwo, &g_whdr[i], sizeof(WAVEHDR));
    }
    g_audio_thread = CreateThread(NULL, 0, pc_audio_thread_proc, NULL, 0, NULL);
    printf("[DTBE-PC] Audio: 44100Hz 16-bit stereo SPU ADPCM mixer started\n");
}

/* ---- PsyQ libsnd / libspu API ---- */
void SsInit(void) { pc_audio_ensure_init(); }
void SsStart(void) { pc_audio_ensure_init(); }
void SsSetTableSize(char *table, short s_max, short t_max) { (void)table; (void)s_max; (void)t_max; }
void SsSetTickMode(long tick_mode) { (void)tick_mode; }
void SsSetMVol(short voll, short volr) {
    /* On PS1, SsSetMVol controls SEQ/libsnd volume while SpuSetCommonAttr controls SPU master volume. */
    (void)voll;
    (void)volr;
}
void SsSetMono(void) {}
void SsSetStereo(void) {}
char SsSetReservedVoice(char voices) { return voices; }
void SsSetSerialAttr(char s_num, char attr, char mode) { (void)s_num; (void)attr; (void)mode; }
void SsSetSerialVol(char s_num, short voll, short volr) { (void)s_num; (void)voll; (void)volr; }

short SsVabOpenHead(unsigned char *addr, short vabid) {
    pc_audio_ensure_init();
    if (!addr) return -1;
    /* Check "pBAV" magic (little-endian 0x56414270) */
    if (addr[0] != 'p' || addr[1] != 'B' || addr[2] != 'A' || addr[3] != 'V') {
        return -1;
    }

    EnterCriticalSection(&g_audio_cs);
    int id = vabid;
    if (id < 0 || id >= PC_MAX_VABS) {
        id = -1;
        for (int i = 0; i < PC_MAX_VABS; i++) {
            if (!g_vabs[i].used) { id = i; break; }
        }
    }
    if (id < 0) {
        LeaveCriticalSection(&g_audio_cs);
        return -1;
    }

    free_vab_bank(&g_vabs[id]);
    PcVabBank *bank = &g_vabs[id];
    bank->used = 1;

    /* VabHdr (32 bytes): ps(2) at +18, ts(2) at +20, vs(2) at +22 */
    u16 num_progs = *(const u16 *)(addr + 18);
    u16 num_vags  = *(const u16 *)(addr + 22);
    if (num_progs > 128) num_progs = 128;
    if (num_vags > 254) num_vags = 254;
    bank->num_progs = num_progs;
    bank->num_vags = num_vags;

    /* ProgAtr table: 128 entries * 16 bytes at offset 32 */
    const u8 *prog_tbl = addr + 32;
    const u8 *vag_atr_cur = prog_tbl + 128 * 16; /* offset 0x820 */
    for (int p = 0; p < 128; p++) {
        const u8 *pe = prog_tbl + p * 16;
        u8 tones = pe[0];
        if (tones > 16) tones = 16;
        bank->progs[p].tones = tones;
        bank->progs[p].vol = pe[1];
        bank->progs[p].pan = pe[3];
        if (tones > 0) {
            /* VagAtr table: 16 entries * 32 bytes for each program with tones > 0 */
            for (int t = 0; t < 16; t++) {
                const u8 *te = vag_atr_cur + t * 32;
                bank->progs[p].tone[t].vol      = te[2];
                bank->progs[p].tone[t].pan      = te[3];
                bank->progs[p].tone[t].center   = te[4];
                bank->progs[p].tone[t].shift    = te[5];
                bank->progs[p].tone[t].min_note = te[6];
                bank->progs[p].tone[t].max_note = te[7];
                bank->progs[p].tone[t].vag_idx  = *(const u16 *)(te + 22);
            }
            vag_atr_cur += 16 * 32;
        }
    }

    /* VAG offset table: 256 u16 entries (each is size in 8-byte units) */
    const u16 *vag_offs = (const u16 *)vag_atr_cur;
    for (int i = 0; i < PC_MAX_VAGS; i++) {
        bank->vag_sizes[i] = vag_offs[i];
    }

    LeaveCriticalSection(&g_audio_cs);
    return (short)id;
}

short SsVabTransBody(unsigned char *addr, short vabid) {
    if (!addr || vabid < 0 || vabid >= PC_MAX_VABS) return -1;
    EnterCriticalSection(&g_audio_cs);
    PcVabBank *bank = &g_vabs[vabid];
    if (!bank->used) {
        LeaveCriticalSection(&g_audio_cs);
        return -1;
    }

    u32 byte_off = 0;
    for (int i = 0; i <= bank->num_vags && i < PC_MAX_VAGS; i++) {
        u32 sz = (u32)bank->vag_sizes[i] * 8u;
        if (i >= 1 && sz >= 16) {
            decode_vag_adpcm(addr + byte_off, (int)sz, &bank->samples[i]);
        }
        byte_off += sz;
    }

    LeaveCriticalSection(&g_audio_cs);
    return vabid;
}

short SsVabTransCompleted(short immediateFlag) { (void)immediateFlag; return 1; }

void SsVabClose(short vabid) {
    if (vabid < 0 || vabid >= PC_MAX_VABS) return;
    EnterCriticalSection(&g_audio_cs);
    for (int v = 0; v < PC_MAX_VOICES; v++) {
        if (g_voices[v].active && g_voices[v].vab_id == vabid) {
            g_voices[v].active = 0;
        }
    }
    free_vab_bank(&g_vabs[vabid]);
    LeaveCriticalSection(&g_audio_cs);
}

static short trigger_voice(int preferred_voice, short vabId, short prog, short tone, short note, short fine, short voll, short volr) {
    if (vabId < 0 || vabId >= PC_MAX_VABS || prog < 0 || prog >= 128) return -1;
    EnterCriticalSection(&g_audio_cs);
    PcVabBank *bank = &g_vabs[vabId];
    if (!bank->used) {
        LeaveCriticalSection(&g_audio_cs);
        return -1;
    }

    PcVabProg *pr = &bank->progs[prog];
    int t_idx = tone;
    if (t_idx < 0 || t_idx >= 16) {
        t_idx = 0;
        for (int t = 0; t < pr->tones; t++) {
            if (note >= pr->tone[t].min_note && note <= pr->tone[t].max_note) {
                t_idx = t;
                break;
            }
        }
    }
    PcVabTone *tn = &pr->tone[t_idx];
    int vag = tn->vag_idx;
    if (vag <= 0 || vag >= PC_MAX_VAGS || !bank->samples[vag].pcm) {
        LeaveCriticalSection(&g_audio_cs);
        return -1;
    }

    int slot = preferred_voice;
    if (slot < 0 || slot >= PC_MAX_VOICES) {
        slot = -1;
        for (int i = 0; i < PC_MAX_VOICES; i++) {
            if (!g_voices[i].active) { slot = i; break; }
        }
        if (slot < 0) slot = 0;
    }

    double semitones = (double)(note - tn->center) + (double)(fine - tn->shift) / 128.0;
    double step = pow(2.0, semitones / 12.0);
    if (step < 0.05) step = 0.05;
    if (step > 4.0) step = 4.0;

    float tvol = (tn->vol > 0 ? (float)tn->vol : 127.0f) / 127.0f;
    float pvol = (pr->vol > 0 ? (float)pr->vol : 127.0f) / 127.0f;
    float vl = ((float)voll / 127.0f) * tvol * pvol * 0.55f;
    float vr = ((float)volr / 127.0f) * tvol * pvol * 0.55f;

    g_voices[slot].active = 1;
    g_voices[slot].vab_id = vabId;
    g_voices[slot].vag_idx = vag;
    g_voices[slot].pos = 0.0;
    g_voices[slot].step = step;
    g_voices[slot].vol_l = vl;
    g_voices[slot].vol_r = vr;
    g_voices[slot].looping = bank->samples[vag].has_loop;

    LeaveCriticalSection(&g_audio_cs);
    return (short)slot;
}

short SsUtKeyOn(short vabId, short prog, short tone, short note, short fine, short voll, short volr) {
    return trigger_voice(-1, vabId, prog, tone, note, fine, voll, volr);
}

short SsUtKeyOnV(short voice, short vabId, short prog, short tone, short note, short fine, short voll, short volr) {
    return trigger_voice(voice, vabId, prog, tone, note, fine, voll, volr);
}

long SsVoKeyOn(long vab_pro, long pitch, unsigned short volL, unsigned short volR) {
    short vabId = (short)((vab_pro >> 8) & 0xFF);
    short prog  = (short)(vab_pro & 0xFF);
    short note  = (short)((pitch >> 8) & 0xFF);
    short fine  = (short)(pitch & 0xFF);
    return (long)trigger_voice(-1, vabId, prog, -1, note, fine, (short)volL, (short)volR);
}

short SsUtKeyOffV(short voice) {
    if (voice < 0 || voice >= PC_MAX_VOICES) return 0;
    EnterCriticalSection(&g_audio_cs);
    g_voices[voice].active = 0;
    LeaveCriticalSection(&g_audio_cs);
    return 0;
}

short SsUtSetVVol(short vc, short voll, short volr) {
    if (vc < 0 || vc >= PC_MAX_VOICES) return 0;
    EnterCriticalSection(&g_audio_cs);
    g_voices[vc].vol_l = ((float)voll / 127.0f) * 0.55f;
    g_voices[vc].vol_r = ((float)volr / 127.0f) * 0.55f;
    LeaveCriticalSection(&g_audio_cs);
    return 0;
}

long SpuSetMute(long on_off) {
    g_audio_muted = (on_off != 0);
    return g_audio_muted;
}
void SpuSetCommonAttr(SpuCommonAttr *attr) {
    if (!attr) return;
    if (attr->mask & SPU_COMMON_MVOLL) {
        g_master_vol_l = (attr->mvol.left > 0) ? (float)attr->mvol.left / 16383.0f : 0.0f;
        if (g_master_vol_l > 1.0f) g_master_vol_l = 1.0f;
    }
    if (attr->mask & SPU_COMMON_MVOLR) {
        g_master_vol_r = (attr->mvol.right > 0) ? (float)attr->mvol.right / 16383.0f : 0.0f;
        if (g_master_vol_r > 1.0f) g_master_vol_r = 1.0f;
    }
}
void SpuSetVoiceAttr(SpuVoiceAttr *arg) { (void)arg; }
void SpuGetVoiceAttr(SpuVoiceAttr *arg) { if (arg) memset(arg, 0, sizeof(*arg)); }
void SpuGetVoiceEnvelope(int vNum, short *envx) {
    if (!envx) return;
    *envx = (vNum >= 0 && vNum < PC_MAX_VOICES && g_voices[vNum].active) ? 0x4000 : 0;
}
void SpuSetKey(long on_off, unsigned long voice_bit) {
    if (on_off == SPU_OFF) {
        EnterCriticalSection(&g_audio_cs);
        for (int i = 0; i < PC_MAX_VOICES; i++) {
            if (voice_bit & (1u << i)) g_voices[i].active = 0;
        }
        LeaveCriticalSection(&g_audio_cs);
    }
}
void SpuGetAllKeysStatus(char *status) {
    if (!status) return;
    for (int i = 0; i < PC_MAX_VOICES; i++) {
        status[i] = g_voices[i].active ? SPU_ON : SPU_OFF;
    }
}
long SpuReserveReverbWorkArea(long on_off) { (void)on_off; return 0; }
long SpuIsReverbWorkAreaReserved(long on_off) { (void)on_off; return 0; }

/* ---- SEP / SEQ music stubs (to be expanded with MIDI/SEQ sequencer) ---- */
short SsSepOpen(unsigned long *addr, short vab_id, short seq_num) { (void)addr; (void)vab_id; (void)seq_num; return 0; }
void SsSepClose(short sep_access_num) { (void)sep_access_num; }
void SsSepPlay(short sep_access_num, short seq_num, char play_mode, short l_count) { (void)sep_access_num; (void)seq_num; (void)play_mode; (void)l_count; }
void SsSepStop(short sep_access_num, short seq_num) { (void)sep_access_num; (void)seq_num; }
void SsSepSetVol(short sep_access_num, short seq_num, short voll, short volr) { (void)sep_access_num; (void)seq_num; (void)voll; (void)volr; }
short SsIsEos(short sep_access_num, short seq_num) { (void)sep_access_num; (void)seq_num; return 1; }
short SsUtSetReverbType(short type) { (void)type; return 0; }
void SsUtSetReverbDepth(short ldepth, short rdepth) { (void)ldepth; (void)rdepth; }
void SsUtReverbOn(void) {}
void SsUtReverbOff(void) {}
