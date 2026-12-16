/*
 * peggle-pad: gamepad (XInput) controls for Peggle Deluxe / Peggle Nights /
 * Peggle World of Warcraft Edition.
 *
 * Built as wsock32.dll and placed next to Peggle.exe.
 *
 * Why wsock32: Peggle.exe is only a PopCap DRM shell. It unpacks the real
 * game to C:\ProgramData\PopCap Games\<game>\popcapgame1.exe and runs it
 * from there, so a ddraw.dll in the game folder is never loaded. The shell
 * itself imports wsock32.dll (WSAStartup/WSACleanup), which is not a
 * KnownDLL, so Windows takes ours from the game folder. The shell stays
 * alive while the game runs; from there we read the pad and post mouse and
 * key messages to the game window of the child process.
 *
 * Controls (as on Xbox 360):
 *   - Left stick left/right: turn the cannon.
 *   - LT or RT (hold):       slow, precise turning with the left stick.
 *   - LB / RB, D-pad left / right: turn in tiny steps (hold to glide).
 *   - A:         fire / click.
 *   - X (hold):  speed up (right mouse button).
 *   - B, Start:  Escape (back / pause menu).
 *   - Right stick: free cursor for menus.
 *
 * Settings: peggle-pad.ini next to Peggle.exe (created on first run).
 * Log:      peggle-pad.log next to Peggle.exe (rewritten on every start).
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <tlhelp32.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "version.h"

#define PI 3.14159265358979

/* Exported marker (ordinal 3000, not in the real wsock32.dll): install.ps1
   tells our DLL apart from any other wsock32.dll by it and by the version
   resource. */
const char *PegglePadVersion(void) { return PP_PRODUCT " " PP_VERSION; }

/* ---------- log ---------- */

static HINSTANCE g_inst;       /* this DLL */
static char g_dir[MAX_PATH];   /* folder this DLL is in (the game folder), with trailing \ */
static FILE *g_log;

static void open_log(const char *mode)
{
    char lp[MAX_PATH], *slash;
    GetModuleFileNameA(g_inst, g_dir, MAX_PATH);
    slash = strrchr(g_dir, '\\');
    if (slash) slash[1] = 0;
    lstrcpyA(lp, g_dir);
    lstrcatA(lp, "peggle-pad.log");
    g_log = fopen(lp, mode);
}

