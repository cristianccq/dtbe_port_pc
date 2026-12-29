/* Native PC PS1 GPU, 1024x512 VRAM, TIM loader, Win32 window, VSync, and Keyboard->Pad driver. */

#define WIN32_LEAN_AND_MEAN
#define RECT WIN32_RECT
#include <windows.h>
#include <mmsystem.h>
#undef RECT
#undef LoadImage

#include <string.h>
#include <stdlib.h>
#include "common.h"
#include "psyq.h"
#include "libpad.h"

extern int printf(const char *fmt, ...);
extern int fflush(void *stream);

/* ---- PS1 1024x512 16-bit VRAM ---- */
static u16 g_vram[512][1024];

/* ---- Win32 Window & Presentation ---- */
static HWND g_hwnd = NULL;
static HDC g_hdc = NULL;
static u32 g_fb_argb[512 * 640];
static int g_disp_x = 0, g_disp_y = 0, g_disp_w = 320, g_disp_h = 240;
static int g_disp_mask = 1;
static int g_is_rgb24 = 0;
static int g_should_quit = 0;
static DWORD g_last_frame_ms = 0;
static int g_frame_count = 0;

/* ---- Drawing state ---- */
static int g_clip_x0 = 0, g_clip_y0 = 0, g_clip_x1 = 1023, g_clip_y1 = 511;
static int g_ofs_x = 0, g_ofs_y = 0;
static u16 g_cur_tpage = 0;
static int g_semi_trans_mode = 0; /* 0: B/2+F/2, 1: B+F, 2: B-F, 3: B+F/4 */

/* ---- VSync & DrawSync ---- */
static volatile int g_vsync_count = 0;
static void (*g_vsync_cb)(void) = NULL;
static void (*g_drawsync_cb)(void) = NULL;

/* ---- Pad buffers ---- */
static unsigned char *g_pad_buf[2] = { NULL, NULL };

static LRESULT CALLBACK pc_wnd_proc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_CLOSE:
        case WM_DESTROY:
            g_should_quit = 1;
            PostQuitMessage(0);
            return 0;
        case WM_KEYDOWN:
            if (wParam == VK_ESCAPE) {
                g_should_quit = 1;
                PostQuitMessage(0);
                return 0;
            }
            break;
    }
    return DefWindowProcA(hwnd, msg, wParam, lParam);
}

static void pc_video_ensure_window(void) {
    if (g_hwnd) return;
    HINSTANCE hInst = GetModuleHandleA(NULL);
    WNDCLASSA wc;
    memset(&wc, 0, sizeof(wc));
    wc.style = CS_OWNDC;
    wc.lpfnWndProc = pc_wnd_proc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.lpszClassName = "DTBE_PC_WND";
    RegisterClassA(&wc);

    WIN32_RECT r = { 0, 0, 640, 480 };
    AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);
    g_hwnd = CreateWindowExA(
        0, "DTBE_PC_WND", "Digimon Rumble Arena (PC Native)",
        WS_OVERLAPPEDWINDOW | WS_VISIBLE,
        CW_USEDEFAULT, CW_USEDEFAULT, r.right - r.left, r.bottom - r.top,
        NULL, NULL, hInst, NULL);
    g_hdc = GetDC(g_hwnd);
    timeBeginPeriod(1);
    g_last_frame_ms = timeGetTime();
}

/* ---- Dynamic XInput Gamepad support (zero DLL dependencies) ---- */
typedef struct {
    WORD  wButtons;
    BYTE  bLeftTrigger;
    BYTE  bRightTrigger;
    SHORT sThumbLX;
    SHORT sThumbLY;
    SHORT sThumbRX;
    SHORT sThumbRY;
} PC_XINPUT_GAMEPAD;

typedef struct {
    DWORD dwPacketNumber;
    PC_XINPUT_GAMEPAD Gamepad;
} PC_XINPUT_STATE;

typedef DWORD (WINAPI *PFN_XInputGetState)(DWORD, PC_XINPUT_STATE *);
static PFN_XInputGetState g_xinput_get_state = NULL;
static int g_xinput_loaded = 0;

static void pc_xinput_init(void) {
    if (g_xinput_loaded) return;
    g_xinput_loaded = 1;
    HMODULE mod = LoadLibraryA("xinput1_4.dll");
    if (!mod) mod = LoadLibraryA("xinput9_1_0.dll");
    if (!mod) mod = LoadLibraryA("xinput1_3.dll");
    if (mod) {
        g_xinput_get_state = (PFN_XInputGetState)GetProcAddress(mod, "XInputGetState");
    }
}

