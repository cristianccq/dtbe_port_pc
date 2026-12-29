/* Digimon Rumble Arena PC launcher: prepares the game data from the user's own disc image (.cue/.bin), turns the
 * mods of mods/mods.ini on and off and starts DigimonRumbleArena.exe. Everything lives next to this exe:
 *   assets/us/  disks/us/  mods/mods.ini  launcher.ini (last image chosen) */

#define WIN32_LEAN_AND_MEAN
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>
#include <stdio.h>
#include <wchar.h>
#include "extract.h"

#define GAME_EXE L"DigimonRumbleArena.exe"

enum {
    ID_PATH = 100,
    ID_BROWSE,
    ID_PREPARE,
    ID_PLAY,
    ID_FOLDER,
    ID_STATUS,
    ID_PROGRESS,
    ID_MOD_FIRST = 200,
};

#define WM_APP_PROGRESS (WM_APP + 1)
#define WM_APP_DONE (WM_APP + 2)

typedef struct {
    const char *key;
    const wchar_t *label;
    int value;
    HWND check;
} Mod;

static Mod MODS[] = {
    {"skullgreymon", L"SkullGreymon jugable (casilla central de la seleccion, con su Dark Shot)", 1, NULL},
    {"unlock_all", L"Desbloquear todos los personajes y arenas", 1, NULL},
};
#define MOD_COUNT ((int)(sizeof(MODS) / sizeof(MODS[0])))

static HINSTANCE g_inst;
static HWND g_wnd, g_path, g_status, g_progress, g_prepare, g_play, g_browse;
static HFONT g_font, g_title_font;
static wchar_t g_dir[MAX_PATH];
static volatile LONG g_busy;
static char g_error[1024];
static wchar_t g_message[256];

static void path_in_dir(wchar_t *out, const wchar_t *rel) {
    swprintf(out, MAX_PATH, L"%ls%ls", g_dir, rel);
}