static void logf_(const char *fmt, ...)
{
    va_list ap;
    SYSTEMTIME t;
    if (!g_log) return;
    GetLocalTime(&t);
    fprintf(g_log, "%02d:%02d:%02d.%03d ", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
    va_start(ap, fmt);
    vfprintf(g_log, fmt, ap);
    va_end(ap);
    fputc('\n', g_log);
    fflush(g_log);
}

/* ---------- XInput, loaded dynamically ---------- */

typedef struct {
    WORD  wButtons;
    BYTE  bLeftTrigger, bRightTrigger;
    SHORT sThumbLX, sThumbLY, sThumbRX, sThumbRY;
} PAD_GAMEPAD;
typedef struct { DWORD dwPacketNumber; PAD_GAMEPAD Gamepad; } PAD_STATE;
typedef DWORD (WINAPI *XInputGetState_t)(DWORD, PAD_STATE*);

#define BTN_DPAD_UP    0x0001
#define BTN_DPAD_DOWN  0x0002
#define BTN_DPAD_LEFT  0x0004
#define BTN_DPAD_RIGHT 0x0008
#define BTN_START      0x0010
#define BTN_BACK       0x0020
#define BTN_LB         0x0100
#define BTN_RB         0x0200
#define BTN_A          0x1000
#define BTN_B          0x2000
#define BTN_X          0x4000
#define BTN_Y          0x8000

static XInputGetState_t g_get_state;

static int load_xinput(void)
{
    static const char *names[] = { "xinput1_4.dll", "xinput1_3.dll", "xinput9_1_0.dll" };
    for (int i = 0; i < 3; i++) {
        HMODULE m = LoadLibraryA(names[i]);
        if (m) {
            FARPROC f = GetProcAddress(m, "XInputGetState");
            if (f) {
                g_get_state = (XInputGetState_t)f;
                logf_("xinput: using %s", names[i]);
                return 1;
            }
        }
    }
    logf_("xinput: no XInput DLL could be loaded");
    return 0;
}

/* Reads the pad in use. Any of the four slots works: the slot that last
   changed wins, so it does not matter which slot the controller got. */
static int read_pad(PAD_STATE *out, DWORD now_ms)
{
    static int connected[4], active = -1;
    static DWORD last_pkt[4], next_probe[4];
    static PAD_STATE st[4];

    for (int i = 0; i < 4; i++) {
        DWORD r;
        /* Empty slots are asked ten times a second (about 15 us each with
           xinput1_4). Once a second was too seldom: a button pressed within
           the first second after a controller came on was never seen. */
        if (!connected[i] && (int)(now_ms - next_probe[i]) < 0) continue;
        ZeroMemory(&st[i], sizeof st[i]);
        r = g_get_state(i, &st[i]);
        if (r == 0) {
            if (!connected[i]) {
                logf_("pad: controller connected in slot %d", i);
                connected[i] = 1;
                last_pkt[i] = st[i].dwPacketNumber;
                /* A controller that has just connected is the one about to be
                   used. Waiting for its next packet would lose a button that
                   is already down in its first state: the press comes with
                   the connection, and the next packet is the release. */
                if (active != i) { if (active >= 0) logf_("pad: now using slot %d", i); active = i; }
            } else if (st[i].dwPacketNumber != last_pkt[i]) {
                last_pkt[i] = st[i].dwPacketNumber;
                if (active != i) { logf_("pad: now using slot %d", i); active = i; }
            }
        } else {
            if (connected[i]) {
                logf_("pad: controller in slot %d disconnected", i);
                connected[i] = 0;
                if (active == i) {
                    active = -1;
                    for (int j = 0; j < 4; j++) if (connected[j]) active = j;
                }
            }
            next_probe[i] = now_ms + 100;
        }
    }
    if (active < 0) return 0;
    *out = st[active];
    return 1;
}

/* ---------- settings ---------- */

static struct {
    int    game_w, game_h;     /* logical game resolution */
    double cannon_x, cannon_y; /* cannon pivot in game coords */
    double radius;             /* distance of the virtual aim point */
    double min_deg, max_deg;   /* aim limits, 0 = straight down, + = right */
    double aim_deg_per_sec;    /* left stick turn speed at full tilt */
    double slow_factor;        /* turn speed multiplier while a trigger is held */
    double step_deg;           /* one LB/RB/D-pad tap */
    double step_repeat_deg_per_sec; /* glide speed while LB/RB/D-pad is held */
    double deadzone;           /* 0..1 */
    double cursor_speed;       /* menu cursor px/sec at full tilt */
    int    move_real_cursor;   /* 1 = also SetCursorPos */
    int    stretch;            /* 1 = picture fills the window, 0 = keeps 4:3 */
    int    presenter;          /* 1 = show the picture ourselves (upscaling, filled sides) */
    int    vsync;              /* 1 = wait for the screen refresh when showing a picture */
    int    borderless;         /* 1 = borderless window as large as the monitor */
    int    window_w, window_h; /* with borderless off: client size to set, 0 = leave */
    double load_speed;         /* game clock multiplier while the loading screen is up, 1 = off */
    int    overlay;            /* 0 = off, 1 = focus ring and hints, 2 = also when the game is not active */
    int    hide_cursor;        /* 1 = hide the mouse pointer while the controller is in use */
    int    norwegian;          /* hint language: 1 = Norwegian, 0 = English */
    int    debug_no_d3d;       /* test: behave as if Direct3D 11 were missing */
    int    debug_lose_s, debug_rebuild_fails;   /* test: lose the device after N s / let N rebuilds fail */
} cfg;


/* Wine (and Proton) exports wine_get_version from its ntdll. */
static int running_under_wine(void)
{
    HMODULE nt = GetModuleHandleA("ntdll.dll");
    return nt && GetProcAddress(nt, "wine_get_version") != NULL;
}

static void load_config(void)
{
    char ini[MAX_PATH], buf[64];
    lstrcpyA(ini, g_dir);
    lstrcatA(ini, "peggle-pad.ini");

    if (GetFileAttributesA(ini) == INVALID_FILE_ATTRIBUTES) {
        /* Written in Windows-1252 (what GetPrivateProfileString reads). The
           settings a player might touch come first. */
        FILE *f = fopen(ini, "w");
        if (f) {
            fputs("; peggle-pad " PP_VERSION ": controller support for Peggle Deluxe, Peggle Nights and Peggle World of Warcraft Edition.\n"
                  "; Change a value, save the file and restart the game. 1 = on, 0 = off.\n"
                  "; Delete this file to get the defaults back (it is written again the next time the game starts).\n"
                  "; The log from the last start is next to it: peggle-pad.log\n"
                  "\n"
                  "[pad]\n"
                  "; ---------- Picture (Windows only; always off on Linux / Steam Deck, where gamescope scales) ----------\n"
                  "; Own picture: sharp full-screen upscaling, blurred sides instead of black bars, smooth frame rate.\n"
                  "; 0 = the game's own picture.\n"
                  "Presenter=1\n"
                  "; Borderless window as large as the screen. 0 = normal window with the size below.\n"
                  "Borderless=1\n"
                  "; Window size when Borderless=0 (0 = let the game decide).\n"
                  "WindowWidth=0\n"
                  "WindowHeight=0\n"
                  "; Wait for the screen refresh: smooth frames without tearing. 0 = off.\n"
                  "VSync=1\n"
                  "\n"
                  "; ---------- Controller UI ----------\n"
                  "; Glowing frame around the selected button and button hints with Xbox symbols. 0 = off.\n"
                  "; Needs Presenter=1 (Windows). Off by default: the controller works just as well without it.\n"
                  "Overlay=0\n"
                  "; Language of the button hints: auto (from Windows), en or no.\n"
                  "Language=auto\n"
                  "; Hide the mouse pointer while the controller is in use (it comes back when the mouse moves).\n"
                  "HideCursor=1\n"
                  "\n"
                  "; ---------- Other ----------\n"
                  "; How many times faster the loading screen runs. 1 = as the original.\n"
                  "LoadSpeed=20\n"
                  "; Steam's in-game overlay drawing (Shift+Tab, notifications, Steam's FPS counter). 0 = off, 1 = on.\n"
                  "SteamOverlay=0\n"
                  "\n"
                  "; ---------- Aiming ----------\n"
                  "; How fast the cannon turns with the left stick, in degrees per second.\n"
                  "AimDegPerSec=120\n"
                  "; Speed while LT or RT is held (0.25 = a quarter).\n"
                  "SlowFactor=0.25\n"
                  "; One press of LB/RB or the D-pad, in degrees, and the speed while the button is held.\n"
                  "StepDeg=0.2\n"
                  "StepRepeatDegPerSec=4\n"
                  "; How far the stick must move before it counts (0 to 1).\n"
                  "Deadzone=0.30\n"
                  "; Speed of the free pointer on the right stick (game pixels per second).\n"
                  "MenuCursorSpeed=700\n"
                  "\n"
                  "; ---------- Technical (normally left alone) ----------\n"
                  "; The cannon's centre and the distance to the aim point, in the game's 800x600 coordinates.\n"
                  "CannonX=400\n"
                  "CannonY=80\n"
                  "Radius=260\n"
                  "; The furthest the cannon can turn (0 = straight down).\n"
                  "MinAngle=-88\n"
                  "MaxAngle=88\n"
                  "; Also move the real mouse pointer (the game only accepts clicks when it is over the window).\n"
                  "MoveRealCursor=1\n"
                  "; 1 = the picture is stretched to the whole window instead of keeping 4:3 (only without Presenter).\n"
                  "Stretch=0\n", f);
            fclose(f);
        }
    }
#define RD(key, def) (GetPrivateProfileStringA("pad", key, def, buf, sizeof buf, ini), atof(buf))
    cfg.game_w = 800; cfg.game_h = 600;
    cfg.cannon_x         = RD("CannonX", "400");
    cfg.cannon_y         = RD("CannonY", "80");
    cfg.radius           = RD("Radius", "260");
    cfg.min_deg          = RD("MinAngle", "-88");
    cfg.max_deg          = RD("MaxAngle", "88");
    cfg.aim_deg_per_sec  = RD("AimDegPerSec", "120");
    cfg.slow_factor      = RD("SlowFactor", "0.25");
    cfg.step_deg         = RD("StepDeg", "0.2");
    cfg.step_repeat_deg_per_sec = RD("StepRepeatDegPerSec", "4");
    cfg.deadzone         = RD("Deadzone", "0.30");
    cfg.cursor_speed     = RD("MenuCursorSpeed", "700");
    cfg.move_real_cursor = (int)RD("MoveRealCursor", "1");
    cfg.stretch          = (int)RD("Stretch", "0");
    cfg.overlay          = (int)RD("Overlay", "0");
    {
        /* hint language: Language=en / no, otherwise the Windows UI language */
        char lang[16];
        GetPrivateProfileStringA("pad", "Language", "auto", lang, sizeof lang, ini);
        if (!lstrcmpiA(lang, "no") || !lstrcmpiA(lang, "nb") || !lstrcmpiA(lang, "nn")) cfg.norwegian = 1;
        else if (!lstrcmpiA(lang, "en")) cfg.norwegian = 0;
        else cfg.norwegian = PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_NORWEGIAN;
    }
    cfg.load_speed       = RD("LoadSpeed", "20");
    cfg.presenter        = (int)RD("Presenter", "1");
    cfg.borderless       = (int)RD("Borderless", "1");
    cfg.vsync            = (int)RD("VSync", "1");
    cfg.window_w         = (int)RD("WindowWidth", "0");
    cfg.window_h         = (int)RD("WindowHeight", "0");
    cfg.hide_cursor      = (int)RD("HideCursor", "1");
#undef RD
    /* test switches, not in the written ini: [debug] NoD3D11=1 acts as if
       Direct3D 11 could not be started (the game's own picture must remain) */
    cfg.debug_no_d3d     = GetPrivateProfileIntA("debug", "NoD3D11", 0, ini);
    /* [debug] LoseDevice=N: N seconds after the first picture, act once as if
       the Direct3D device was lost (it must be rebuilt). RebuildFails=N:
       then let that many rebuilds fail (the presenter must keep trying) */
    cfg.debug_lose_s     = GetPrivateProfileIntA("debug", "LoseDevice", 0, ini);
    cfg.debug_rebuild_fails = GetPrivateProfileIntA("debug", "RebuildFails", 0, ini);
    if (running_under_wine() && !GetPrivateProfileIntA("debug", "WinePresenter", 0, ini) && (cfg.presenter || cfg.overlay)) {
        /* Steam box (Proton under gamescope), 16.12.2026: our Direct3D 11
           swap chain on the game window made gamescope itself fault on the GPU
           (amdgpu page fault in gamescope-xwm, then a hard GPU reset that took
           the whole TV session down). The layered hint window is shown by
           gamescope as an opaque full-screen window over the game. Both off;
           gamescope scales the game's own picture. [debug] WinePresenter=1
           keeps the ini values, for testing only. */
        logf_("config: running under Wine/Proton, own picture and hint window off (Presenter=%d Overlay=%d in the ini)",
              cfg.presenter, cfg.overlay);
        cfg.presenter = 0;
        cfg.overlay = 0;
    }
    logf_("config: presenter=%d borderless=%d vsync=%d overlay=%d hidecursor=%d loadspeed=%.0f realcursor=%d stretch=%d "
          "cannon=(%.0f,%.0f) radius=%.0f deadzone=%.2f%s",
          cfg.presenter, cfg.borderless, cfg.vsync, cfg.overlay, cfg.hide_cursor, cfg.load_speed, cfg.move_real_cursor,
          cfg.stretch, cfg.cannon_x, cfg.cannon_y, cfg.radius, cfg.deadzone,
          cfg.debug_no_d3d ? " [debug: NoD3D11]" : "");
    if (cfg.debug_lose_s || cfg.debug_rebuild_fails)
        logf_("config: [debug] LoseDevice=%d RebuildFails=%d", cfg.debug_lose_s, cfg.debug_rebuild_fails);
}

/* ---------- finding the game window ---------- */

static HWND  g_hwnd;
static DWORD g_pids[16];   /* this process and its children */
static int   g_npids;

static void collect_pids(void)
{
    DWORD self = GetCurrentProcessId();
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    g_npids = 0;
    g_pids[g_npids++] = self;
    if (snap != INVALID_HANDLE_VALUE) {
        PROCESSENTRY32 pe;
        pe.dwSize = sizeof pe;
        if (Process32First(snap, &pe)) {
            do {
                if (pe.th32ParentProcessID == self && g_npids < 16)
                    g_pids[g_npids++] = pe.th32ProcessID;
            } while (Process32Next(snap, &pe));
        }
        CloseHandle(snap);
    }
}

static BOOL CALLBACK enum_cb(HWND h, LPARAM lp)
{
    DWORD pid = 0;
    RECT r;
    (void)lp;
    GetWindowThreadProcessId(h, &pid);
    for (int i = 0; i < g_npids; i++) {
        if (g_pids[i] != pid) continue;
        if (!IsWindowVisible(h) || GetWindow(h, GW_OWNER)) return TRUE;
        GetClientRect(h, &r);
        if (r.right >= 320 && r.bottom >= 240) { g_hwnd = h; return FALSE; }
    }
    return TRUE;
}

static HWND game_window(DWORD now_ms)
{
    static DWORD next_search;
    static RECT last;
    RECT r;
    if (g_hwnd && IsWindow(g_hwnd)) {
        GetClientRect(g_hwnd, &r);
        if (r.right != last.right || r.bottom != last.bottom) {
            logf_("window: client size is now %ldx%ld", r.right, r.bottom);
            last = r;
        }
        return g_hwnd;
    }
    if (g_hwnd) { logf_("window: game window is gone"); g_hwnd = NULL; }
    if ((int)(now_ms - next_search) < 0) return NULL;
    next_search = now_ms + 500;
    collect_pids();
    EnumWindows(enum_cb, 0);
    if (g_hwnd) {
        char cls[64] = "", title[128] = "";
        DWORD pid = 0;
        GetClassNameA(g_hwnd, cls, sizeof cls);
        GetWindowTextA(g_hwnd, title, sizeof title);
        GetWindowThreadProcessId(g_hwnd, &pid);
        GetClientRect(g_hwnd, &last);
        logf_("window: found hwnd=%p pid=%lu class='%s' title='%s' client=%ldx%ld",
              (void*)g_hwnd, pid, cls, title, last.right, last.bottom);
    }
    return g_hwnd;
}

/* ---------- reading the game's own widgets ----------
 *
 * The game is built on PopCap's SexyApp framework. Its window stores the
 * app object in GWL_USERDATA, the app points to a WidgetManager, and every
 * widget has a std::list of children. We only read; nothing is written.
 *
 * WidgetContainer (MSVC 2005 build used by Peggle Deluxe 1.01; Peggle Nights
 * has the same layout, as well as the same label/value offsets below):
 *   +0x08 list head node, +0x0c child count, +0x14 parent,
 *   +0x30 x, +0x34 y, +0x38 width, +0x3c height
 * Widget:          +0x54 visible, +0x55 mouse visible, +0x56 disabled
 * WidgetManager:   +0x10 points to itself, +0x88 focus widget,
 *                  +0x94 modal widget, +0xbc mouse dest rect (0,0,800,600),
 *                  +0xcc mouse source rect (where the picture is in the window)
 */

typedef struct { DWORD ptr; int x, y, w, h; int slider, list, button; char label[24]; } TARGET;
#define MAX_TARGETS 64

static HANDLE g_proc;
static DWORD  g_proc_pid, g_wm;
static DWORD  g_app;               /* the game's app object */
static DWORD  g_ddi;               /* the game's DDInterface object (its DirectDraw surfaces) */
static int    g_in_game;           /* 1 = this DLL runs inside the game process */
static DWORD  g_mult_addr;         /* address of the app's update multiplier (a double, normally 1.0) */
static int    g_loading_fast;      /* 1 = we have raised the multiplier */
static DWORD  g_mult_cand[8];      /* candidates for the multiplier, checked over a few scans */
static int    g_mult_ncand, g_mult_checks;
static TARGET g_targets[MAX_TARGETS];
static int    g_ntargets;
static int    g_gameplay;          /* 1 = the board has input, 0 = a menu */
static int    g_ui_ok;             /* 1 = the widget tree could be read */
static DWORD  g_edit;              /* a text field with the keyboard focus (new player's name), or 0 */
static int    g_anchor_main;       /* 1 = the screen is the main menu */
static struct { int x, y, w, h, valid; } g_src;   /* picture rect in client coords */

static int rd(DWORD addr, void *buf, SIZE_T n)
{
    SIZE_T got = 0;
    if (!g_proc || addr < 0x10000) return 0;
    return ReadProcessMemory(g_proc, (LPCVOID)(UINT_PTR)addr, buf, n, &got) && got == n;
}

/* ---------- which game build this is ----------
 *
 * Peggle Deluxe and Peggle Nights run on the same SexyApp framework, so most
 * of what we read is found generically (widget manager, DDInterface and the
 * widget classes by their RTTI names). What we write into the game is tied to
 * a build: each entry says where. The build is told by the PE header of the
 * unpacked game exe (popcapgame1.exe): link time stamp and image size.
 * An unknown build gets only what can be found by signature or by value, and
 * every write is still checked against the bytes or values we expect.
 */
typedef struct {
    const char *name;
    DWORD stamp, image;        /* PE TimeDateStamp and SizeOfImage of the game exe */
    DWORD mouse_area;          /* RVA of the "is the pointer in the window" code (present.c), 0 = search */
    WORD  windowed;            /* app: mIsPhysWindowed (byte) */
    WORD  wait_vsync;          /* app: mWaitForVSync (byte), mSoftVSyncWait right after it; 0 = leave alone */
    WORD  mult;                /* app: mUpdateMultiplier (double); 0 = look for it by value */
} BUILD;

static const BUILD g_builds[] = {
    /* the mouse-area code: Deluxe 0x52cafc (ebp frame), Nights 0x54b131 (esp frame) */
    { "Peggle Deluxe 1.01 (Steam)", 0x469b8aa5, 0x2f1000, 0x12cafc, 0x344, 0x5c8, 0x490 },
    { "Peggle Nights (Steam)",      0x48dc3b3e, 0x36e000, 0x14b131, 0x344, 0x5c8, 0x490 },
    /* Peggle World of Warcraft Edition (free PopCap download, no DRM shell):
       mUpdateMultiplier seen at app+0x490 on the Steam box. The mouse-area code
       is left to the search and the frame pacing fields alone: not checked yet */
    { "Peggle World of Warcraft Edition", 0x4a3be92f, 0x35c000, 0, 0x344, 0, 0x490 },
};
static const BUILD g_unknown_build = { "unknown build", 0, 0, 0, 0x344, 0, 0 };
static const BUILD *g_build = &g_unknown_build;

static void identify_build(void)
{
    BYTE *base = (BYTE*)GetModuleHandleA(NULL);
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS*)(base + ((IMAGE_DOS_HEADER*)base)->e_lfanew);
    DWORD stamp = nt->FileHeader.TimeDateStamp, image = nt->OptionalHeader.SizeOfImage;
    for (int i = 0; i < (int)(sizeof g_builds / sizeof *g_builds); i++)
        if (g_builds[i].stamp == stamp && g_builds[i].image == image) g_build = &g_builds[i];
    logf_("game: %s (exe time stamp %08lx, image size %08lx)%s", g_build->name, stamp, image,
          g_build == &g_unknown_build ? ": only what can be found by signature or by value is patched" : "");
}

#define CLS_BOARD  1
#define CLS_SKIP   2   /* not something to put focus on */
#define CLS_SLIDER 4   /* left/right changes its value (a double at +0x90) */
#define CLS_BUTTON 8   /* has its label as a std::string at +0x90 */
#define CLS_LOADING 16 /* the loading screen */
#define CLS_CHECKBOX 32 /* label as a std::string at +0xf4 */
#define CLS_LIST   64  /* ListWidget: up/down moves through its lines */
#define CLS_EDIT   128 /* EditWidget: text entry (name of a new player) */
#define CLS_MAINMENU 256

/* class of a widget from its MSVC RTTI name, cached per vtable */
static int widget_class(DWORD widget)
{
    static struct { DWORD vt; int cls; } cache[64];
    static int n;
    DWORD vt = 0, col = 0, td = 0;
    char name[64];
    int cls = 0;
    if (!rd(widget, &vt, 4)) return 0;
    for (int i = 0; i < n; i++) if (cache[i].vt == vt) return cache[i].cls;
    ZeroMemory(name, sizeof name);
    if (rd(vt - 4, &col, 4) && rd(col + 12, &td, 4) && rd(td + 8, name, sizeof name - 1)) {
        if (!strcmp(name, ".?AVBoard@Sexy@@")) cls = CLS_BOARD;
        else if (!strcmp(name, ".?AVLoadingScreen@Sexy@@")) cls = CLS_LOADING;
        else if (strstr(name, "Slider")) cls = CLS_SLIDER;
        else if (strstr(name, "Button")) cls = CLS_BUTTON;
        else if (strstr(name, "Checkbox")) cls = CLS_CHECKBOX;
        else if (strstr(name, "EditWidget")) cls = CLS_SKIP | CLS_EDIT;
        else if (strstr(name, "ListWidget")) cls = CLS_LIST;
        else if (!strcmp(name, ".?AVMainMenu@Sexy@@")) cls = CLS_MAINMENU;
        /* the bar itself is not something to select (its arrow buttons are) */
        else if (strstr(name, "Scrollbar")) cls = CLS_SKIP;
        logf_("ui: class %s -> %d", name, cls);
    }
    if (n < 64) { cache[n].vt = vt; cache[n].cls = cls; n++; }
    return cls;
}