static u16 pc_read_xinput_buttons(DWORD user_idx, int *connected) {
    *connected = 0;
    pc_xinput_init();
    if (!g_xinput_get_state) return 0xFFFF;
    PC_XINPUT_STATE st;
    memset(&st, 0, sizeof(st));
    if (g_xinput_get_state(user_idx, &st) != 0) return 0xFFFF;
    *connected = 1;
    u16 b = 0xFFFF;
    WORD w = st.Gamepad.wButtons;
    if (w & 0x0020) b &= ~(1u << 0);  /* Back -> Select */
    if (w & 0x0010) b &= ~(1u << 3);  /* Start -> Start */
    if ((w & 0x0001) || st.Gamepad.sThumbLY >  12000) b &= ~(1u << 4); /* Up */
    if ((w & 0x0008) || st.Gamepad.sThumbLX >  12000) b &= ~(1u << 5); /* Right */
    if ((w & 0x0002) || st.Gamepad.sThumbLY < -12000) b &= ~(1u << 6); /* Down */
    if ((w & 0x0004) || st.Gamepad.sThumbLX < -12000) b &= ~(1u << 7); /* Left */
    if (st.Gamepad.bLeftTrigger > 60)  b &= ~(1u << 8);  /* LT -> L2 */
    if (st.Gamepad.bRightTrigger > 60) b &= ~(1u << 9);  /* RT -> R2 */
    if (w & 0x0100) b &= ~(1u << 10); /* LB -> L1 */
    if (w & 0x0200) b &= ~(1u << 11); /* RB -> R1 */
    if (w & 0x8000) b &= ~(1u << 12); /* Y -> Triangle */
    if (w & 0x2000) b &= ~(1u << 13); /* B -> Circle */
    if (w & 0x1000) b &= ~(1u << 14); /* A -> Cross */
    if (w & 0x4000) b &= ~(1u << 15); /* X -> Square */
    return b;
}

static int g_pad2_connected = 0;

static void pc_pad_poll(void) {
    if (!g_pad_buf[0]) return;
    /* PS1 Digital Pad: active-low 16-bit button state in buf[2..3]
     * Bit 0: Select, 3: Start, 4: Up, 5: Right, 6: Down, 7: Left
     * Bit 8: L2, 9: R2, 10: L1, 11: R1, 12: Triangle, 13: Circle, 14: Cross, 15: Square */
    int p1_pad = 0;
    u16 buttons = pc_read_xinput_buttons(0, &p1_pad);
    if (GetAsyncKeyState(VK_BACK) & 0x8000)   buttons &= ~(1u << 0);  /* Select */
    if (GetAsyncKeyState(VK_RETURN) & 0x8000) buttons &= ~(1u << 3);  /* Start */
    if (GetAsyncKeyState(VK_UP) & 0x8000 || GetAsyncKeyState('W') & 0x8000)    buttons &= ~(1u << 4);
    if (GetAsyncKeyState(VK_RIGHT) & 0x8000 || GetAsyncKeyState('D') & 0x8000) buttons &= ~(1u << 5);
    if (GetAsyncKeyState(VK_DOWN) & 0x8000 || GetAsyncKeyState('S') & 0x8000)  buttons &= ~(1u << 6);
    if (GetAsyncKeyState(VK_LEFT) & 0x8000 || GetAsyncKeyState('A') & 0x8000)  buttons &= ~(1u << 7);
    if (GetAsyncKeyState('1') & 0x8000)       buttons &= ~(1u << 8);  /* L2 */
    if (GetAsyncKeyState('3') & 0x8000)       buttons &= ~(1u << 9);  /* R2 */
    if (GetAsyncKeyState('Q') & 0x8000)       buttons &= ~(1u << 10); /* L1 */
    if (GetAsyncKeyState('E') & 0x8000)       buttons &= ~(1u << 11); /* R1 */
    if (GetAsyncKeyState('V') & 0x8000 || GetAsyncKeyState('I') & 0x8000) buttons &= ~(1u << 12); /* Triangle */
    if (GetAsyncKeyState('X') & 0x8000 || GetAsyncKeyState('L') & 0x8000) buttons &= ~(1u << 13); /* Circle */
    if (GetAsyncKeyState('Z') & 0x8000 || GetAsyncKeyState('K') & 0x8000 || GetAsyncKeyState(VK_SPACE) & 0x8000) buttons &= ~(1u << 14); /* Cross */
    if (GetAsyncKeyState('C') & 0x8000 || GetAsyncKeyState('J') & 0x8000) buttons &= ~(1u << 15); /* Square */

    g_pad_buf[0][0] = 0x00;
    g_pad_buf[0][1] = 0x41;
    g_pad_buf[0][2] = (u8)(buttons & 0xFF);
    g_pad_buf[0][3] = (u8)((buttons >> 8) & 0xFF);

    if (g_pad_buf[1]) {
        u16 b2 = pc_read_xinput_buttons(1, &g_pad2_connected);
        if (g_pad2_connected) {
            g_pad_buf[1][0] = 0x00;
            g_pad_buf[1][1] = 0x41;
            g_pad_buf[1][2] = (u8)(b2 & 0xFF);
            g_pad_buf[1][3] = (u8)((b2 >> 8) & 0xFF);
        } else {
            g_pad_buf[1][0] = 0xFF;
            g_pad_buf[1][1] = 0xFF;
        }
    }
}