static int file_exists(const wchar_t *rel) {
    wchar_t p[MAX_PATH];
    path_in_dir(p, rel);
    DWORD a = GetFileAttributesW(p);
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

static int game_data_ready(void) {
    return file_exists(L"assets\\us\\ascii.tim") && file_exists(L"assets\\us\\bin\\title.bin") &&
           file_exists(L"disks\\us\\A.XAP") && file_exists(L"disks\\us\\A.STR");
}

/* mods/mods.ini: key=0/1 lines; unknown keys and comments are kept as they are */
static void load_mods(void) {
    wchar_t p[MAX_PATH];
    char line[512];
    path_in_dir(p, L"mods\\mods.ini");
    FILE *f = _wfopen(p, L"rb");
    if (!f) return;
    while (fgets(line, sizeof(line), f)) {
        char *s = line;
        while (*s == ' ' || *s == '\t') s++;
        for (int i = 0; i < MOD_COUNT; i++) {
            size_t n = strlen(MODS[i].key);
            if (strncmp(s, MODS[i].key, n) == 0) {
                char *q = s + n;
                while (*q == ' ' || *q == '\t') q++;
                if (*q == '=') {
                    q++;
                    while (*q == ' ' || *q == '\t') q++;
                    MODS[i].value = *q == '1';
                }
            }
        }
    }
    fclose(f);
}

static void save_mods(void) {
    wchar_t p[MAX_PATH], dir[MAX_PATH];
    char lines[64][512];
    int count = 0, written[16] = {0};
    path_in_dir(p, L"mods\\mods.ini");
    FILE *f = _wfopen(p, L"rb");
    if (f) {
        while (count < 64 && fgets(lines[count], sizeof(lines[0]), f)) count++;
        fclose(f);
    }
    path_in_dir(dir, L"mods");
    CreateDirectoryW(dir, NULL);
    f = _wfopen(p, L"wb");
    if (!f) return;
    if (count == 0) {
        fputs("; Activa (1) o desactiva (0) cada mod. Se lee al iniciar el juego.\r\n"
              "; El launcher (DigimonRumbleArenaLauncher.exe) lo edita por ti.\r\n[mods]\r\n", f);
    }
    for (int l = 0; l < count; l++) {
        char *s = lines[l];
        while (*s == ' ' || *s == '\t') s++;
        int replaced = 0;
        for (int i = 0; i < MOD_COUNT; i++) {
            size_t n = strlen(MODS[i].key);
            char c = s[n];
            if (strncmp(s, MODS[i].key, n) == 0 && (c == '=' || c == ' ' || c == '\t')) {
                fprintf(f, "%s=%d\r\n", MODS[i].key, MODS[i].value);
                written[i] = replaced = 1;
                break;
            }
        }
        if (!replaced) fputs(lines[l], f);
    }
    for (int i = 0; i < MOD_COUNT; i++)
        if (!written[i]) fprintf(f, "%s=%d\r\n", MODS[i].key, MODS[i].value);
    fclose(f);
}

static void load_settings(void) {
    wchar_t p[MAX_PATH], image[MAX_PATH];
    path_in_dir(p, L"launcher.ini");
    GetPrivateProfileStringW(L"launcher", L"image", L"", image, MAX_PATH, p);
    SetWindowTextW(g_path, image);
}

static void save_settings(void) {
    wchar_t p[MAX_PATH], image[MAX_PATH];
    path_in_dir(p, L"launcher.ini");
    GetWindowTextW(g_path, image, MAX_PATH);
    WritePrivateProfileStringW(L"launcher", L"image", image, p);
}

static void refresh(void) {
    int ready = game_data_ready(), busy = g_busy != 0;
    if (!busy) {
        SetWindowTextW(g_status, ready ? L"Datos del juego: listos. Pulsa JUGAR."
                                       : L"Datos del juego: no encontrados. Elige tu .cue/.bin y pulsa "
                                         L"\"Preparar juego\".");
        SendMessageW(g_progress, PBM_SETPOS, ready ? 100 : 0, 0);
    }
    EnableWindow(g_prepare, !busy);
    EnableWindow(g_browse, !busy);
    EnableWindow(g_path, !busy);
    EnableWindow(g_play, ready && !busy && file_exists(GAME_EXE));
    SetWindowTextW(g_prepare, ready ? L"Volver a preparar" : L"Preparar juego");
}

static void on_progress(void *user, int percent, const char *message) {
    (void)user;
    static wchar_t buf[256];
    MultiByteToWideChar(CP_UTF8, 0, message, -1, buf, 256);
    wcscpy(g_message, buf);
    PostMessageW(g_wnd, WM_APP_PROGRESS, (WPARAM)percent, 0);
}

static DWORD WINAPI extract_thread(LPVOID arg) {
    wchar_t *image = (wchar_t *)arg;
    char image8[MAX_PATH * 3], dir8[MAX_PATH * 3];
    WideCharToMultiByte(CP_UTF8, 0, image, -1, image8, sizeof(image8), NULL, NULL);
    WideCharToMultiByte(CP_UTF8, 0, g_dir, -1, dir8, sizeof(dir8), NULL, NULL);
    int rc = extract_game(image8, dir8, on_progress, NULL, g_error, sizeof(g_error));
    free(image);
    PostMessageW(g_wnd, WM_APP_DONE, (WPARAM)rc, 0);
    return 0;
}

static void browse(void) {
    wchar_t file[MAX_PATH];
    OPENFILENAMEW ofn;
    GetWindowTextW(g_path, file, MAX_PATH);
    memset(&ofn, 0, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = g_wnd;
    ofn.lpstrFilter = L"Imagen de disco (*.cue;*.bin;*.iso)\0*.cue;*.bin;*.iso\0Todos los archivos\0*.*\0";
    ofn.lpstrFile = file;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrTitle = L"Elige el .cue (o el .bin) de Digimon Rumble Arena (USA)";
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY;
    if (GetOpenFileNameW(&ofn)) {
        SetWindowTextW(g_path, file);
        save_settings();
    }
}

static void prepare(void) {
    wchar_t image[MAX_PATH];
    GetWindowTextW(g_path, image, MAX_PATH);
    if (image[0] == 0) {
        browse();
        GetWindowTextW(g_path, image, MAX_PATH);
        if (image[0] == 0) return;
    }
    save_settings();
    InterlockedExchange(&g_busy, 1);
    refresh();
    SendMessageW(g_progress, PBM_SETPOS, 0, 0);
    HANDLE t = CreateThread(NULL, 0, extract_thread, _wcsdup(image), 0, NULL);
    if (t) CloseHandle(t);
}

static void play(void) {
    wchar_t exe[MAX_PATH];
    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    for (int i = 0; i < MOD_COUNT; i++) MODS[i].value = SendMessageW(MODS[i].check, BM_GETCHECK, 0, 0) == BST_CHECKED;
    save_mods();
    path_in_dir(exe, GAME_EXE);
    memset(&si, 0, sizeof(si));
    si.cb = sizeof(si);
    if (!CreateProcessW(exe, NULL, NULL, NULL, FALSE, 0, NULL, g_dir, &si, &pi)) {
        MessageBoxW(g_wnd, L"No se pudo iniciar " GAME_EXE L".\nDebe estar en la misma carpeta que el launcher.",
                    L"Digimon Rumble Arena", MB_ICONERROR);
        return;
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    PostMessageW(g_wnd, WM_CLOSE, 0, 0);
}

static HWND make(const wchar_t *cls, const wchar_t *text, DWORD style, int x, int y, int w, int h, int id) {
    HWND c = CreateWindowExW(0, cls, text, WS_CHILD | WS_VISIBLE | style, x, y, w, h, g_wnd,
                             (HMENU)(INT_PTR)id, g_inst, NULL);
    SendMessageW(c, WM_SETFONT, (WPARAM)g_font, TRUE);
    return c;
}

static void create_controls(void) {
    const int W = 560, M = 16;
    HWND title = make(L"STATIC", L"DIGIMON RUMBLE ARENA", SS_LEFT, M, 12, W - 2 * M, 30, -1);
    SendMessageW(title, WM_SETFONT, (WPARAM)g_title_font, TRUE);
    make(L"STATIC", L"Port nativo para PC (USA, SLUS-01404). Necesitas tu propia copia del juego.", SS_LEFT, M, 44,
         W - 2 * M, 18, -1);

    make(L"BUTTON", L"1. Datos del juego", BS_GROUPBOX, M - 6, 70, W - 2 * M + 12, 128, -1);
    make(L"STATIC", L"Imagen del disco (.cue o .bin):", SS_LEFT, M + 6, 92, 300, 18, -1);
    g_path = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"", WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL | WS_TABSTOP, M + 6,
                             112, W - 2 * M - 112, 24, g_wnd, (HMENU)ID_PATH, g_inst, NULL);
    SendMessageW(g_path, WM_SETFONT, (WPARAM)g_font, TRUE);
    g_browse = make(L"BUTTON", L"Examinar...", BS_PUSHBUTTON | WS_TABSTOP, W - M - 100, 111, 94, 26, ID_BROWSE);
    g_prepare = make(L"BUTTON", L"Preparar juego", BS_PUSHBUTTON | WS_TABSTOP, M + 6, 146, 140, 30, ID_PREPARE);
    g_progress = make(PROGRESS_CLASSW, L"", PBS_SMOOTH, M + 156, 151, W - 2 * M - 162, 20, ID_PROGRESS);
    SendMessageW(g_progress, PBM_SETRANGE, 0, MAKELPARAM(0, 100));
    g_status = make(L"STATIC", L"", SS_LEFT | SS_ENDELLIPSIS, M + 6, 178, W - 2 * M - 12, 18, ID_STATUS);

    int y = 208;
    make(L"BUTTON", L"2. Mods", BS_GROUPBOX, M - 6, y, W - 2 * M + 12, 26 + MOD_COUNT * 26, -1);
    for (int i = 0; i < MOD_COUNT; i++) {
        MODS[i].check = make(L"BUTTON", MODS[i].label, BS_AUTOCHECKBOX | WS_TABSTOP, M + 6, y + 22 + i * 26,
                             W - 2 * M - 12, 22, ID_MOD_FIRST + i);
        SendMessageW(MODS[i].check, BM_SETCHECK, MODS[i].value ? BST_CHECKED : BST_UNCHECKED, 0);
    }
    y += 26 + MOD_COUNT * 26 + 12;
    make(L"BUTTON", L"Abrir carpeta", BS_PUSHBUTTON | WS_TABSTOP, M - 6, y, 120, 36, ID_FOLDER);
    g_play = make(L"BUTTON", L"JUGAR", BS_DEFPUSHBUTTON | WS_TABSTOP, W - M - 154, y, 160, 36, ID_PLAY);
    SendMessageW(g_play, WM_SETFONT, (WPARAM)g_title_font, TRUE);
}

static LRESULT CALLBACK wnd_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_COMMAND:
        switch (LOWORD(wp)) {
        case ID_BROWSE:
            browse();
            return 0;
        case ID_PREPARE:
            prepare();
            return 0;
        case ID_PLAY:
            play();
            return 0;
        case ID_FOLDER:
            ShellExecuteW(h, L"open", g_dir, NULL, NULL, SW_SHOWNORMAL);
            return 0;
        default:
            if (LOWORD(wp) >= ID_MOD_FIRST && LOWORD(wp) < ID_MOD_FIRST + MOD_COUNT) {
                for (int i = 0; i < MOD_COUNT; i++)
                    MODS[i].value = SendMessageW(MODS[i].check, BM_GETCHECK, 0, 0) == BST_CHECKED;
                save_mods();
            }
        }
        break;
    case WM_APP_PROGRESS:
        SendMessageW(g_progress, PBM_SETPOS, wp, 0);
        SetWindowTextW(g_status, g_message);
        return 0;
    case WM_APP_DONE:
        InterlockedExchange(&g_busy, 0);
        refresh();
        if ((int)wp == 0) {
            MessageBoxW(h, L"Juego preparado. Ya puedes pulsar JUGAR.", L"Digimon Rumble Arena", MB_ICONINFORMATION);
        } else {
            wchar_t err[1024];
            MultiByteToWideChar(CP_UTF8, 0, g_error, -1, err, 1024);
            SetWindowTextW(g_status, L"No se pudo preparar el juego.");
            MessageBoxW(h, err, L"Digimon Rumble Arena", MB_ICONERROR);
        }
        return 0;
    case WM_CTLCOLORSTATIC:
        SetBkMode((HDC)wp, TRANSPARENT);
        return (LRESULT)GetSysColorBrush(COLOR_WINDOW);
    case WM_CLOSE:
        if (g_busy && MessageBoxW(h, L"Se estan preparando los datos. Salir igualmente?", L"Digimon Rumble Arena",
                                  MB_YESNO | MB_ICONQUESTION) != IDYES)
            return 0;
        break;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE prev, PWSTR cmd, int show) {
    (void)prev;
    (void)cmd;
    INITCOMMONCONTROLSEX icc = {sizeof(icc), ICC_PROGRESS_CLASS | ICC_STANDARD_CLASSES};
    WNDCLASSW wc;
    MSG m;
    RECT r = {0, 0, 560, 0};
    int len;

    g_inst = inst;
    InitCommonControlsEx(&icc);
    len = (int)GetModuleFileNameW(NULL, g_dir, MAX_PATH);
    while (len > 0 && g_dir[len - 1] != L'\\' && g_dir[len - 1] != L'/') len--;
    g_dir[len] = 0;

    NONCLIENTMETRICSW ncm;
    ncm.cbSize = sizeof(ncm);
    SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0);
    g_font = CreateFontIndirectW(&ncm.lfMessageFont);
    LOGFONTW lf = ncm.lfMessageFont;
    lf.lfHeight = lf.lfHeight * 18 / 10;
    lf.lfWeight = FW_BOLD;
    g_title_font = CreateFontIndirectW(&lf);

    memset(&wc, 0, sizeof(wc));
    wc.lpfnWndProc = wnd_proc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = GetSysColorBrush(COLOR_WINDOW);
    wc.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(1));
    wc.lpszClassName = L"DraLauncher";
    RegisterClassW(&wc);

    load_mods();
    r.bottom = 208 + 26 + MOD_COUNT * 26 + 12 + 36 + 16;
    AdjustWindowRect(&r, WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX, FALSE);
    g_wnd = CreateWindowExW(0, wc.lpszClassName, L"Digimon Rumble Arena - Launcher",
                            WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX, CW_USEDEFAULT, CW_USEDEFAULT,
                            r.right - r.left, r.bottom - r.top, NULL, NULL, inst, NULL);
    create_controls();
    load_settings();
    save_mods();
    refresh();
    ShowWindow(g_wnd, show);
    UpdateWindow(g_wnd);

    while (GetMessageW(&m, NULL, 0, 0) > 0) {
        if (!IsDialogMessageW(g_wnd, &m)) {
            TranslateMessage(&m);
            DispatchMessageW(&m);
        }
    }
    return 0;
}