static void collect(DWORD w, int ox, int oy, int depth, int in_modal, DWORD modal)
{
    BYTE d[0x60];
    int x, y, wd, h, count;
    DWORD head, node;
    if (depth > 8 || !rd(w, d, sizeof d)) return;
    if (!d[0x54]) return;                       /* not visible */
    memcpy(&x, d + 0x30, 4); memcpy(&y, d + 0x34, 4);
    memcpy(&wd, d + 0x38, 4); memcpy(&h, d + 0x3c, 4);
    memcpy(&head, d + 0x08, 4); memcpy(&count, d + 0x0c, 4);
    x += ox; y += oy;
    if (count <= 0) {
        int cx = x + wd / 2, cy = y + h / 2;
        if (in_modal && d[0x55] && !d[0x56] && wd >= 8 && h >= 8 && !(wd >= 600 && h >= 450) &&
            cx >= 0 && cy >= 0 && cx < cfg.game_w && cy < cfg.game_h &&
            g_ntargets < MAX_TARGETS && w != modal && !(widget_class(w) & CLS_SKIP)) {
            TARGET *t = &g_targets[g_ntargets++];
            t->ptr = w; t->x = x; t->y = y; t->w = wd; t->h = h;
            t->slider = (widget_class(w) & CLS_SLIDER) != 0;
            t->list = (widget_class(w) & CLS_LIST) != 0;
            t->button = (widget_class(w) & CLS_BUTTON) != 0;
            t->label[0] = 0;
            if (cfg.presenter && g_in_game && (widget_class(w) & CLS_CHECKBOX)) {
                /* the game's own Fullscreen switch would fight with our window */
                char lab[16];
                ZeroMemory(lab, sizeof lab);
                if (rd(w + 0xf4, lab, 10) && !strcmp(lab, "Fullscreen")) { g_ntargets--; return; }
            }
            if (widget_class(w) & CLS_BUTTON) {
                /* MSVC std::string: 16 bytes inline or a pointer, then length and capacity */
                BYTE str[24];
                DWORD len, cap, p;
                if (rd(w + 0x90, str, sizeof str)) {
                    memcpy(&len, str + 16, 4); memcpy(&cap, str + 20, 4);
                    if (len > 0 && len <= cap && len < sizeof t->label) {
                        if (cap < 16) memcpy(t->label, str, len);
                        else { memcpy(&p, str, 4); if (!rd(p, t->label, len)) len = 0; }
                        t->label[len] = 0;
                    }
                }
            }
        }
        return;
    }
    if (count > 200 || !rd(head, &node, 4)) return;
    for (int i = 0; i < count && node != head; i++) {
        DWORD nd[3];
        if (!rd(node, nd, sizeof nd)) return;
        collect(nd[2], x, y, depth + 1, in_modal, modal);
        node = nd[0];
    }
}

static void find_wm(HWND h)
{
    static DWORD buf[0x900 / 4];
    DWORD app = (DWORD)GetWindowLongA(h, GWL_USERDATA);
    g_wm = 0; g_ddi = 0; g_app = app;
    if (!rd(app, buf, sizeof buf)) { logf_("ui: cannot read the app object at %08lx", app); return; }
    for (int i = 0; i < (int)(sizeof buf / 4); i++) {
        DWORD p = buf[i], hdr[0x10];
        if (p < 0x10000 || (p & 3) || !rd(p, hdr, sizeof hdr)) continue;
        if (!g_ddi) {
            /* DDInterface, by its RTTI name */
            DWORD col = 0, td = 0;
            char name[40];
            ZeroMemory(name, sizeof name);
            if (hdr[0] > 0x10000 && rd(hdr[0] - 4, &col, 4) && rd(col + 12, &td, 4) && rd(td + 8, name, sizeof name - 1) &&
                !strcmp(name, ".?AVDDInterface@Sexy@@")) {
                g_ddi = p;
                logf_("ui: DDInterface at app+0x%x = %08lx", i * 4, p);
            }
        }
        if (!g_wm && hdr[4] == p && hdr[14] == (DWORD)cfg.game_w && hdr[15] == (DWORD)cfg.game_h) {
            int found = 0, at = 0;
            g_wm = p;
            g_mult_ncand = 0;
            logf_("ui: app=%08lx, widget manager at app+0x%x = %08lx", app, i * 4, p);
            /* The update multiplier is a double that is exactly 1.0, a little
               after the frame time (the integer 10) in the app object. Peggle
               Deluxe 1.01 and Nights: frame time at app+0x454, multiplier at
               app+0x490. A known build names it; otherwise look for it. Either
               way it has to hold 1.0 over a few scans before it is used. */
            if (g_build->mult) g_mult_cand[g_mult_ncand++] = app + g_build->mult;
            for (int j = 24; !g_build->mult && j + 1 < (int)(sizeof buf / 4); j++) {
                int near_frame_time = 0;
                if (buf[j] != 0 || buf[j + 1] != 0x3ff00000) continue;
                for (int b = 1; b <= 24; b++) if (buf[j - b] == 10) near_frame_time = 1;
                if (near_frame_time && g_mult_ncand < 8) g_mult_cand[g_mult_ncand++] = app + j * 4;
            }
            g_mult_checks = 0;
            (void)found; (void)at;
        }
    }
    if (!g_wm) logf_("ui: no widget manager found in the app object at %08lx", app);
}

/* The board's round Menu button (its first child), also while a dialog over
   the board (character choice, end of level) keeps it out of the targets:
   Start, and B on a screen with no way back, press it. ptr = 0: none. */
static TARGET g_board_menu;

static void board_menu_button(DWORD board)
{
    DWORD head, node, nd[3];
    int count, bx, by, r[4];
    BYTE fl[3];
    if (!rd(board + 0x08, &head, 4) || !rd(board + 0x0c, &count, 4) || count <= 0 || count > 200) return;
    if (!rd(head, &node, 4) || node == head || !rd(node, nd, sizeof nd)) return;
    if (!rd(board + 0x30, &bx, 4) || !rd(board + 0x34, &by, 4) || !rd(nd[2] + 0x30, r, sizeof r) ||
        !rd(nd[2] + 0x54, fl, 3)) return;
    if (!(widget_class(nd[2]) & CLS_BUTTON) || !fl[0] || !fl[1] || fl[2] || r[2] > 80 || r[3] > 80) return;
    ZeroMemory(&g_board_menu, sizeof g_board_menu);
    g_board_menu.ptr = nd[2]; g_board_menu.x = bx + r[0]; g_board_menu.y = by + r[1];
    g_board_menu.w = r[2]; g_board_menu.h = r[3]; g_board_menu.button = 1;
}

/* Reads the current screen: gameplay or menu, and the menu's buttons. */
static void scan_ui(HWND h)
{
    static DWORD tried_pid;
    DWORD pid = 0, wm[0x100 / 4], focus, modal, head, node;
    int count, prev_gameplay = g_gameplay, prev_n = g_ntargets, prev_ok = g_ui_ok, loading = 0;

    GetWindowThreadProcessId(h, &pid);
    if (pid != g_proc_pid) {
        if (g_proc) CloseHandle(g_proc);
        g_proc = OpenProcess(PROCESS_VM_READ | PROCESS_VM_WRITE | PROCESS_VM_OPERATION | PROCESS_QUERY_INFORMATION, FALSE, pid);
        if (!g_proc) g_proc = OpenProcess(PROCESS_VM_READ | PROCESS_QUERY_INFORMATION, FALSE, pid);
        g_proc_pid = pid; g_wm = 0; tried_pid = 0; g_mult_addr = 0; g_loading_fast = 0;
        if (!g_proc) logf_("ui: cannot open the game process %lu (error %lu)", pid, GetLastError());
    }
    if (!g_wm && tried_pid != pid) { tried_pid = pid; find_wm(h); }

    g_ui_ok = 0; g_ntargets = 0; g_src.valid = 0;
    if (g_wm && rd(g_wm, wm, sizeof wm)) {
        g_ui_ok = 1;
        focus = wm[0x88 / 4]; modal = wm[0x94 / 4];
        if (wm[0xbc / 4] == 0 && wm[0xc0 / 4] == 0 && wm[0xc4 / 4] == (DWORD)cfg.game_w &&
            wm[0xc8 / 4] == (DWORD)cfg.game_h && (int)wm[0xd4 / 4] > 0 && (int)wm[0xd8 / 4] > 0) {
            g_src.x = wm[0xcc / 4]; g_src.y = wm[0xd0 / 4];
            g_src.w = wm[0xd4 / 4]; g_src.h = wm[0xd8 / 4];
            g_src.valid = 1;
        }
        g_gameplay = !modal && focus && (widget_class(focus) & CLS_BOARD);
        g_edit = 0; g_anchor_main = 0;
        if (focus && (widget_class(focus) & CLS_EDIT)) {
            BYTE vis = 0;
            if (rd(focus + 0x54, &vis, 1) && vis) g_edit = focus;
        }
        {
            head = wm[0x08 / 4]; count = (int)wm[0x0c / 4];
            if (count > 0 && count <= 200 && rd(head, &node, 4)) {
                /* A dialog's buttons are separate top-level widgets that come
                   after the dialog in the list, so with a dialog up only it
                   and what lies above it can take focus. */
                /* Without a modal dialog, the top-level widget that has the
                   keyboard focus plays the same part (e.g. the dialog that
                   introduces a level, on top of the board). */
                DWORD anchor = modal, up = focus, first = node;
                int above;
                for (int i = 0; !anchor && up && i < 8; i++) {
                    DWORD parent = 0;
                    if (!rd(up + 0x14, &parent, 4)) break;
                    if (!parent || parent == g_wm) anchor = up;
                    up = parent;
                }
                /* No focus at all (after a name dialog over the two-player
                   selection is cancelled): start from the board, if there is
                   one, so its own buttons behind the dialog are left out. */
                for (int i = 0; !anchor && i < count && node != head; i++) {
                    DWORD nd[3];
                    if (!rd(node, nd, sizeof nd)) break;
                    if (widget_class(nd[2]) & CLS_BOARD) anchor = nd[2];
                    node = nd[0];
                }
                node = first;
                /* Some dialogs over the board take neither focus nor the modal
                   slot (the end-of-level tally, "Try again"): the board keeps
                   the focus. Any visible widget on top of the board then
                   takes over, and the screen counts as a menu. */
                g_board_menu.ptr = 0;
                if (anchor && (widget_class(anchor) & CLS_BOARD)) {
                    int past = 0;
                    board_menu_button(anchor);
                    for (int i = 0; i < count && node != head; i++) {
                        DWORD nd[3];
                        BYTE vis[2];
                        if (!rd(node, nd, sizeof nd)) break;
                        if (past && rd(nd[2] + 0x54, vis, 2) && vis[0] && vis[1]) {
                            int wh[2];
                            if (rd(nd[2] + 0x38, wh, sizeof wh) && wh[0] >= 8 && wh[1] >= 8) {
                                anchor = nd[2];
                                g_gameplay = 0;
                                break;
                            }
                        }
                        if (nd[2] == anchor) past = 1;
                        node = nd[0];
                    }
                    node = first;
                }
                above = !anchor;
                g_anchor_main = anchor && (widget_class(anchor) & CLS_MAINMENU);
                for (int i = 0; i < count && node != head; i++) {
                    DWORD nd[3];
                    if (!rd(node, nd, sizeof nd)) break;
                    if (i == 0) loading = (widget_class(nd[2]) & CLS_LOADING) != 0;
                    if (nd[2] == anchor) above = 1;
                    else if (above && g_ntargets > 0) {
                        /* A whole-screen widget higher up covers what was
                           collected so far; the game's mouse cannot reach it
                           either. Nights: its stats screen (AdventureScreen)
                           lies over a ProgressScreen that keeps the focus and
                           has a Continue button nobody can see. */
                        BYTE fl[2];
                        int r[4];
                        if (rd(nd[2] + 0x54, fl, 2) && fl[0] && fl[1] && rd(nd[2] + 0x30, r, sizeof r) &&
                            r[0] <= 0 && r[1] <= 0 && r[0] + r[2] >= cfg.game_w && r[1] + r[3] >= cfg.game_h)
                            g_ntargets = 0;
                    }
                    collect(nd[2], 0, 0, 0, above, anchor);
                    node = nd[0];
                }
            }
        }
    } else {
        g_gameplay = 1;   /* cannot see the menus: behave like stage 1 */
    }
    /* Other doubles (a time accumulator) can pass through 1.0, the multiplier
       stays there: keep the candidates that are still 1.0 after a few scans. */
    if (!g_mult_addr && g_mult_ncand > 0 && g_mult_checks < 4) {
        int n = 0;
        for (int i = 0; i < g_mult_ncand; i++) {
            double v = 0;
            if (rd(g_mult_cand[i], &v, sizeof v) && v == 1.0) g_mult_cand[n++] = g_mult_cand[i];
        }
        g_mult_ncand = n;
        if (++g_mult_checks == 4) {
            /* Deluxe 1.01 leaves two: a time accumulator at app+0x468 that also
               rests at 1.0, and the multiplier after it at app+0x490 (measured:
               writing 10 there cuts loading from 13.0 s to 1.8 s). Take the last. */
            if (n >= 1 && n <= 2) g_mult_addr = g_mult_cand[n - 1];
            logf_("ui: update multiplier %s (%d candidates, using %08lx = app+0x%lx)%s", g_mult_addr ? "found" : "not found",
                  n, g_mult_addr, g_mult_addr ? g_mult_addr - g_app : 0, g_mult_addr ? "" : ": no fast loading");
        }
    }
    {
        /* how long the loading screen took, until its button showed (for measuring) */
        static DWORD load_t0;
        static int load_told;
        if (loading && g_ntargets == 0 && !load_t0 && !load_told) load_t0 = GetTickCount();
        if (load_t0 && (!loading || g_ntargets > 0)) {
            logf_("ui: loading screen done after %.1f s (LoadSpeed %.0f)", (GetTickCount() - load_t0) / 1000.0,
                  g_mult_addr ? cfg.load_speed : 1.0);
            load_t0 = 0; load_told = 1;
        }
    }
    /* The loading screen loads a little per game tick, so it takes 13 seconds
       however fast the PC is. Run the game clock faster until its button shows. */
    if (g_mult_addr && cfg.load_speed > 1) {
        int want = loading && g_ntargets == 0;
        if (want != g_loading_fast) {
            double m = want ? cfg.load_speed : 1.0;
            SIZE_T put = 0;
            if (WriteProcessMemory(g_proc, (LPVOID)(UINT_PTR)g_mult_addr, &m, sizeof m, &put)) {
                g_loading_fast = want;
                logf_("ui: loading screen, game clock x%.0f", m);
            } else {
                logf_("ui: cannot set the game clock (error %lu)", GetLastError());
                g_mult_addr = 0;
            }
        }
    }
    if (g_gameplay != prev_gameplay || g_ntargets != prev_n || g_ui_ok != prev_ok)
        logf_("ui: %s, %d buttons%s", g_gameplay ? "gameplay" : "menu", g_ntargets,
              g_ui_ok ? "" : " (widget tree not readable)");
}