static void pc_dump_bmp(const char *path, int w, int h) {
    HANDLE f = CreateFileA(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) return;
    u32 row_bytes = (u32)(w * 3);
    u32 pad = (4 - (row_bytes & 3)) & 3;
    u32 img_size = (row_bytes + pad) * (u32)h;
    u8 hdr[54];
    memset(hdr, 0, sizeof(hdr));
    hdr[0] = 'B'; hdr[1] = 'M';
    *(u32 *)(hdr + 2) = 54 + img_size;
    *(u32 *)(hdr + 10) = 54;
    *(u32 *)(hdr + 14) = 40;
    *(s32 *)(hdr + 18) = w;
    *(s32 *)(hdr + 22) = -h;
    *(u16 *)(hdr + 26) = 1;
    *(u16 *)(hdr + 28) = 24;
    *(u32 *)(hdr + 34) = img_size;
    DWORD wr = 0;
    WriteFile(f, hdr, 54, &wr, NULL);
    u8 row[640 * 3 + 4];
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            u32 px = g_fb_argb[y * w + x];
            row[x * 3 + 0] = (u8)(px & 0xFF);
            row[x * 3 + 1] = (u8)((px >> 8) & 0xFF);
            row[x * 3 + 2] = (u8)((px >> 16) & 0xFF);
        }
        WriteFile(f, row, row_bytes + pad, &wr, NULL);
    }
    CloseHandle(f);
}

static void pc_video_present(void) {
    pc_video_ensure_window();
    if (!g_hwnd || !g_hdc) return;

    int w = g_disp_w > 0 && g_disp_w <= 640 ? g_disp_w : 320;
    int h = g_disp_h > 0 && g_disp_h <= 512 ? g_disp_h : 240;

    int non_black = 0;
    for (int y = 0; y < h; y++) {
        int vy = (g_disp_y + y) & 511;
        u32 *dst = &g_fb_argb[y * w];
        if (!g_disp_mask) {
            memset(dst, 0, w * 4);
            continue;
        }
        for (int x = 0; x < w; x++) {
            int vx = (g_disp_x + x) & 1023;
            u16 px = g_vram[vy][vx];
            u32 r = ((px & 0x1F) * 255) / 31;
            u32 g = (((px >> 5) & 0x1F) * 255) / 31;
            u32 b = (((px >> 10) & 0x1F) * 255) / 31;
            if (px & 0x7FFF) non_black++;
            dst[x] = (r << 16) | (g << 8) | b;
        }
    }

    static int s_dumped = 0;
    if ((g_frame_count == 1040 || g_frame_count == 1180 || g_frame_count == 1240) && s_dumped < 3) {
        if (getenv("DTBE_DUMP_FRAMES")) {
            char p[128];
            extern int sprintf(char *, const char *, ...);
            sprintf(p, "dtbe_pc/build/frame_%03d.bmp", g_frame_count);
            pc_dump_bmp(p, w, h);
            printf("[DTBE-PC] Frame %d: %dx%d non_black=%d dumped=%s\n", g_frame_count, w, h, non_black, p);
            fflush(NULL);
            s_dumped++;
        }
    }

    BITMAPINFO bmi;
    memset(&bmi, 0, sizeof(bmi));
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = w;
    bmi.bmiHeader.biHeight = -h; /* top-down */
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    WIN32_RECT cr;
    GetClientRect(g_hwnd, &cr);
    StretchDIBits(g_hdc, 0, 0, cr.right, cr.bottom, 0, 0, w, h, g_fb_argb, &bmi, DIB_RGB_COLORS, SRCCOPY);
}

static void pc_pump_messages(void) {
    MSG msg;
    while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) {
        if (msg.message == WM_QUIT) {
            g_should_quit = 1;
        }
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }
    if (g_should_quit) {
        exit(0);
    }
}

/* ---- Color & VRAM helpers ---- */
static inline u16 rgb888_to_555(int r, int g, int b, int stp) {
    if (r < 0) r = 0; else if (r > 255) r = 255;
    if (g < 0) g = 0; else if (g > 255) g = 255;
    if (b < 0) b = 0; else if (b > 255) b = 255;
    return (u16)((r >> 3) | ((g >> 3) << 5) | ((b >> 3) << 10) | (stp ? 0x8000 : 0));
}

static inline void put_pixel(int x, int y, int r, int g, int b, int semi, int stp_bit) {
    if (x < g_clip_x0 || x > g_clip_x1 || y < g_clip_y0 || y > g_clip_y1) return;
    if (semi) {
        u16 bg = g_vram[y][x];
        int br = (bg & 0x1F) << 3;
        int bgc = ((bg >> 5) & 0x1F) << 3;
        int bb = ((bg >> 10) & 0x1F) << 3;
        switch (g_semi_trans_mode) {
            case 0: r = (br + r) >> 1; g = (bgc + g) >> 1; b = (bb + b) >> 1; break;
            case 1: r = br + r; g = bgc + g; b = bb + b; break;
            case 2: r = br - r; g = bgc - g; b = bb - b; break;
            case 3: r = br + (r >> 2); g = bgc + (g >> 2); b = bb + (b >> 2); break;
        }
    }
    g_vram[y][x] = rgb888_to_555(r, g, b, stp_bit);
}