/* Best button in direction (dx,dy) from the rect (ox,oy,ow,oh); -1 if none.
   Buttons that line up with the rect win over closer ones off to the side. */
static int pick_dir(double ox, double oy, double ow, double oh, int dx, int dy, DWORD skip)
{
    int best = -1;
    double best_score = 1e18;
    double pcx = ox + ow / 2, pcy = oy + oh / 2;
    for (int i = 0; i < g_ntargets; i++) {
        TARGET *t = &g_targets[i];
        double cx = t->x + t->w / 2.0, cy = t->y + t->h / 2.0;
        double along = (cx - pcx) * dx + (cy - pcy) * dy;
        double gap, off, score;
        if (t->ptr == skip || along < 4) continue;
        /* its centre must lie past the edge of where we are, or a button that
           is merely a few pixels off would count as being in that direction */
        if (dx > 0 && cx < ox + ow) continue;
        if (dx < 0 && cx > ox) continue;
        if (dy > 0 && cy < oy + oh) continue;
        if (dy < 0 && cy > oy) continue;
        if (dx) { gap = fmax(0, fmax(t->y - (oy + oh), oy - (t->y + t->h))); off = fabs(cy - pcy); }
        else    { gap = fmax(0, fmax(t->x - (ox + ow), ox - (t->x + t->w))); off = fabs(cx - pcx); }
        score = along + gap * 3 + off * 0.3;
        /* A button whose centre lies across from where we are beats any that
           does not. Without this, right from Continue in Nights' "Continue
           Game?" dialog went to the wide Cancel button below it, not to New
           Game beside it. */
        if (dx ? (cy < oy || cy > oy + oh) : (cx < ox || cx > ox + ow)) score += 1e6;
        if (score < best_score) { best_score = score; best = i; }
    }
    return best;
}

/* The button with one of the given labels (first label wins); NULL if none. */
static TARGET *find_label(const char *const *labels)
{
    for (; *labels; labels++)
        for (int i = 0; i < g_ntargets; i++)
            if (!lstrcmpiA(g_targets[i].label, *labels)) return &g_targets[i];
    return NULL;
}

static const char *const back_labels[] = { "Back To Game", "Back", "Cancel", "No", "Not Now", "Done", "Close", "Resume", "Continue", "OK", NULL };
static const char *const menu_labels[] = { "Menu", NULL };
/* buttons a screen should start on, best first */
static TARGET *back_target(void);
static const char *const primary_labels[] = { "Play Now!", "Continue", "Next Level", "Next Stage", "Next", "Retry Level",
                                              "Back To Game", "Play", "Start", "OK", "Done", NULL };
/* never start on these: they leave, end or delete something */
static const char *const danger_labels[] = { "Quit", "Yes", "Delete", "Exit", "Main Menu", "Rename",
                                             "Restart Level", "Leave", "New Level", "New Challenge", NULL };

static int has_label(const TARGET *t, const char *const *labels)
{
    for (; *labels; labels++) if (!lstrcmpiA(t->label, *labels)) return 1;
    return 0;
}

static int default_target(void);

/* Buttons that had the selection when their screen lost it (a dialog came up
   on top). When the dialog closes and the same button is back, the selection
   goes back to it, as on a console: Options -> Back lands on Options again. */
static TARGET g_mem[8];       /* .ptr = 0: empty */
static DWORD  g_mem_ms[8];
static TARGET g_last_ft;      /* copy of the selected target, kept by the pad loop */

/* Only the pointer would not do: the game frees and reuses widget memory, so a
   new screen's button can have the address of an old one. The label and the
   size have to match too. */
static int same_widget(const TARGET *a, const TARGET *b)
{
    return a->ptr == b->ptr && a->w == b->w && a->h == b->h && !strcmp(a->label, b->label);
}

static void remember_focus(const TARGET *t, DWORD ms)
{
    int i;
    if (!t->ptr) return;
    for (i = 0; i < 8; i++) if (same_widget(&g_mem[i], t)) break;
    if (i == 8) { memmove(g_mem + 1, g_mem, 7 * sizeof *g_mem); memmove(g_mem_ms + 1, g_mem_ms, 7 * sizeof *g_mem_ms); i = 0; }
    g_mem[i] = *t; g_mem_ms[i] = ms;
}

/* [debug] LogTargets=1: every selectable widget, each time a screen's start
   button is chosen */
static void log_targets(void)
{
    static int on = -1;
    if (on < 0) {
        char ini[MAX_PATH];
        lstrcpyA(ini, g_dir);
        lstrcatA(ini, "peggle-pad.ini");
        on = GetPrivateProfileIntA("debug", "LogTargets", 0, ini);
    }
    if (!on) return;
    for (int i = 0; i < g_ntargets; i++)
        logf_("ui:   target %d '%s' (%d,%d %dx%d) class %d", i, g_targets[i].label, g_targets[i].x, g_targets[i].y,
              g_targets[i].w, g_targets[i].h, widget_class(g_targets[i].ptr));
}

static int start_target(DWORD ms)
{
    DWORD best_ms = 0;
    int best = -1;
    for (int j = 0; j < 8; j++) {
        if (!g_mem[j].ptr || ms - g_mem_ms[j] > 120000) continue;
        for (int i = 0; i < g_ntargets; i++)
            if (same_widget(&g_targets[i], &g_mem[j]) && (best < 0 || g_mem_ms[j] > best_ms)) { best = i; best_ms = g_mem_ms[j]; }
    }
    return best >= 0 ? best : default_target();
}

/* The button a new screen starts on: a "go on" button if there is one
   (Play Now!, Continue, Retry Level, OK ...); otherwise the first of the big
   buttons that does not leave, end or delete anything; failing that the
   screen's own way back (a "Quit? Yes / No" dialog starts on No). */
static int default_target(void)
{
    int best = -1;
    double maxa = 0;
    TARGET *t = find_label(primary_labels), *back = back_target();
#define OK_START(c) (!has_label(c, danger_labels) && !has_label(c, back_labels) && (c) != back)
    if (t) return (int)(t - g_targets);
    for (int i = 0; i < g_ntargets; i++)
        if (OK_START(&g_targets[i])) maxa = fmax(maxa, (double)g_targets[i].w * g_targets[i].h);
    for (int i = 0; i < g_ntargets && best < 0; i++)
        if (OK_START(&g_targets[i]) && (double)g_targets[i].w * g_targets[i].h >= 0.5 * maxa) best = i;
#undef OK_START
    if (best < 0 && back) best = (int)(back - g_targets);
    return best < 0 ? 0 : best;
}

/* What B presses: the screen's own Back/Cancel/OK... button, else its Main
   Menu button, else the round button without text in the bottom-left corner
   that screens like level select use as their way back (not on the main
   menu: there that corner is Quit). NULL if none. */
static TARGET *back_target(void)
{
    static const char *const main_menu[] = { "Main Menu", NULL };
    TARGET *t = find_label(back_labels);
    if (!t) t = find_label(main_menu);
    if (!t && !g_anchor_main)
        for (int i = 0; i < g_ntargets && !t; i++) {
            TARGET *c = &g_targets[i];
            if (!c->label[0] && !c->list && c->w <= 80 && c->h <= 80 && c->x + c->w / 2 < 70 && c->y + c->h / 2 > 530)
                t = c;
        }
    /* the help pages have their round OK button in the bottom-right corner;
       only used when there is no bottom-left one (the level screens have
       Random Level there) */
    if (!t && !g_anchor_main)
        for (int i = 0; i < g_ntargets && !t; i++) {
            TARGET *c = &g_targets[i];
            if (!c->label[0] && c->button && c->w <= 80 && c->h <= 80 && c->x + c->w / 2 > cfg.game_w - 70 &&
                c->y + c->h / 2 > 530)
                t = c;
        }
    return t;
}

/* Page buttons: two buttons without text, of the same size, side by side
   (the arrows under the level pictures). LB presses the left one, RB the
   right one. 0 = left, 1 = right; NULL if the screen has none. */
static TARGET *pager_target(int right)
{
    static const char *const prev_l[] = { "Previous", "Prev", NULL }, *const next_l[] = { "Next", NULL };
    TARGET *p = find_label(prev_l), *n = find_label(next_l);
    if (p && n) return right ? n : p;     /* the help pages */
    for (int i = 0; i < g_ntargets; i++)
        for (int j = 0; j < g_ntargets; j++) {
            TARGET *a = &g_targets[i], *b = &g_targets[j];
            int gap = b->x - (a->x + a->w);
            if (i == j || a->label[0] || b->label[0] || !a->button || !b->button || a->w < 30) continue;
            if (abs(a->w - b->w) > 2 || abs(a->h - b->h) > 2 || abs(a->y - b->y) > 2 || gap < -2 || gap > 24) continue;
            return right ? b : a;
        }
    return NULL;
}

/* A ListWidget's lines (SexyApp ListWidget, Deluxe 1.01): +0xa0/+0xa4 the
   std::string vector (28 bytes each), +0xc0 scroll position (double),
   +0xd4 selected line, +0xec line height; lines start 4 px below its top.
   Returns 0 if the values do not look right. */
static int list_info(const TARGET *t, int *sel, int *count, double *pos, int *lh)
{
    DWORD v[2];
    if (!t || !t->list || !rd(t->ptr + 0xa0, v, sizeof v) || !rd(t->ptr + 0xd4, sel, 4) ||
        !rd(t->ptr + 0xc0, pos, sizeof *pos) || !rd(t->ptr + 0xec, lh, 4)) return 0;
    if (v[1] < v[0] || (v[1] - v[0]) % 28 || *lh < 8 || *lh > 64 || *pos < 0 || *pos > 1000) return 0;
    *count = (v[1] - v[0]) / 28;
    return *count > 0 && *count < 1000;
}

/* Where the pointer and the ring go for a target: a list's selected line,
   otherwise the whole widget. */
static void target_rect(const TARGET *t, int *x, int *y, int *w, int *h)
{
    int sel, count, lh;
    double pos;
    *x = t->x; *y = t->y; *w = t->w; *h = t->h;
    if (list_info(t, &sel, &count, &pos, &lh) && sel >= 0 && sel < count) {
        int ry = t->y + 4 + (int)((sel - pos) * lh);
        if (ry >= t->y && ry + lh <= t->y + t->h) { *y = ry; *h = lh; }
    }
}

/* ---------- synthetic mouse ---------- */

static double g_cx = 400, g_cy = 300;   /* cursor in game coords */
static int g_lbutton, g_rbutton;

/* picture rect inside the game window, in client coords */
static void picture_rect(HWND h, double *ox, double *oy, double *sx, double *sy)
{
    RECT r;
    if (g_src.valid) {   /* the game's own numbers */
        *ox = g_src.x; *oy = g_src.y;
        *sx = (double)g_src.w / cfg.game_w; *sy = (double)g_src.h / cfg.game_h;
        return;
    }
    GetClientRect(h, &r);
    *ox = *oy = 0;
    *sx = (double)r.right / cfg.game_w;
    *sy = (double)r.bottom / cfg.game_h;
    if (!cfg.stretch) {
        if (*sx > *sy) { *ox = (r.right - cfg.game_w * *sy) / 2; *sx = *sy; }
        else           { *oy = (r.bottom - cfg.game_h * *sx) / 2; *sy = *sx; }
    }
}

/* game coords (800x600) -> client coords of the game window */
static void game_to_client(HWND h, int *x, int *y)
{
    double ox, oy, sx, sy;
    picture_rect(h, &ox, &oy, &sx, &sy);
    *x = (int)(ox + (g_cx + 0.5) * sx);
    *y = (int)(oy + (g_cy + 0.5) * sy);
}

static void send_mouse(HWND h, UINT msg)
{
    int x, y;
    WPARAM w = (g_lbutton ? MK_LBUTTON : 0) | (g_rbutton ? MK_RBUTTON : 0);
    game_to_client(h, &x, &y);
    if (cfg.move_real_cursor && GetForegroundWindow() == h) {
        POINT p = { x, y };
        ClientToScreen(h, &p);
        SetCursorPos(p.x, p.y);
    }
    PostMessageA(h, msg, w, MAKELPARAM(x, y));
}

static void send_key(HWND h, WORD vk, int down)
{
    LPARAM lp = 1 | (MapVirtualKeyA(vk, 0) << 16) | (down ? 0 : (3u << 30));
    PostMessageA(h, down ? WM_KEYDOWN : WM_KEYUP, vk, lp);
}

/* ---------- typing a name with the pad ----------
 *
 * The new-player dialog has a text field (EditWidget, with the keyboard
 * focus). It takes WM_CHAR for letters and WM_KEYDOWN VK_BACK to delete.
 * Its text is a std::string at +0x90 (Deluxe 1.01). Like an arcade high
 * score: up/down changes the last letter, right adds one, left deletes one.
 */

#define NAME_MAX 12
static const char name_letters[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ";

static int edit_text(char *out, int size)
{
    BYTE str[24];
    DWORD len, cap, p;
    out[0] = 0;
    if (!g_edit || !rd(g_edit + 0x90, str, sizeof str)) return -1;
    memcpy(&len, str + 16, 4); memcpy(&cap, str + 20, 4);
    if (len > cap || len >= (DWORD)size) return -1;
    if (cap < 16) memcpy(out, str, len);
    else { memcpy(&p, str, 4); if (len && !rd(p, out, len)) return -1; }
    out[len] = 0;
    return (int)len;
}

static void post_char(HWND h, char c) { PostMessageA(h, WM_CHAR, (BYTE)c, 1); }
static void post_back(HWND h) { send_key(h, VK_BACK, 1); send_key(h, VK_BACK, 0); }

static void type_name(HWND h, int dir)
{
    char s[64];
    int n = edit_text(s, sizeof s);
    const char *at;
    if (n < 0) return;
    if (dir == 4 || ((dir == 1 || dir == 2) && n == 0)) {
        if (n < NAME_MAX) post_char(h, dir == 2 && n == 0 ? 'Z' : 'A');
    } else if (dir == 3) {
        if (n > 0) post_back(h);
    } else {
        int k, len = (int)sizeof name_letters - 1;
        char c = s[n - 1];
        if (c >= 'a' && c <= 'z') c -= 32;
        at = strchr(name_letters, c);
        k = at && c ? (int)(at - name_letters) : 0;
        k = (k + (dir == 1 ? 1 : -1) + len) % len;
        post_back(h);
        post_char(h, name_letters[k]);
    }
}

/* ---------- overlay: focus ring and button hints ----------
 *
 * A click-through, always-on-top window over the game. It is only shown
 * while the game is the active window.
 */

static CRITICAL_SECTION g_ov_lock;
static struct {
    HWND game;
    int  gameplay;
    int  has_back;             /* 1 = B has a button to press on this screen */
    int  ring;                 /* 1 = draw a ring around rx,ry,rw,rh (game coords) */
    int  rx, ry, rw, rh;
    double ox, oy, sx, sy;     /* picture rect in client coords */
} g_ov, g_ov_drawn;

/* What the presenter draws into its own picture (also under g_ov_lock). */
#define HB_BACK  1   /* B has a button to press */
#define HB_PAGER 2   /* LB/RB turn pages */
#define HB_EDIT  4   /* typing a name */
#define HB_MENU  8   /* Start presses the board's Menu button behind a dialog */
static struct {
    int   active;              /* the controller is connected and was the last input */
    int   gameplay, has_back, ntargets;
    int   hints;               /* HB_ flags for the menu hints */
    int   ring, rx, ry, rw, rh;   /* selected widget, game coords */
    /* the selected widget itself, so that the presenter can follow it every
       frame while it slides: its address and vtable (to check it is still
       the same), its own size, and where the ring lies relative to it (a
       list's line is below its top) */
    DWORD ring_ptr, ring_vt;
    int   ring_ww, ring_wh, ring_dx, ring_dy;
    DWORD last_input;          /* GetTickCount of the last controller input */
    short tr[MAX_TARGETS][4];  /* the screen's buttons (x y w h), to keep the hints off them */
} g_hud;
static volatile DWORD g_frame_ms;   /* when the presenter last showed a picture */
static volatile LONG g_presenter_on; /* 1 = the presenter shows the pictures (cleared if it gives up) */

static void fill_circle(HDC dc, int cx, int cy, int r, COLORREF c)
{
    HBRUSH b = CreateSolidBrush(c);
    HGDIOBJ ob = SelectObject(dc, b), op = SelectObject(dc, GetStockObject(NULL_PEN));
    Ellipse(dc, cx - r, cy - r, cx + r + 1, cy + r + 1);
    SelectObject(dc, ob); SelectObject(dc, op); DeleteObject(b);
}

static void fill_round(HDC dc, int x, int y, int w, int h, int rad, COLORREF c)
{
    HBRUSH b = CreateSolidBrush(c);
    HGDIOBJ ob = SelectObject(dc, b), op = SelectObject(dc, GetStockObject(NULL_PEN));
    RoundRect(dc, x, y, x + w + 1, y + h + 1, rad, rad);
    SelectObject(dc, ob); SelectObject(dc, op); DeleteObject(b);
}

typedef struct { const char *glyph; COLORREF color; const char *text; } HINT;

static void draw_hints(HDC dc, const HINT *hints, int n, int left, int bottom, double u)
{
    int row = (int)(30 * u), pad = (int)(8 * u), gw = (int)(44 * u), r = (int)(11 * u);
    int panel_w = (int)(128 * u), panel_h = n * row + pad * 2;
    int x = left, y = bottom - panel_h;
    HFONT f_text = CreateFontA(-(int)(15 * u), 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0,
                               ANTIALIASED_QUALITY, 0, "Segoe UI");
    HFONT f_glyph = CreateFontA(-(int)(12 * u), 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0,
                                ANTIALIASED_QUALITY, 0, "Segoe UI");
    HGDIOBJ of;
    fill_round(dc, x, y, panel_w, panel_h, (int)(14 * u), RGB(24, 26, 34));
    SetBkMode(dc, TRANSPARENT);
    of = SelectObject(dc, f_glyph);
    for (int i = 0; i < n; i++) {
        int cy = y + pad + i * row + row / 2, cx = x + pad + gw / 2;
        RECT gr = { x + pad, cy - r, x + pad + gw, cy + r };
        RECT tr = { x + pad + gw + (int)(6 * u), cy - row / 2, x + panel_w, cy + row / 2 };
        if (!strcmp(hints[i].glyph, "+")) {
            /* D-pad: a cross */
            int a = (int)(r * 0.36), l = (int)(r * 0.95);
            fill_round(dc, cx - a, cy - l, 2 * a, 2 * l, a, hints[i].color);
            fill_round(dc, cx - l, cy - a, 2 * l, 2 * a, a, hints[i].color);
        } else if (strlen(hints[i].glyph) == 1) {
            fill_circle(dc, cx, cy, r, hints[i].color);
            SetTextColor(dc, RGB(16, 16, 20));
        } else {
            fill_round(dc, gr.left, gr.top, gw, 2 * r, r, hints[i].color);
            SetTextColor(dc, RGB(16, 16, 20));
        }
        SelectObject(dc, f_glyph);
        if (strcmp(hints[i].glyph, "+"))
            DrawTextA(dc, hints[i].glyph, -1, &gr, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        SelectObject(dc, f_text);
        SetTextColor(dc, RGB(245, 245, 245));
        DrawTextA(dc, hints[i].text, -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    }
    SelectObject(dc, of);
    DeleteObject(f_text); DeleteObject(f_glyph);
}

#define OV_KEY RGB(255, 0, 254)

static void overlay_paint(HWND w)
{
    static const HINT menu_hints_no[] = {
        { "+", RGB(200, 200, 205), "Flytt" },             /* drawn as a D-pad cross */
        { "A", RGB(120, 200, 60),  "Velg" },
        { "B", RGB(230, 70, 60),   "Tilbake" },
    };
    static const HINT game_hints_no[] = {
        { "L", RGB(200, 200, 205), "Sikt" },
        { "A", RGB(120, 200, 60),  "Skyt" },
        { "X", RGB(70, 140, 235),  "Hurtig" },
        { "LT", RGB(200, 200, 205), "Finsikt" },
        { "START", RGB(200, 200, 205), "Pause" },
    };
    static const HINT menu_hints_en[] = {
        { "+", RGB(200, 200, 205), "Move" },
        { "A", RGB(120, 200, 60),  "Select" },
        { "B", RGB(230, 70, 60),   "Back" },
    };
    static const HINT game_hints_en[] = {
        { "L", RGB(200, 200, 205), "Aim" },
        { "A", RGB(120, 200, 60),  "Shoot" },
        { "X", RGB(70, 140, 235),  "Fast" },
        { "LT", RGB(200, 200, 205), "Fine aim" },
        { "START", RGB(200, 200, 205), "Pause" },
    };
    const HINT *menu_hints = cfg.norwegian ? menu_hints_no : menu_hints_en;
    const HINT *game_hints = cfg.norwegian ? game_hints_no : game_hints_en;
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(w, &ps);
    RECT cr;
    HBRUSH key = CreateSolidBrush(OV_KEY);
    double u;
    GetClientRect(w, &cr);
    FillRect(dc, &cr, key);
    DeleteObject(key);

    if (g_ov_drawn.ring) {
        int m = (int)(4 * g_ov_drawn.sx);
        int x0 = (int)(g_ov_drawn.ox + g_ov_drawn.rx * g_ov_drawn.sx) - m;
        int y0 = (int)(g_ov_drawn.oy + g_ov_drawn.ry * g_ov_drawn.sy) - m;
        int x1 = (int)(g_ov_drawn.ox + (g_ov_drawn.rx + g_ov_drawn.rw) * g_ov_drawn.sx) + m;
        int y1 = (int)(g_ov_drawn.oy + (g_ov_drawn.ry + g_ov_drawn.rh) * g_ov_drawn.sy) + m;
        int t = (int)(3 * g_ov_drawn.sx + 0.5), rad = (int)(18 * g_ov_drawn.sx);
        HPEN dark = CreatePen(PS_SOLID, t + 4, RGB(20, 20, 30));
        HPEN lite = CreatePen(PS_SOLID, t, RGB(255, 235, 60));
        HGDIOBJ op = SelectObject(dc, dark), ob = SelectObject(dc, GetStockObject(NULL_BRUSH));
        RoundRect(dc, x0, y0, x1, y1, rad, rad);
        SelectObject(dc, lite);
        RoundRect(dc, x0, y0, x1, y1, rad, rad);
        SelectObject(dc, op); SelectObject(dc, ob);
        DeleteObject(dark); DeleteObject(lite);
    }

    /* hints go in the black bar left of the picture, when there is one */
    u = g_ov_drawn.sy;
    if (g_ov_drawn.ox < 136 * u) u = g_ov_drawn.ox / 136.0;
    if (cfg.overlay == 3) {   /* test: draw the hints inside the picture */
        if (g_ov_drawn.gameplay) draw_hints(dc, game_hints, 5, (int)g_ov_drawn.ox + 70, (int)g_ov_drawn.oy + 330, 1.5);
        else draw_hints(dc, menu_hints, g_ov_drawn.has_back ? 3 : 2, (int)g_ov_drawn.ox + 20, (int)g_ov_drawn.oy + 200, 1.5);
    } else if (u >= 0.8) {
        int margin = (int)(4 * u);
        int left = (int)g_ov_drawn.ox - (int)(128 * u) - margin;
        int bottom = (int)(g_ov_drawn.oy + cfg.game_h * g_ov_drawn.sy) - margin;
        if (g_ov_drawn.gameplay) draw_hints(dc, game_hints, 5, left, bottom, u);
        else                     draw_hints(dc, menu_hints, g_ov_drawn.has_back ? 3 : 2, left, bottom, u);
    }
    EndPaint(w, &ps);
}

static LRESULT CALLBACK overlay_proc(HWND w, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg == WM_PAINT) { overlay_paint(w); return 0; }
    if (msg == WM_ERASEBKGND) return 1;
    if (msg == WM_TIMER) {
        RECT cr;
        POINT p = { 0, 0 };
        int show;
        EnterCriticalSection(&g_ov_lock);
        /* only a fallback: the presenter draws the controller UI into its own picture */
        /* not while the presenter is merely waiting for the game: the game shows no
           new picture for a second or two while it loads a screen (Nights' level
           select), and the old window would flash up with stale hints */
        show = g_ov.game && IsWindow(g_ov.game) && !g_presenter_on && GetTickCount() - g_frame_ms > 1000 &&
               (cfg.overlay >= 2 || GetForegroundWindow() == g_ov.game);
        if (show && memcmp(&g_ov, &g_ov_drawn, sizeof g_ov)) {
            g_ov_drawn = g_ov;
            InvalidateRect(w, NULL, FALSE);
        }
        LeaveCriticalSection(&g_ov_lock);
        if (!show) {
            if (IsWindowVisible(w)) ShowWindow(w, SW_HIDE);
            return 0;
        }
        GetClientRect(g_ov_drawn.game, &cr);
        ClientToScreen(g_ov_drawn.game, &p);
        SetWindowPos(w, HWND_TOPMOST, p.x, p.y, cr.right, cr.bottom, SWP_NOACTIVATE | SWP_SHOWWINDOW);
        return 0;
    }
    return DefWindowProcA(w, msg, wp, lp);
}

static DWORD WINAPI overlay_thread(LPVOID unused)
{
    WNDCLASSA wc;
    HWND w;
    MSG msg;
    (void)unused;
    ZeroMemory(&wc, sizeof wc);
    wc.lpfnWndProc = overlay_proc;
    wc.hInstance = GetModuleHandleA(NULL);
    wc.lpszClassName = "PegglePadOverlay";
    RegisterClassA(&wc);
    w = CreateWindowExA(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW,
                        "PegglePadOverlay", "", WS_POPUP, 0, 0, 100, 100, NULL, NULL, wc.hInstance, NULL);
    if (!w) { logf_("overlay: could not create the window (error %lu)", GetLastError()); return 0; }
    SetLayeredWindowAttributes(w, OV_KEY, 0, LWA_COLORKEY);
    SetTimer(w, 1, 33, NULL);
    logf_("overlay: ready");
    while (GetMessageA(&msg, NULL, 0, 0) > 0) { TranslateMessage(&msg); DispatchMessageA(&msg); }
    return 0;
}

static void overlay_update(HWND h, const TARGET *focus, int active, DWORD last_input)
{
    EnterCriticalSection(&g_ov_lock);
    ZeroMemory(&g_ov, sizeof g_ov);   /* also clears padding, the struct is compared with memcmp */
    g_ov.game = active ? h : NULL;
    g_ov.gameplay = g_gameplay;
    g_ov.has_back = back_target() != NULL;
    if (focus) { g_ov.ring = 1; target_rect(focus, &g_ov.rx, &g_ov.ry, &g_ov.rw, &g_ov.rh); }
    picture_rect(h, &g_ov.ox, &g_ov.oy, &g_ov.sx, &g_ov.sy);
    g_hud.active = active;
    g_hud.gameplay = g_gameplay;
    g_hud.has_back = g_ov.has_back;
    g_hud.hints = (g_ov.has_back ? HB_BACK : 0) | (g_edit ? HB_EDIT : 0) | (g_board_menu.ptr ? HB_MENU : 0) |
                  (!g_edit && pager_target(0) ? HB_PAGER : 0);
    g_hud.ntargets = g_ntargets;
    for (int i = 0; i < g_ntargets; i++) {
        g_hud.tr[i][0] = (short)g_targets[i].x; g_hud.tr[i][1] = (short)g_targets[i].y;
        g_hud.tr[i][2] = (short)g_targets[i].w; g_hud.tr[i][3] = (short)g_targets[i].h;
    }
    g_hud.ring = g_ov.ring; g_hud.rx = g_ov.rx; g_hud.ry = g_ov.ry; g_hud.rw = g_ov.rw; g_hud.rh = g_ov.rh;
    g_hud.ring_ptr = 0;
    if (focus && rd(focus->ptr, &g_hud.ring_vt, 4)) {
        g_hud.ring_ptr = focus->ptr;
        g_hud.ring_ww = focus->w; g_hud.ring_wh = focus->h;
        g_hud.ring_dx = g_ov.rx - focus->x; g_hud.ring_dy = g_ov.ry - focus->y;
    }
    g_hud.last_input = last_input;
    LeaveCriticalSection(&g_ov_lock);
}

/* ---------- hiding the mouse pointer while the controller is in use ----------
 *
 * The game checks every frame that the real pointer is inside its window and
 * ignores clicks otherwise, so the pointer cannot be moved away: it is hidden
 * instead. The game never calls ShowCursor (it only uses SetCursor, also
 * outside WM_SETCURSOR), so lowering the display count on the thread that
 * owns the window hides it whatever cursor the game sets. That must happen
 * on the game's main thread: we subclass its window and do it from there.
 * Raw mouse input (WM_INPUT) tells real mouse use apart from the pointer
 * moves we make ourselves (SetCursorPos makes no raw input).
 */

#define WM_PEGGLEPAD (WM_APP + 0x3a7)
static WNDPROC g_game_proc;
static HWND    g_sub_hwnd;
static int     g_sub_unicode;
static volatile LONG g_mouse_last = 1;   /* 1 = the real mouse was used after the controller */
static volatile LONG g_want_hidden;      /* set by the pad thread */
static int     g_cursor_hidden;          /* main thread only */

static void apply_cursor(void)
{
    int want = g_want_hidden && !g_mouse_last;
    if (want && !g_cursor_hidden) { int n = ShowCursor(FALSE); g_cursor_hidden = 1; logf_("cursor: hidden (%d)", n); }
    else if (!want && g_cursor_hidden) { int n = ShowCursor(TRUE); g_cursor_hidden = 0; logf_("cursor: shown (%d)", n); }
}

static LRESULT CALLBACK game_wndproc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg == WM_INPUT) {
        RAWINPUT ri;
        UINT sz = sizeof ri;
        if (GetRawInputData((HRAWINPUT)lp, RID_INPUT, &ri, &sz, sizeof(RAWINPUTHEADER)) != (UINT)-1 &&
            ri.header.dwType == RIM_TYPEMOUSE &&
            (ri.data.mouse.lLastX || ri.data.mouse.lLastY || ri.data.mouse.usButtonFlags)) {
            g_mouse_last = 1;
            apply_cursor();
        }
    } else if (msg == WM_PEGGLEPAD) {
        if (wp == 1) {
            RAWINPUTDEVICE rid;
            rid.usUsagePage = 1; rid.usUsage = 2;   /* generic desktop, mouse */
            rid.dwFlags = 0; rid.hwndTarget = h;
            if (!RegisterRawInputDevices(&rid, 1, sizeof rid))
                logf_("cursor: no raw mouse input (error %lu)", GetLastError());
            else logf_("cursor: raw mouse input registered");
        }
        apply_cursor();
        return 0;
    }
    return g_sub_unicode ? CallWindowProcW(g_game_proc, h, msg, wp, lp) : CallWindowProcA(g_game_proc, h, msg, wp, lp);
}