static inline u16 sample_texel(u16 tpage, u16 clut, int u, int v) {
    int tp_x = (tpage & 0xF) * 64;
    int tp_y = ((tpage >> 4) & 1) * 256;
    int depth = (tpage >> 7) & 3; /* 0: 4bpp, 1: 8bpp, 2: 15bpp */
    int vy = (tp_y + (v & 255)) & 511;
    int clut_x = (clut & 0x3F) * 16;
    int clut_y = (clut >> 6) & 0x1FF;

    if (depth == 0) {
        int vx = (tp_x + ((u & 255) >> 2)) & 1023;
        u16 word = g_vram[vy][vx];
        int idx = (word >> ((u & 3) * 4)) & 0xF;
        return g_vram[clut_y][(clut_x + idx) & 1023];
    } else if (depth == 1) {
        int vx = (tp_x + ((u & 255) >> 1)) & 1023;
        u16 word = g_vram[vy][vx];
        int idx = (word >> ((u & 1) * 8)) & 0xFF;
        return g_vram[clut_y][(clut_x + idx) & 1023];
    } else {
        int vx = (tp_x + (u & 255)) & 1023;
        return g_vram[vy][vx];
    }
}

static void draw_tile(int x, int y, int w, int h, u8 r, u8 g, u8 b, int semi) {
    x += g_ofs_x;
    y += g_ofs_y;
    int x0 = x < g_clip_x0 ? g_clip_x0 : x;
    int y0 = y < g_clip_y0 ? g_clip_y0 : y;
    int x1 = (x + w - 1) > g_clip_x1 ? g_clip_x1 : (x + w - 1);
    int y1 = (y + h - 1) > g_clip_y1 ? g_clip_y1 : (y + h - 1);
    for (int py = y0; py <= y1; py++) {
        for (int px = x0; px <= x1; px++) {
            put_pixel(px, py, r, g, b, semi, 0);
        }
    }
}

static void draw_sprt(int x, int y, int w, int h, int u0, int v0, u16 tpage, u16 clut, u8 r, u8 g, u8 b, int semi, int raw) {
    x += g_ofs_x;
    y += g_ofs_y;
    for (int dy = 0; dy < h; dy++) {
        int py = y + dy;
        if (py < g_clip_y0 || py > g_clip_y1) continue;
        for (int dx = 0; dx < w; dx++) {
            int px = x + dx;
            if (px < g_clip_x0 || px > g_clip_x1) continue;
            u16 tex = sample_texel(tpage, clut, u0 + dx, v0 + dy);
            if (tex == 0) continue; /* PS1 transparent black */
            int tr = (tex & 0x1F) << 3;
            int tg = ((tex >> 5) & 0x1F) << 3;
            int tb = ((tex >> 10) & 0x1F) << 3;
            if (!raw) {
                tr = (tr * r) >> 7;
                tg = (tg * g) >> 7;
                tb = (tb * b) >> 7;
            }
            int do_semi = semi && ((tex & 0x8000) != 0);
            put_pixel(px, py, tr, tg, tb, do_semi, (tex >> 15) & 1);
        }
    }
}

typedef struct {
    int x, y;
    int r, g, b;
    int u, v;
} TriVert;

static inline int edge_fn(int ax, int ay, int bx, int by, int cx, int cy) {
    return (bx - ax) * (cy - ay) - (by - ay) * (cx - ax);
}

static void draw_triangle(TriVert v0, TriVert v1, TriVert v2, int textured, int gouraud, int semi, int raw, u16 tpage, u16 clut) {
    v0.x += g_ofs_x; v0.y += g_ofs_y;
    v1.x += g_ofs_x; v1.y += g_ofs_y;
    v2.x += g_ofs_x; v2.y += g_ofs_y;

    int area = edge_fn(v0.x, v0.y, v1.x, v1.y, v2.x, v2.y);
    if (area == 0) return;
    if (area < 0) {
        TriVert tmp = v1; v1 = v2; v2 = tmp;
        area = -area;
    }

    int minx = v0.x < v1.x ? (v0.x < v2.x ? v0.x : v2.x) : (v1.x < v2.x ? v1.x : v2.x);
    int maxx = v0.x > v1.x ? (v0.x > v2.x ? v0.x : v2.x) : (v1.x > v2.x ? v1.x : v2.x);
    int miny = v0.y < v1.y ? (v0.y < v2.y ? v0.y : v2.y) : (v1.y < v2.y ? v1.y : v2.y);
    int maxy = v0.y > v1.y ? (v0.y > v2.y ? v0.y : v2.y) : (v1.y > v2.y ? v1.y : v2.y);

    if (minx < g_clip_x0) minx = g_clip_x0;
    if (maxx > g_clip_x1) maxx = g_clip_x1;
    if (miny < g_clip_y0) miny = g_clip_y0;
    if (maxy > g_clip_y1) maxy = g_clip_y1;
    if (minx > maxx || miny > maxy) return;

    for (int py = miny; py <= maxy; py++) {
        for (int px = minx; px <= maxx; px++) {
            int w0 = edge_fn(v1.x, v1.y, v2.x, v2.y, px, py);
            int w1 = edge_fn(v2.x, v2.y, v0.x, v0.y, px, py);
            int w2 = edge_fn(v0.x, v0.y, v1.x, v1.y, px, py);
            if (w0 < 0 || w1 < 0 || w2 < 0) continue;

            int r, g, b;
            if (gouraud) {
                r = (w0 * v0.r + w1 * v1.r + w2 * v2.r) / area;
                g = (w0 * v0.g + w1 * v1.g + w2 * v2.g) / area;
                b = (w0 * v0.b + w1 * v1.b + w2 * v2.b) / area;
            } else {
                r = v0.r; g = v0.g; b = v0.b;
            }

            if (textured) {
                int u = (w0 * v0.u + w1 * v1.u + w2 * v2.u) / area;
                int v = (w0 * v0.v + w1 * v1.v + w2 * v2.v) / area;
                u16 tex = sample_texel(tpage, clut, u, v);
                if (tex == 0) continue;
                int tr = (tex & 0x1F) << 3;
                int tg = ((tex >> 5) & 0x1F) << 3;
                int tb = ((tex >> 10) & 0x1F) << 3;
                if (!raw) {
                    tr = (tr * r) >> 7;
                    tg = (tg * g) >> 7;
                    tb = (tb * b) >> 7;
                }
                int do_semi = semi && ((tex & 0x8000) != 0);
                put_pixel(px, py, tr, tg, tb, do_semi, (tex >> 15) & 1);
            } else {
                put_pixel(px, py, r, g, b, semi, 0);
            }
        }
    }
}