static void subclass_game_window(HWND h)
{
    LONG_PTR old;
    if (!g_in_game || h == g_sub_hwnd) return;
    g_sub_hwnd = h;
    g_sub_unicode = IsWindowUnicode(h);
    old = g_sub_unicode ? SetWindowLongPtrW(h, GWLP_WNDPROC, (LONG_PTR)game_wndproc)
                        : SetWindowLongPtrA(h, GWLP_WNDPROC, (LONG_PTR)game_wndproc);
    if (!old) { logf_("cursor: cannot subclass the game window (error %lu)", GetLastError()); return; }
    g_game_proc = (WNDPROC)old;
    PostMessageA(h, WM_PEGGLEPAD, 1, 0);
    logf_("cursor: game window subclassed, the pointer hides while the controller is in use");
}

/* ---------- main input loop ---------- */

static double stick(SHORT x, SHORT y, double *ox, double *oy)
{
    double fx = x / 32767.0, fy = y / 32767.0;
    double mag = sqrt(fx * fx + fy * fy);
    if (mag > 1) mag = 1;
    *ox = fx; *oy = fy;
    return mag;
}

static void clamp_cursor(void)
{
    if (g_cx < 0) g_cx = 0;
    if (g_cy < 0) g_cy = 0;
    if (g_cx > cfg.game_w - 1) g_cx = cfg.game_w - 1;
    if (g_cy > cfg.game_h - 1) g_cy = cfg.game_h - 1;
}

#include "present.c"

static TARGET *find_target(DWORD ptr)
{
    if (!ptr) return NULL;
    for (int i = 0; i < g_ntargets; i++) if (g_targets[i].ptr == ptr) return &g_targets[i];
    return NULL;
}

static DWORD WINAPI pad_thread(LPVOID unused)
{
    PAD_STATE st;
    WORD prev = 0;
    double aim_deg = 0;   /* 0 = straight down, positive = to the right */
    int aim_active = 0, prev_step = 0, was_gameplay = -1, had_pad = 0;
    double step_held = 0;
    DWORD next_aim_log = 0, next_scan = 0, next_present = 0;
    DWORD focus = 0;          /* widget the menu focus is on, 0 = none */
    int free_cursor = 0;      /* 1 = the right stick moved the cursor away */
    int nav_dir = 0;          /* held menu direction: 1 up 2 down 3 left 4 right */
    int auto_focus = 0;       /* 1 = focus was chosen for the player, not by them */
    DWORD nav_next = 0, slider_hold = 0, last_input = 0;
    LARGE_INTEGER freq, last, now;
    char path[MAX_PATH];
    (void)unused;

    GetModuleFileNameA(NULL, path, MAX_PATH);
    if (!g_log) open_log("a");
    logf_("pad: peggle-pad %s running in %s (pid %lu)", PP_VERSION, path, GetCurrentProcessId());

    if (!load_xinput()) return 0;
    load_config();
    if (g_in_game) identify_build();
    if (g_in_game) {
        /* 1 ms timer resolution: the game paces its frames with Sleep(), which
           otherwise oversleeps and gives about 90 instead of 100 frames a second */
        HMODULE mm = LoadLibraryA("winmm.dll");
        FARPROC tbp = mm ? GetProcAddress(mm, "timeBeginPeriod") : NULL;
        if (tbp) ((UINT (WINAPI *)(UINT))tbp)(1);
    }
    InitializeCriticalSection(&g_ov_lock);
    if (cfg.overlay) CreateThread(NULL, 0, overlay_thread, NULL, 0, NULL);
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&last);

    for (;;) {
        HWND h;
        double dt, lx, ly, rx, ry, lmag, rmag;
        WORD b, pressed, released;
        int moved = 0, have_pad;
        TARGET *ft;
        DWORD ms;

        Sleep(4);
        QueryPerformanceCounter(&now);
        dt = (double)(now.QuadPart - last.QuadPart) / freq.QuadPart;
        last = now;
        ms = GetTickCount();

        h = game_window(ms);
        have_pad = read_pad(&st, ms);
        /* a controller just connected: read the screen first, so that a
           button already down in its first state lands on the right button */
        if (have_pad && !had_pad) next_scan = ms;
        had_pad = have_pad;
        if (!h) { prev = 0; continue; }

        if ((int)(ms - next_scan) >= 0) {
            next_scan = ms + 50;
            scan_ui(h);
            if (g_in_game && g_wm && g_ddi && (int)(ms - next_present) >= 0) {
                next_present = ms + 500;
                present_tick(h);
            }
            if (g_gameplay != was_gameplay) {
                was_gameplay = g_gameplay;
                focus = 0; free_cursor = 0; nav_dir = 0; auto_focus = 0;
                if (g_gameplay) {
                    /* put the pointer back on the aim line, so that A shoots
                       instead of clicking whatever the menu left it on */
                    double a = aim_deg * PI / 180.0;
                    g_cx = cfg.cannon_x + sin(a) * cfg.radius;
                    g_cy = cfg.cannon_y + cos(a) * cfg.radius;
                    aim_active = 1;
                    if (have_pad) send_mouse(h, WM_MOUSEMOVE);
                }
            }
            if (!g_gameplay && have_pad) {
                ft = find_target(focus);
                if (!ft && focus && g_last_ft.ptr == focus) remember_focus(&g_last_ft, ms);
                if (g_ntargets > 0 && !free_cursor && (!ft || (auto_focus && ft != &g_targets[start_target(ms)]))) {
                    /* new screen: start on its main button, or back on the
                       button that opened the dialog that just closed. Screens
                       build up over a few frames, so follow along until the
                       player moves. */
                    ft = &g_targets[start_target(ms)];
                    if (ft->ptr != focus) {
                        logf_("ui: start on '%s' (%d,%d %dx%d)", ft->label, ft->x, ft->y, ft->w, ft->h);
                        log_targets();
                    }
                    focus = ft->ptr;
                    auto_focus = 1;
                }
                if (ft && !free_cursor && (int)(ms - slider_hold) >= 0) {
                    /* keep the pointer on the button, also while it slides in */
                    int rx, ry, rw, rh;
                    double cx, cy;
                    target_rect(ft, &rx, &ry, &rw, &rh);
                    cx = rx + rw / 2.0; cy = ry + rh / 2.0;
                    if (fabs(cx - g_cx) > 0.5 || fabs(cy - g_cy) > 0.5) {
                        g_cx = cx; g_cy = cy;
                        send_mouse(h, WM_MOUSEMOVE);
                    }
                }
            }
            ft = (!g_gameplay && !free_cursor) ? find_target(focus) : NULL;
            if (ft) g_last_ft = *ft;
            if (g_in_game && cfg.hide_cursor) subclass_game_window(h);
            {
                /* the controller counts as in use until the real mouse moves */
                int active = have_pad && (!g_game_proc || !g_mouse_last);
                LONG hide = active && cfg.hide_cursor && GetForegroundWindow() == h;
                overlay_update(h, ft, active, last_input);
                if (g_game_proc && hide != g_want_hidden) {
                    g_want_hidden = hide;
                    PostMessageA(h, WM_PEGGLEPAD, 0, 0);
                }
            }
        }
        if (!have_pad) { prev = 0; continue; }

        b = st.Gamepad.wButtons;
        pressed = b & ~prev;
        released = prev & ~b;
        prev = b;
        if (pressed) logf_("pad: buttons pressed 0x%04x", pressed);
        if (b || st.Gamepad.bLeftTrigger > 40 || st.Gamepad.bRightTrigger > 40 ||
            abs(st.Gamepad.sThumbLX) > cfg.deadzone * 32767 || abs(st.Gamepad.sThumbLY) > cfg.deadzone * 32767 ||
            abs(st.Gamepad.sThumbRX) > cfg.deadzone * 32767 || abs(st.Gamepad.sThumbRY) > cfg.deadzone * 32767) {
            last_input = ms;
            if (g_mouse_last) { g_mouse_last = 0; next_scan = ms; }   /* show the UI and hide the pointer now */
        }

        lmag = stick(st.Gamepad.sThumbLX, st.Gamepad.sThumbLY, &lx, &ly);
        rmag = stick(st.Gamepad.sThumbRX, st.Gamepad.sThumbRY, &rx, &ry);
        (void)lmag;

        if (rmag > cfg.deadzone) {
            /* right stick: free cursor, for the few things that are not buttons */
            double k = (rmag - cfg.deadzone) / (1 - cfg.deadzone);
            g_cx += rx / rmag * k * k * cfg.cursor_speed * dt;
            g_cy -= ry / rmag * k * k * cfg.cursor_speed * dt;
            clamp_cursor();
            aim_active = 0;
            free_cursor = 1;
            moved = 1;
        } else if (!g_gameplay) {
            /* menu: D-pad or left stick jumps from button to button */
            int dir = 0;
            if (b & BTN_DPAD_UP) dir = 1;
            else if (b & BTN_DPAD_DOWN) dir = 2;
            else if (b & BTN_DPAD_LEFT) dir = 3;
            else if (b & BTN_DPAD_RIGHT) dir = 4;
            else if (fabs(lx) > 0.6 || fabs(ly) > 0.6)
                dir = fabs(ly) >= fabs(lx) ? (ly > 0 ? 1 : 2) : (lx < 0 ? 3 : 4);

            if (dir && (dir != nav_dir || (int)(ms - nav_next) >= 0)) {
                static const int dxs[] = { 0, 0, 0, -1, 1 }, dys[] = { 0, -1, 1, 0, 0 };
                TARGET *cur = free_cursor ? NULL : find_target(focus);
                int i = -1, sel, cnt, lh;
                double lpos;
                nav_next = ms + (dir != nav_dir ? 380 : 170);
                auto_focus = 0;
                if (g_edit) {
                    /* typing a name: up/down changes the last letter, right
                       adds a letter, left removes one */
                    type_name(h, dir);
                } else if (cur && dir <= 2 && list_info(cur, &sel, &cnt, &lpos, &lh) &&
                           sel + (dir == 2 ? 1 : -1) >= 0 && sel + (dir == 2 ? 1 : -1) < cnt &&
                           cur->y + 4 + (sel + (dir == 2 ? 1 : -1) - lpos) * lh >= cur->y &&
                           cur->y + 4 + (sel + (dir == 2 ? 1 : -1) - lpos + 1) * lh <= cur->y + cur->h) {
                    /* a list: up/down picks the line above or below (a click on it) */
                    int ns = sel + (dir == 2 ? 1 : -1);
                    g_cx = cur->x + cur->w / 2.0;
                    g_cy = cur->y + 4 + (ns - lpos + 0.5) * lh;
                    send_mouse(h, WM_MOUSEMOVE);
                    g_lbutton = 1; send_mouse(h, WM_LBUTTONDOWN);
                    g_lbutton = 0; send_mouse(h, WM_LBUTTONUP);
                    next_scan = ms;
                } else if (cur && cur->slider && dir >= 3) {
                    /* slider: left/right drags the thumb a step */
                    double v = 0, thumb = cur->h * 0.8, nv;
                    if (rd(cur->ptr + 0x90, &v, sizeof v) && v >= 0 && v <= 1) {
                        nv = v + (dir == 4 ? 0.1 : -0.1);
                        if (nv < 0) nv = 0;
                        if (nv > 1) nv = 1;
                        g_cx = cur->x + thumb / 2 + v * (cur->w - thumb);
                        g_cy = cur->y + cur->h / 2.0;
                        send_mouse(h, WM_MOUSEMOVE);
                        g_lbutton = 1; send_mouse(h, WM_LBUTTONDOWN);
                        g_cx += (nv - v) * (cur->w - thumb);
                        send_mouse(h, WM_MOUSEMOVE);
                        g_lbutton = 0; send_mouse(h, WM_LBUTTONUP);
                        g_cx = cur->x + cur->w / 2.0;
                        slider_hold = ms + 150;   /* let the click land before the pointer goes back */
                    }
                } else if (cur) {
                    i = pick_dir(cur->x, cur->y, cur->w, cur->h, dxs[dir], dys[dir], cur->ptr);
                } else {
                    i = pick_dir(g_cx, g_cy, 0, 0, dxs[dir], dys[dir], 0);
                }
                if (i >= 0) {
                    int rx, ry, rw, rh;
                    focus = g_targets[i].ptr;
                    free_cursor = 0;
                    target_rect(&g_targets[i], &rx, &ry, &rw, &rh);
                    g_cx = rx + rw / 2.0;
                    g_cy = ry + rh / 2.0;
                    moved = 1;
                    next_scan = ms;   /* move the ring right away */
                }
            }
            nav_dir = dir;
        } else {
            /* Xbox 360 scheme: left stick turns the cannon, a held trigger
               slows it down, LB/RB and D-pad left/right move in tiny steps. */
            double turn = 0;
            int step = ((b & (BTN_DPAD_RIGHT | BTN_RB)) ? 1 : 0) - ((b & (BTN_DPAD_LEFT | BTN_LB)) ? 1 : 0);
            int slow = st.Gamepad.bLeftTrigger > 40 || st.Gamepad.bRightTrigger > 40;

            if (fabs(lx) > cfg.deadzone) {
                double k = (fabs(lx) - cfg.deadzone) / (1 - cfg.deadzone);
                if (k > 1) k = 1;
                turn += (lx > 0 ? 1 : -1) * k * k * cfg.aim_deg_per_sec * (slow ? cfg.slow_factor : 1) * dt;
            }
            if (step != prev_step) {
                step_held = 0;
                if (step) turn += step * cfg.step_deg;      /* one tap = one step */
            } else if (step) {
                step_held += dt;                            /* held = slow glide */
                if (step_held > 0.35) turn += step * cfg.step_repeat_deg_per_sec * dt;
            }
            prev_step = step;

            if (turn != 0) {
                double a;
                if (!aim_active) {
                    /* start from where the cursor is now */
                    aim_deg = atan2(g_cx - cfg.cannon_x, g_cy - cfg.cannon_y) * 180.0 / PI;
                    aim_active = 1;
                }
                aim_deg += turn;   /* positive = towards the right of the screen */
                if (aim_deg < cfg.min_deg) aim_deg = cfg.min_deg;
                if (aim_deg > cfg.max_deg) aim_deg = cfg.max_deg;
                a = aim_deg * PI / 180.0;
                g_cx = cfg.cannon_x + sin(a) * cfg.radius;
                g_cy = cfg.cannon_y + cos(a) * cfg.radius;
                free_cursor = 0;
                moved = 1;
            }
        }

        if (moved) {
            send_mouse(h, WM_MOUSEMOVE);
            if ((int)(ms - next_aim_log) >= 0) {
                int x, y;
                game_to_client(h, &x, &y);
                logf_("move: %s game=(%.0f,%.0f) client=(%d,%d) foreground=%d",
                      g_gameplay ? (aim_active ? "aim" : "cursor") : "menu", g_cx, g_cy, x, y,
                      GetForegroundWindow() == h);
                next_aim_log = ms + 1000;
            }
        }

        if ((pressed & BTN_A) && !g_gameplay && g_edit) {
            /* an empty name would not be taken: give it one */
            char s[64];
            if (edit_text(s, sizeof s) == 0) {
                const char *def = "SPILLER";
                for (; *def; def++) post_char(h, *def);
                logf_("pad: empty name, typed a default name");
            }
        }
        if ((pressed & (BTN_LB | BTN_RB)) && !g_gameplay && !g_edit) {
            TARGET *t = pager_target((pressed & BTN_RB) != 0);
            if (t) {
                double sx = g_cx, sy = g_cy;
                logf_("pad: %s turns the page", (pressed & BTN_RB) ? "RB" : "LB");
                g_cx = t->x + t->w / 2.0; g_cy = t->y + t->h / 2.0;
                send_mouse(h, WM_MOUSEMOVE);
                g_lbutton = 1; send_mouse(h, WM_LBUTTONDOWN);
                g_lbutton = 0; send_mouse(h, WM_LBUTTONUP);
                g_cx = sx; g_cy = sy;
                send_mouse(h, WM_MOUSEMOVE);
            }
        }
        if (pressed & BTN_A)  { g_lbutton = 1; send_mouse(h, WM_LBUTTONDOWN); }
        if (released & BTN_A) { g_lbutton = 0; send_mouse(h, WM_LBUTTONUP); }
        if (pressed & BTN_X)  { g_rbutton = 1; send_mouse(h, WM_RBUTTONDOWN); }
        if (released & BTN_X) { g_rbutton = 0; send_mouse(h, WM_RBUTTONUP); }
        /* B = the screen's own back button. Start = the Menu button while
           playing, otherwise the same as B. Back (View) is what many players
           try first for "back" and "menu": B in menus, Start while playing. */
        if (pressed & BTN_BACK) pressed = (pressed & ~BTN_BACK) | (g_gameplay ? BTN_START : BTN_B);
        if (pressed & (BTN_B | BTN_START)) {
            TARGET *t = NULL;
            if (g_gameplay) {
                if (pressed & BTN_START) {
                    t = find_label(menu_labels);
                    /* the board's round Menu button has no text: it is the first small button */
                    if (!t && g_ntargets > 0 && g_targets[0].w <= 80) t = &g_targets[0];
                }
            }
            else if ((pressed & BTN_B) || !g_board_menu.ptr) t = back_target();
            /* Start behind a dialog over the board (character choice, end of
               level): the board's own Menu button, the way out of those */
            if (!g_gameplay && !t && (pressed & BTN_START) && g_board_menu.ptr) t = &g_board_menu;
            if (t) {
                double sx = g_cx, sy = g_cy;
                logf_("pad: pressing the '%s' button", t->label);
                g_cx = t->x + t->w / 2.0; g_cy = t->y + t->h / 2.0;
                send_mouse(h, WM_MOUSEMOVE);
                g_lbutton = 1; send_mouse(h, WM_LBUTTONDOWN);
                g_lbutton = 0; send_mouse(h, WM_LBUTTONUP);
                if (g_gameplay) { g_cx = sx; g_cy = sy; }
            } else if (!g_gameplay) {
                send_key(h, VK_ESCAPE, 1);
                send_key(h, VK_ESCAPE, 0);
            }
        }
    }
    return 0;
}