static void draw_line(int x0, int y0, int x1, int y1, int r0, int g0, int b0, int semi) {
    x0 += g_ofs_x; y0 += g_ofs_y;
    x1 += g_ofs_x; y1 += g_ofs_y;
    int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    for (;;) {
        put_pixel(x0, y0, r0, g0, b0, semi, 0);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

static void apply_tpage(u16 tpage) {
    g_cur_tpage = tpage;
    g_semi_trans_mode = (tpage >> 5) & 3;
}

static void execute_gp0_prim(const u32 *p, int len) {
    if (len <= 0) return;
    u32 w0 = p[1];
    u8 code = (u8)(w0 >> 24);
    u8 cmd = code & 0xFC;
    int semi = (code & 2) != 0;
    int raw = (code & 1) != 0;
    u8 r0 = (u8)(w0 & 0xFF), g0 = (u8)((w0 >> 8) & 0xFF), b0 = (u8)((w0 >> 16) & 0xFF);

    /* GPU attribute commands (E1..E6) */
    if (code >= 0xE1 && code <= 0xE6) {
        for (int i = 1; i <= len; i++) {
            u32 c = p[i];
            u8 op = (u8)(c >> 24);
            if (op == 0xE1) {
                apply_tpage((u16)(c & 0xFFFF));
            } else if (op == 0xE3) {
                g_clip_x0 = (int)(c & 0x3FF);
                g_clip_y0 = (int)((c >> 10) & 0x1FF);
            } else if (op == 0xE4) {
                g_clip_x1 = (int)(c & 0x3FF);
                g_clip_y1 = (int)((c >> 10) & 0x1FF);
            } else if (op == 0xE5) {
                int ox = (int)(c & 0x7FF); if (ox & 0x400) ox |= ~0x7FF;
                int oy = (int)((c >> 11) & 0x7FF); if (oy & 0x400) oy |= ~0x7FF;
                g_ofs_x = ox; g_ofs_y = oy;
            }
        }
        return;
    }

    switch (cmd) {
        case 0x20: { /* POLY_F3 */
            const POLY_F3 *pr = (const POLY_F3 *)p;
            TriVert v0 = { pr->x0, pr->y0, r0, g0, b0, 0, 0 };
            TriVert v1 = { pr->x1, pr->y1, r0, g0, b0, 0, 0 };
            TriVert v2 = { pr->x2, pr->y2, r0, g0, b0, 0, 0 };
            draw_triangle(v0, v1, v2, 0, 0, semi, raw, 0, 0);
            break;
        }
        case 0x24: { /* POLY_FT3 */
            const POLY_FT3 *pr = (const POLY_FT3 *)p;
            apply_tpage(pr->tpage);
            TriVert v0 = { pr->x0, pr->y0, r0, g0, b0, pr->u0, pr->v0 };
            TriVert v1 = { pr->x1, pr->y1, r0, g0, b0, pr->u1, pr->v1 };
            TriVert v2 = { pr->x2, pr->y2, r0, g0, b0, pr->u2, pr->v2 };
            draw_triangle(v0, v1, v2, 1, 0, semi, raw, pr->tpage, pr->clut);
            break;
        }
        case 0x28: { /* POLY_F4 */
            const POLY_F4 *pr = (const POLY_F4 *)p;
            TriVert v0 = { pr->x0, pr->y0, r0, g0, b0, 0, 0 };
            TriVert v1 = { pr->x1, pr->y1, r0, g0, b0, 0, 0 };
            TriVert v2 = { pr->x2, pr->y2, r0, g0, b0, 0, 0 };
            TriVert v3 = { pr->x3, pr->y3, r0, g0, b0, 0, 0 };
            draw_triangle(v0, v1, v2, 0, 0, semi, raw, 0, 0);
            draw_triangle(v1, v3, v2, 0, 0, semi, raw, 0, 0);
            break;
        }
        case 0x2C: { /* POLY_FT4 */
            const POLY_FT4 *pr = (const POLY_FT4 *)p;
            apply_tpage(pr->tpage);
            TriVert v0 = { pr->x0, pr->y0, r0, g0, b0, pr->u0, pr->v0 };
            TriVert v1 = { pr->x1, pr->y1, r0, g0, b0, pr->u1, pr->v1 };
            TriVert v2 = { pr->x2, pr->y2, r0, g0, b0, pr->u2, pr->v2 };
            TriVert v3 = { pr->x3, pr->y3, r0, g0, b0, pr->u3, pr->v3 };
            draw_triangle(v0, v1, v2, 1, 0, semi, raw, pr->tpage, pr->clut);
            draw_triangle(v1, v3, v2, 1, 0, semi, raw, pr->tpage, pr->clut);
            break;
        }
        case 0x30: { /* POLY_G3 */
            const POLY_G3 *pr = (const POLY_G3 *)p;
            TriVert v0 = { pr->x0, pr->y0, pr->r0, pr->g0, pr->b0, 0, 0 };
            TriVert v1 = { pr->x1, pr->y1, pr->r1, pr->g1, pr->b1, 0, 0 };
            TriVert v2 = { pr->x2, pr->y2, pr->r2, pr->g2, pr->b2, 0, 0 };
            draw_triangle(v0, v1, v2, 0, 1, semi, raw, 0, 0);
            break;
        }
        case 0x34: { /* POLY_GT3 */
            const POLY_GT3 *pr = (const POLY_GT3 *)p;
            apply_tpage(pr->tpage);
            TriVert v0 = { pr->x0, pr->y0, pr->r0, pr->g0, pr->b0, pr->u0, pr->v0 };
            TriVert v1 = { pr->x1, pr->y1, pr->r1, pr->g1, pr->b1, pr->u1, pr->v1 };
            TriVert v2 = { pr->x2, pr->y2, pr->r2, pr->g2, pr->b2, pr->u2, pr->v2 };
            draw_triangle(v0, v1, v2, 1, 1, semi, raw, pr->tpage, pr->clut);
            break;
        }
        case 0x38: { /* POLY_G4 */
            const POLY_G4 *pr = (const POLY_G4 *)p;
            TriVert v0 = { pr->x0, pr->y0, pr->r0, pr->g0, pr->b0, 0, 0 };
            TriVert v1 = { pr->x1, pr->y1, pr->r1, pr->g1, pr->b1, 0, 0 };
            TriVert v2 = { pr->x2, pr->y2, pr->r2, pr->g2, pr->b2, 0, 0 };
            TriVert v3 = { pr->x3, pr->y3, pr->r3, pr->g3, pr->b3, 0, 0 };
            draw_triangle(v0, v1, v2, 0, 1, semi, raw, 0, 0);
            draw_triangle(v1, v3, v2, 0, 1, semi, raw, 0, 0);
            break;
        }
        case 0x3C: { /* POLY_GT4 */
            const POLY_GT4 *pr = (const POLY_GT4 *)p;
            apply_tpage(pr->tpage);
            TriVert v0 = { pr->x0, pr->y0, pr->r0, pr->g0, pr->b0, pr->u0, pr->v0 };
            TriVert v1 = { pr->x1, pr->y1, pr->r1, pr->g1, pr->b1, pr->u1, pr->v1 };
            TriVert v2 = { pr->x2, pr->y2, pr->r2, pr->g2, pr->b2, pr->u2, pr->v2 };
            TriVert v3 = { pr->x3, pr->y3, pr->r3, pr->g3, pr->b3, pr->u3, pr->v3 };
            draw_triangle(v0, v1, v2, 1, 1, semi, raw, pr->tpage, pr->clut);
            draw_triangle(v1, v3, v2, 1, 1, semi, raw, pr->tpage, pr->clut);
            break;
        }
        case 0x40: { /* LINE_F2 */
            const LINE_F2 *pr = (const LINE_F2 *)p;
            draw_line(pr->x0, pr->y0, pr->x1, pr->y1, r0, g0, b0, semi);
            break;
        }
        case 0x50: { /* LINE_G2 */
            const LINE_G2 *pr = (const LINE_G2 *)p;
            draw_line(pr->x0, pr->y0, pr->x1, pr->y1, pr->r0, pr->g0, pr->b0, semi);
            break;
        }
        case 0x60: { /* TILE */
            const TILE *pr = (const TILE *)p;
            draw_tile(pr->x0, pr->y0, pr->w, pr->h, r0, g0, b0, semi);
            break;
        }
        case 0x64: { /* SPRT */
            const SPRT *pr = (const SPRT *)p;
            draw_sprt(pr->x0, pr->y0, pr->w, pr->h, pr->u0, pr->v0, g_cur_tpage, pr->clut, r0, g0, b0, semi, raw);
            break;
        }
        case 0x68: { /* TILE_1 */
            const TILE_1 *pr = (const TILE_1 *)p;
            draw_tile(pr->x0, pr->y0, 1, 1, r0, g0, b0, semi);
            break;
        }
        case 0x70: { /* TILE_8 */
            const TILE_8 *pr = (const TILE_8 *)p;
            draw_tile(pr->x0, pr->y0, 8, 8, r0, g0, b0, semi);
            break;
        }
        case 0x74: { /* SPRT_8 */
            const SPRT_8 *pr = (const SPRT_8 *)p;
            draw_sprt(pr->x0, pr->y0, 8, 8, pr->u0, pr->v0, g_cur_tpage, pr->clut, r0, g0, b0, semi, raw);
            break;
        }
        case 0x78: { /* TILE_16 */
            const TILE_16 *pr = (const TILE_16 *)p;
            draw_tile(pr->x0, pr->y0, 16, 16, r0, g0, b0, semi);
            break;
        }
        case 0x7C: { /* SPRT_16 */
            const SPRT_16 *pr = (const SPRT_16 *)p;
            draw_sprt(pr->x0, pr->y0, 16, 16, pr->u0, pr->v0, g_cur_tpage, pr->clut, r0, g0, b0, semi, raw);
            break;
        }
        default:
            break;
    }
}

/* ---- PsyQ libgpu API ---- */
int ResetGraph(int mode) {
    if (mode == 0) {
        memset(g_vram, 0, sizeof(g_vram));
        pc_video_ensure_window();
    }
    return 0;
}
long GetVideoMode(void) { return 0; /* MODE_NTSC */ }
int GetODE(void) { return g_vsync_count & 1; }
void SetDispMask(int mask) { g_disp_mask = mask; }

DISPENV *SetDefDispEnv(DISPENV *env, int x, int y, int w, int h) {
    memset(env, 0, sizeof(*env));
    env->disp.x = (s16)x; env->disp.y = (s16)y;
    env->disp.w = (s16)w; env->disp.h = (s16)h;
    env->screen.w = 256; env->screen.h = 240;
    return env;
}

DISPENV *PutDispEnv(DISPENV *env) {
    if (env) {
        g_disp_x = env->disp.x;
        g_disp_y = env->disp.y;
        g_disp_w = env->disp.w;
        g_disp_h = env->disp.h;
        g_is_rgb24 = env->isrgb24;
    }
    pc_video_present();
    return env;
}

int ClearImage(RECT *rect, u_char r, u_char g, u_char b) {
    if (!rect) return 0;
    u16 col = rgb888_to_555(r, g, b, 0);
    for (int y = 0; y < rect->h; y++) {
        int vy = (rect->y + y) & 511;
        for (int x = 0; x < rect->w; x++) {
            int vx = (rect->x + x) & 1023;
            g_vram[vy][vx] = col;
        }
    }
    return 0;
}
int ClearImage2(RECT *rect, u_char r, u_char g, u_char b) { return ClearImage(rect, r, g, b); }

int LoadImage(RECT *rect, u_long *p) {
    if (!rect || !p) return 0;
    const u16 *src = (const u16 *)p;
    for (int y = 0; y < rect->h; y++) {
        int vy = (rect->y + y) & 511;
        for (int x = 0; x < rect->w; x++) {
            int vx = (rect->x + x) & 1023;
            g_vram[vy][vx] = *src++;
        }
    }
    return 0;
}
int LoadImage2(RECT *rect, u_long *p) { return LoadImage(rect, p); }

int StoreImage(RECT *rect, u_long *p) {
    if (!rect || !p) return 0;
    u16 *dst = (u16 *)p;
    for (int y = 0; y < rect->h; y++) {
        int vy = (rect->y + y) & 511;
        for (int x = 0; x < rect->w; x++) {
            int vx = (rect->x + x) & 1023;
            *dst++ = g_vram[vy][vx];
        }
    }
    return 0;
}
int StoreImage2(RECT *rect, u_long *p) { return StoreImage(rect, p); }

int MoveImage(RECT *rect, int x, int y) {
    if (!rect) return 0;
    for (int dy = 0; dy < rect->h; dy++) {
        for (int dx = 0; dx < rect->w; dx++) {
            g_vram[(y + dy) & 511][(x + dx) & 1023] = g_vram[(rect->y + dy) & 511][(rect->x + dx) & 1023];
        }
    }
    return 0;
}
int MoveImage2(RECT *rect, int x, int y) { return MoveImage(rect, x, y); }

u_long *ClearOTag(u_long *ot, int n) {
    for (int i = 0; i < n - 1; i++) ot[i] = (u_long)(uintptr_t)&ot[i + 1];
    if (n > 0) ot[n - 1] = 0x00FFFFFF;
    return ot;
}
u_long *ClearOTagR(u_long *ot, int n) {
    if (n > 0) ot[0] = 0x00FFFFFF;
    for (int i = 1; i < n; i++) ot[i] = (u_long)(uintptr_t)&ot[i - 1];
    return ot;
}

void AddPrim(void *ot, void *p) {
    u_long *ot_w = (u_long *)ot;
    u_long *p_w = (u_long *)p;
    *p_w = (*p_w & 0xFF000000u) | (*ot_w & 0x00FFFFFFu);
    *ot_w = (*ot_w & 0xFF000000u) | ((u_long)(uintptr_t)p_w & 0x00FFFFFFu);
}

void DrawOTagEnv(u_long *p, DRAWENV *env) {
    if (env) {
        g_clip_x0 = env->clip.x;
        g_clip_y0 = env->clip.y;
        g_clip_x1 = env->clip.x + env->clip.w - 1;
        g_clip_y1 = env->clip.y + env->clip.h - 1;
        g_ofs_x = env->ofs[0];
        g_ofs_y = env->ofs[1];
        apply_tpage(env->tpage);
        if (env->isbg) {
            ClearImage(&env->clip, env->r0, env->g0, env->b0);
        }
    }

    int guard = 0;
    u32 hi = (u32)(uintptr_t)p & 0xFF000000u;
    u32 addr = (u32)(uintptr_t)p & 0x00FFFFFFu;
    while (addr != 0 && addr != 0x00FFFFFFu && guard++ < 65536) {
        const u32 *node = (const u32 *)(uintptr_t)(hi | addr);
        u32 tag = node[0];
        int len = (int)(tag >> 24);
        if (len > 0) {
            execute_gp0_prim(node, len);
        }
        addr = tag & 0x00FFFFFFu;
    }

    if (g_drawsync_cb) {
        g_drawsync_cb();
    }
}

int DrawSync(int mode) { (void)mode; return 0; }
u_long DrawSyncCallback(void (*func)(void)) {
    g_drawsync_cb = func;
    return 0;
}

u_short GetClut(int x, int y) { return (u_short)(((y & 0x1FF) << 6) | ((x >> 4) & 0x3F)); }

void SetDrawArea(DR_AREA *p, RECT *r) {
    if (!p || !r) return;
    p->tag = (2u << 24);
    p->code[0] = 0xE3000000u | (r->x & 0x3FF) | ((r->y & 0x1FF) << 10);
    p->code[1] = 0xE4000000u | ((r->x + r->w - 1) & 0x3FF) | (((r->y + r->h - 1) & 0x1FF) << 10);
}
void SetDrawLoad(DR_LOAD *p, RECT *r) { (void)p; (void)r; }
void SetDrawMove(DR_MOVE *p, RECT *r, int x, int y) { (void)p; (void)r; (void)x; (void)y; }
void SetSemiTrans(void *p, int abe) {
    u8 *b = (u8 *)p;
    if (abe) b[7] |= 2; else b[7] &= (u8)~2;
}

/* ---- Real TIM parser (OpenTIM / ReadTIM) ---- */
static const u32 *g_tim_ptr = NULL;

int OpenTIM(u_long *addr) {
    g_tim_ptr = (const u32 *)addr;
    return (g_tim_ptr && (g_tim_ptr[0] & 0xFF) == 0x10) ? 0 : -1;
}

TIM_IMAGE *ReadTIM(TIM_IMAGE *timimg) {
    if (!g_tim_ptr || !timimg) return NULL;
    if ((g_tim_ptr[0] & 0xFF) != 0x10) {
        g_tim_ptr = NULL;
        return NULL;
    }
    u32 flags = g_tim_ptr[1];
    const u8 *cur = (const u8 *)(g_tim_ptr + 2);
    memset(timimg, 0, sizeof(*timimg));
    timimg->mode = flags;

    if (flags & 8) { /* has CLUT */
        u32 clen = *(const u32 *)cur;
        timimg->crect = (RECT *)(cur + 4);
        timimg->caddr = (u_long *)(cur + 12);
        cur += clen;
    }
    u32 plen = *(const u32 *)cur;
    timimg->prect = (RECT *)(cur + 4);
    timimg->paddr = (u_long *)(cur + 12);
    cur += plen;

    g_tim_ptr = (const u32 *)cur;
    return timimg;
}

/* ---- VSync (60 FPS pacing + Win32 message pump + keyboard pad poll) ---- */
int VSync(int mode) {
    pc_video_ensure_window();
    pc_pump_messages();
    pc_pad_poll();

    if (mode == -1) return g_vsync_count;
    int wait_frames = (mode <= 0) ? 1 : mode;
    for (int i = 0; i < wait_frames; i++) {
        DWORD now = timeGetTime();
        DWORD elapsed = now - g_last_frame_ms;
        if (elapsed < 16) {
            Sleep(16 - elapsed);
        }
        g_last_frame_ms = timeGetTime();
        g_vsync_count++;
        g_frame_count++;
        extern void pc_memcard_tick(void);
        pc_memcard_tick();
        { extern void pc_mods_tick(void); pc_mods_tick(); }
        if (g_vsync_cb) {
            g_vsync_cb();
        }
        pc_pump_messages();
    }
    return g_vsync_count;
}

int VSyncCallback(void (*f)(void)) {
    g_vsync_cb = f;
    return 0;
}

/* ---- libpad ---- */
void PadInitDirect(unsigned char *pad1, unsigned char *pad2) {
    g_pad_buf[0] = pad1;
    g_pad_buf[1] = pad2;
    pc_pad_poll();
}
void PadStartCom(void) {}
void PadStopCom(void) {}
int PadGetState(int port) {
    if (port == 0) return PadStateStable;
    if (port == 1 && g_pad2_connected) return PadStateStable;
    return PadStateDiscon;
}
int PadInfoMode(int port, int term, int offs) {
    (void)offs;
    if (port == 1 && !g_pad2_connected) return 0;
    if (port > 1) return 0;
    if (term == InfoModeCurID) return 4; /* Digital pad */
    if (term == InfoModeCurExID) return 4;
    return 0;
}
int PadInfoAct(int port, int actno, int term) { (void)port; (void)actno; (void)term; return 0; }
int PadSetMainMode(int socket, int offs, int lock) { (void)socket; (void)offs; (void)lock; return 1; }
void PadSetAct(int port, unsigned char *data, int len) { (void)port; (void)data; (void)len; }
int PadSetActAlign(int port, unsigned char *data) { (void)port; (void)data; return 1; }