/* ---------- shell side: get this DLL into the game process ----------
 *
 * Peggle.exe (the DRM shell) loads us as wsock32.dll. The game itself runs
 * as a child process, popcapgame1.exe. We load this same DLL into it, so
 * that everything else runs inside the game.
 */

static DWORD find_game_child(void)
{
    DWORD self = GetCurrentProcessId(), pid = 0;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    PROCESSENTRY32 pe;
    if (snap == INVALID_HANDLE_VALUE) return 0;
    pe.dwSize = sizeof pe;
    if (Process32First(snap, &pe)) {
        do {
            if (pe.th32ParentProcessID == self && !_strnicmp(pe.szExeFile, "popcapgame", 10)) pid = pe.th32ProcessID;
        } while (Process32Next(snap, &pe));
    }
    CloseHandle(snap);
    return pid;
}

static BOOL CALLBACK has_window_cb(HWND h, LPARAM lp)
{
    DWORD pid = 0;
    GetWindowThreadProcessId(h, &pid);
    if (pid == ((DWORD*)lp)[0] && IsWindowVisible(h)) { ((DWORD*)lp)[1] = 1; return FALSE; }
    return TRUE;
}

static int inject(DWORD pid)
{
    char path[MAX_PATH];
    HANDLE p, t;
    void *mem;
    DWORD code = 0;
    SIZE_T len, put = 0;
    GetModuleFileNameA(g_inst, path, MAX_PATH);
    len = strlen(path) + 1;
    p = OpenProcess(PROCESS_CREATE_THREAD | PROCESS_QUERY_INFORMATION | PROCESS_VM_OPERATION |
                    PROCESS_VM_WRITE | PROCESS_VM_READ, FALSE, pid);
    if (!p) { logf_("shell: cannot open the game process (error %lu)", GetLastError()); return 0; }
    mem = VirtualAllocEx(p, NULL, len, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!mem || !WriteProcessMemory(p, mem, path, len, &put)) {
        logf_("shell: cannot write to the game process (error %lu)", GetLastError());
        CloseHandle(p);
        return 0;
    }
    /* kernel32 sits at the same address in both 32-bit processes */
    t = CreateRemoteThread(p, NULL, 0,
                           (LPTHREAD_START_ROUTINE)GetProcAddress(GetModuleHandleA("kernel32.dll"), "LoadLibraryA"),
                           mem, 0, NULL);
    if (!t) { logf_("shell: cannot start a thread in the game process (error %lu)", GetLastError()); CloseHandle(p); return 0; }
    WaitForSingleObject(t, 10000);
    GetExitCodeThread(t, &code);
    CloseHandle(t);
    VirtualFreeEx(p, mem, 0, MEM_RELEASE);
    CloseHandle(p);
    logf_("shell: loaded %s into the game process %lu: %s", path, pid, code ? "ok" : "failed");
    return code != 0;
}

static DWORD WINAPI shell_thread(LPVOID unused)
{
    char path[MAX_PATH];
    DWORD start = GetTickCount();
    (void)unused;
    open_log("w");
    GetModuleFileNameA(NULL, path, MAX_PATH);
    logf_("peggle-pad %s loaded in the shell %s (pid %lu)", PP_VERSION, path, GetCurrentProcessId());
    {
        char v[8];
        if (GetEnvironmentVariableA("SteamNoOverlayUIDrawing", v, sizeof v))
            logf_("shell: SteamNoOverlayUIDrawing=%s for the game: no Steam overlay drawing in the picture "
                  "(Steam's FPS counter), SteamOverlay=1 in the ini keeps it", v);
        else logf_("shell: Steam's overlay is left on (SteamOverlay=1)");
    }
    for (;;) {
        DWORD q[2] = { find_game_child(), 0 };
        if (q[0]) EnumWindows(has_window_cb, (LPARAM)q);
        if (q[0] && q[1]) {
            char ini[MAX_PATH];
            lstrcpyA(ini, g_dir);
            lstrcatA(ini, "peggle-pad.ini");
            /* test switch: [debug] NoInject=1 acts as if loading into the game failed */
            if (GetPrivateProfileIntA("debug", "NoInject", 0, ini)) { logf_("shell: [debug] NoInject=1, not loading into the game"); break; }
            if (inject(q[0])) {
                /* the game process writes the rest of the log */
                if (g_log) { fclose(g_log); g_log = NULL; }
                return 0;
            }
            break;
        }
        if (GetTickCount() - start > 120000) { logf_("shell: no game process appeared"); break; }
        Sleep(50);
    }
    /* could not get in: drive the game from here instead, as before */
    logf_("shell: falling back to running in the shell process");
    return pad_thread(NULL);
}

/* The presenter needs the game in its windowed mode (we make that window
   borderless ourselves). The game reads this setting when it starts, which
   is after the shell has loaded us. */
/* Before we change the game's own settings the first time, their values are
   kept in HKCU\Software\peggle-pad\<game> (Orig<name>; the DWORD 0xffffffff
   in OrigMissing<name> when the game had none), so that install.ps1
   -Uninstall can put them back: ScreenMode (we set windowed) and
   WaitForVSync (the game saves 1 at exit while we run it). install.ps1
   records them at install time already; this covers a manual copy. Values
   that are recorded are never overwritten. */
/* The game's own settings key. The Steam games keep theirs under
   Software\Steam\<exe name>; Peggle World of Warcraft Edition (a free
   PopCap download, no DRM shell) under Software\PopCap\PeggleWoW. */
static void game_reg_key(const char *game, char *key)
{
    if (!lstrcmpiA(game, "PeggleWoW")) wsprintfA(key, "Software\\PopCap\\%s", game);
    else wsprintfA(key, "Software\\Steam\\%s", game);
}

static void record_original(const char *game, const char *value)
{
    char key[128], orig[64];
    HKEY src, dst;
    DWORD v = 0, n = sizeof v, type = 0, had;
    wsprintfA(key, "Software\\peggle-pad\\%s", game);
    if (RegCreateKeyExA(HKEY_CURRENT_USER, key, 0, NULL, 0, KEY_QUERY_VALUE | KEY_SET_VALUE, NULL, &dst, NULL) != ERROR_SUCCESS)
        return;
    wsprintfA(orig, "Orig%s", value);
    if (RegQueryValueExA(dst, orig, NULL, NULL, NULL, NULL) != ERROR_SUCCESS) {
        game_reg_key(game, key);
        had = RegOpenKeyExA(HKEY_CURRENT_USER, key, 0, KEY_QUERY_VALUE, &src) == ERROR_SUCCESS;
        if (had) {
            had = RegQueryValueExA(src, value, NULL, &type, (BYTE*)&v, &n) == ERROR_SUCCESS && type == REG_DWORD;
            RegCloseKey(src);
        }
        if (!had) v = 0xffffffff;   /* not there: uninstall deletes it again */
        RegSetValueExA(dst, orig, 0, REG_DWORD, (const BYTE*)&v, sizeof v);
    }
    RegCloseKey(dst);
}

static void force_windowed(const char *shell_exe)
{
    char ini[MAX_PATH], key[128], name[64], *dot, *slash;
    HKEY k;
    DWORD zero = 0;
    GetModuleFileNameA(g_inst, ini, MAX_PATH);
    slash = strrchr(ini, '\\');
    if (slash) slash[1] = 0;
    lstrcatA(ini, "peggle-pad.ini");
    lstrcpynA(name, shell_exe, sizeof name);
    dot = strrchr(name, '.');
    if (dot) *dot = 0;
    if (lstrcmpiA(name, "Peggle") && lstrcmpiA(name, "PeggleNights") && lstrcmpiA(name, "PeggleWoW"))
        return;   /* not a game we know */
    record_original(name, "ScreenMode");
    record_original(name, "WaitForVSync");
    if (running_under_wine() && !GetPrivateProfileIntA("debug", "WinePresenter", 0, ini)) {
        /* Proton: our own picture is off (see load_config). Under gamescope
           (Steam Deck / SteamOS / Bazzite Game Mode) the game's windowed mode
           is better than its own full screen: gamescope scales the window
           to the screen, and the game paces itself. Measured on a Steam box
           (60 Hz TV): own full screen 44 frames/s, windowed 60. On a normal
           Linux desktop windowed would mean a small 800x600 window, so the
           game's own setting is left alone there. */
        char gs[8];
        if (!GetEnvironmentVariableA("GAMESCOPE_WAYLAND_DISPLAY", gs, sizeof gs)) return;
        game_reg_key(name, key);
        if (RegCreateKeyExA(HKEY_CURRENT_USER, key, 0, NULL, 0, KEY_SET_VALUE, NULL, &k, NULL) == ERROR_SUCCESS) {
            RegSetValueExA(k, "ScreenMode", 0, REG_DWORD, (const BYTE*)&zero, sizeof zero);
            RegCloseKey(k);
        }
        return;
    }
    if (!GetPrivateProfileIntA("pad", "Presenter", 1, ini)) return;
    {
        /* Without Direct3D 11 the presenter cannot run: leave the game's own
           screen mode alone then (SearchPath: no loading inside DllMain) */
        char p[MAX_PATH], *fp;
        if (GetPrivateProfileIntA("debug", "NoD3D11", 0, ini) ||
            !SearchPathA(NULL, "d3d11.dll", NULL, MAX_PATH, p, &fp) ||
            !SearchPathA(NULL, "d3dcompiler_47.dll", NULL, MAX_PATH, p, &fp)) return;
    }
    game_reg_key(name, key);
    if (RegOpenKeyExA(HKEY_CURRENT_USER, key, 0, KEY_SET_VALUE, &k) == ERROR_SUCCESS) {
        RegSetValueExA(k, "ScreenMode", 0, REG_DWORD, (const BYTE*)&zero, sizeof zero);
        RegCloseKey(k);
    }
}

/* The small "FPS 70 â†“35 â†‘188" counter in the bottom-left corner of the
   picture is Steam's own in-game FPS counter (Steam settings, In Game,
   "In-game FPS counter"; it is a Steam-wide setting). In this DirectDraw game
   Steam's overlay draws it into the game's 800x600 picture, so it is scaled up
   with it and sits on top of the game's Menu button. Steam's overlay skips all
   its in-game drawing when SteamNoOverlayUIDrawing is set in the game's
   environment. The shell starts the game process, so setting it here (before
   that) is enough. SteamOverlay=1 in the ini keeps Steam's overlay. */
static void steam_overlay_env(void)
{
    char ini[MAX_PATH], *slash;
    GetModuleFileNameA(g_inst, ini, MAX_PATH);
    slash = strrchr(ini, '\\');
    if (slash) slash[1] = 0;
    lstrcatA(ini, "peggle-pad.ini");
    if (GetPrivateProfileIntA("pad", "SteamOverlay", 0, ini)) return;
    SetEnvironmentVariableA("SteamNoOverlayUIDrawing", "1");
}

BOOL WINAPI DllMain(HINSTANCE inst, DWORD reason, LPVOID reserved)
{
    (void)reserved;
    if (reason == DLL_PROCESS_ATTACH) {
        char exe[MAX_PATH], name[64], *base;
        HANDLE once;
        DisableThreadLibraryCalls(inst);
        g_inst = inst;
        /* one instance per process, however many times we get loaded */
        wsprintfA(name, "peggle-pad-%lu", GetCurrentProcessId());
        once = CreateMutexA(NULL, TRUE, name);
        if (GetLastError() == ERROR_ALREADY_EXISTS) { if (once) CloseHandle(once); return TRUE; }
        GetModuleFileNameA(NULL, exe, MAX_PATH);
        base = strrchr(exe, '\\');
        base = base ? base + 1 : exe;
        if (!_strnicmp(base, "popcapgame", 10)) {
            g_in_game = 1;
            CreateThread(NULL, 0, pad_thread, NULL, 0, NULL);     /* inside the game */
        } else if (!lstrcmpiA(base, "PeggleWoW.exe")) {
            /* Peggle World of Warcraft Edition has no DRM shell: PeggleWoW.exe
               is the game and imports wsock32 itself, so we are already inside.
               DllMain runs before the game reads its settings. */
            g_in_game = 1;
            force_windowed(base);
            steam_overlay_env();
            CreateThread(NULL, 0, pad_thread, NULL, 0, NULL);
        } else {
            force_windowed(base);
            steam_overlay_env();
            CreateThread(NULL, 0, shell_thread, NULL, 0, NULL);   /* inside the DRM shell */
        }
    }
    return TRUE;
}