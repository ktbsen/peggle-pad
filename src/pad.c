/*
 * peggle-pad: ddraw.dll proxy that gives Peggle Deluxe / Peggle Nights
 * native-feeling gamepad controls (XInput).
 *
 * Stage 1 (this file): gameplay controls.
 *   - Right stick (or left stick):  absolute aim. The stick's direction
 *     is the cannon's direction, like on Xbox 360. Releasing the stick
 *     keeps the current aim.
 *   - LT / RT:   fine aim (rotate slowly left / right).
 *   - A:         fire / click.
 *   - B, Start:  Escape (back / pause menu).
 *   - RB (hold): speed up (right mouse button).
 *   - Back + left stick: free cursor for menus (until stage 2 adds
 *     button-to-button menu navigation).
 *
 * The game aims its cannon at the mouse position, so we post synthetic
 * mouse messages to the game window at a point on a circle around the
 * cannon. No game memory is patched.
 *
 * Settings: peggle-pad.ini next to the game exe (created on first run).
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

/* ---------- forwarding to the real ddraw.dll ---------- */

static HMODULE g_real;
static FARPROC p_Create, p_CreateEx, p_Clipper, p_EnumA, p_EnumExA,
               p_EnumW, p_EnumExW, p_CanUnload, p_GetClassObject;

static void load_real(void)
{
    char path[MAX_PATH];
    if (g_real) return;
    GetSystemDirectoryA(path, MAX_PATH);
    lstrcatA(path, "\\ddraw.dll");
    g_real = LoadLibraryA(path);
    if (!g_real) return;
    p_Create         = GetProcAddress(g_real, "DirectDrawCreate");
    p_CreateEx       = GetProcAddress(g_real, "DirectDrawCreateEx");
    p_Clipper        = GetProcAddress(g_real, "DirectDrawCreateClipper");
    p_EnumA          = GetProcAddress(g_real, "DirectDrawEnumerateA");
    p_EnumExA        = GetProcAddress(g_real, "DirectDrawEnumerateExA");
    p_EnumW          = GetProcAddress(g_real, "DirectDrawEnumerateW");
    p_EnumExW        = GetProcAddress(g_real, "DirectDrawEnumerateExW");
    p_CanUnload      = GetProcAddress(g_real, "DllCanUnloadNow");
    p_GetClassObject = GetProcAddress(g_real, "DllGetClassObject");
}

#define DDERR_GENERIC_ ((HRESULT)0x80004005L)
typedef HRESULT (WINAPI *fn3)(void*, void*, void*);
typedef HRESULT (WINAPI *fn4)(void*, void*, void*, void*);
typedef HRESULT (WINAPI *fn2)(void*, void*);
typedef HRESULT (WINAPI *fn0)(void);

HRESULT WINAPI Proxy_DirectDrawCreate(void *a, void *b, void *c)
{ load_real(); return p_Create ? ((fn3)p_Create)(a, b, c) : DDERR_GENERIC_; }
HRESULT WINAPI Proxy_DirectDrawCreateEx(void *a, void *b, void *c, void *d)
{ load_real(); return p_CreateEx ? ((fn4)p_CreateEx)(a, b, c, d) : DDERR_GENERIC_; }
HRESULT WINAPI Proxy_DirectDrawCreateClipper(void *a, void *b, void *c)
{ load_real(); return p_Clipper ? ((fn3)p_Clipper)(a, b, c) : DDERR_GENERIC_; }
HRESULT WINAPI Proxy_DirectDrawEnumerateA(void *a, void *b)
{ load_real(); return p_EnumA ? ((fn2)p_EnumA)(a, b) : DDERR_GENERIC_; }
HRESULT WINAPI Proxy_DirectDrawEnumerateExA(void *a, void *b, void *c)
{ load_real(); return p_EnumExA ? ((fn3)p_EnumExA)(a, b, c) : DDERR_GENERIC_; }
HRESULT WINAPI Proxy_DirectDrawEnumerateW(void *a, void *b)
{ load_real(); return p_EnumW ? ((fn2)p_EnumW)(a, b) : DDERR_GENERIC_; }
HRESULT WINAPI Proxy_DirectDrawEnumerateExW(void *a, void *b, void *c)
{ load_real(); return p_EnumExW ? ((fn3)p_EnumExW)(a, b, c) : DDERR_GENERIC_; }
HRESULT WINAPI Proxy_DllCanUnloadNow(void)
{ load_real(); return p_CanUnload ? ((fn0)p_CanUnload)() : S_FALSE; }
HRESULT WINAPI Proxy_DllGetClassObject(void *a, void *b, void *c)
{ load_real(); return p_GetClassObject ? ((fn3)p_GetClassObject)(a, b, c) : DDERR_GENERIC_; }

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

static XInputGetState_t load_xinput(void)
{
    static const char *names[] = { "xinput1_4.dll", "xinput1_3.dll", "xinput9_1_0.dll" };
    for (int i = 0; i < 3; i++) {
        HMODULE m = LoadLibraryA(names[i]);
        if (m) {
            FARPROC f = GetProcAddress(m, "XInputGetState");
            if (f) return (XInputGetState_t)f;
        }
    }
    return NULL;
}

/* ---------- settings ---------- */

static struct {
    int    game_w, game_h;     /* logical game resolution */
    double cannon_x, cannon_y; /* cannon pivot in game coords */
    double radius;             /* distance of the virtual aim point */
    double min_deg, max_deg;   /* aim limits, 0 = straight down, + = right */
    double fine_deg_per_sec;   /* trigger fine-aim speed at full press */
    double deadzone;           /* 0..1 */
    double cursor_speed;       /* menu cursor px/sec at full tilt */
    int    move_real_cursor;   /* 1 = also SetCursorPos */
} cfg;

static void load_config(void)
{
    char ini[MAX_PATH], *slash, buf[64];
    GetModuleFileNameA(NULL, ini, MAX_PATH);
    slash = strrchr(ini, '\\');
    if (slash) slash[1] = 0;
    lstrcatA(ini, "peggle-pad.ini");

    if (GetFileAttributesA(ini) == INVALID_FILE_ATTRIBUTES) {
        FILE *f = fopen(ini, "w");
        if (f) {
            fputs("; peggle-pad settings. Coordinates are in the game's 800x600 space.\n"
                  "[pad]\n"
                  "CannonX=400\n"
                  "CannonY=45\n"
                  "Radius=260\n"
                  "MinAngle=-88\n"
                  "MaxAngle=88\n"
                  "FineAimDegPerSec=12\n"
                  "Deadzone=0.30\n"
                  "MenuCursorSpeed=700\n"
                  "MoveRealCursor=1\n", f);
            fclose(f);
        }
    }
#define RD(key, def) (GetPrivateProfileStringA("pad", key, def, buf, sizeof buf, ini), atof(buf))
    cfg.game_w = 800; cfg.game_h = 600;
    cfg.cannon_x         = RD("CannonX", "400");
    cfg.cannon_y         = RD("CannonY", "45");
    cfg.radius           = RD("Radius", "260");
    cfg.min_deg          = RD("MinAngle", "-88");
    cfg.max_deg          = RD("MaxAngle", "88");
    cfg.fine_deg_per_sec = RD("FineAimDegPerSec", "12");
    cfg.deadzone         = RD("Deadzone", "0.30");
    cfg.cursor_speed     = RD("MenuCursorSpeed", "700");
    cfg.move_real_cursor = (int)RD("MoveRealCursor", "1");
#undef RD
}

/* ---------- finding the game window ---------- */

static HWND g_hwnd;

static BOOL CALLBACK enum_cb(HWND h, LPARAM lp)
{
    DWORD pid;
    (void)lp;
    GetWindowThreadProcessId(h, &pid);
    if (pid == GetCurrentProcessId() && IsWindowVisible(h) && !GetWindow(h, GW_OWNER)) {
        RECT r;
        GetClientRect(h, &r);
        if (r.right >= 320 && r.bottom >= 240) { g_hwnd = h; return FALSE; }
    }
    return TRUE;
}

static HWND game_window(void)
{
    if (g_hwnd && IsWindow(g_hwnd)) return g_hwnd;
    g_hwnd = NULL;
    EnumWindows(enum_cb, 0);
    return g_hwnd;
}

/* ---------- synthetic mouse ---------- */

static double g_cx = 400, g_cy = 300;   /* cursor in game coords */
static int g_lbutton, g_rbutton;

static void send_mouse(HWND h, UINT msg)
{
    RECT r;
    int x, y;
    WPARAM w = (g_lbutton ? MK_LBUTTON : 0) | (g_rbutton ? MK_RBUTTON : 0);
    GetClientRect(h, &r);
    x = (int)(g_cx * r.right / cfg.game_w + 0.5);
    y = (int)(g_cy * r.bottom / cfg.game_h + 0.5);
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

/* ---------- main input loop ---------- */

static double stick(SHORT x, SHORT y, double *ox, double *oy)
{
    double fx = x / 32767.0, fy = y / 32767.0;
    double mag = sqrt(fx * fx + fy * fy);
    if (mag > 1) mag = 1;
    *ox = fx; *oy = fy;
    return mag;
}

static DWORD WINAPI pad_thread(LPVOID unused)
{
    XInputGetState_t get_state;
    PAD_STATE st;
    WORD prev = 0;
    double aim_deg = 0;   /* 0 = straight down, positive = to the right */
    int aim_active = 0;
    LARGE_INTEGER freq, last, now;
    (void)unused;

    Sleep(1500);          /* let the game create its window */
    get_state = load_xinput();
    if (!get_state) return 0;
    load_config();
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&last);

    for (;;) {
        HWND h;
        double dt, lx, ly, rx, ry, lmag, rmag, sx, sy, smag;
        WORD b, pressed, released;
        int moved = 0;

        Sleep(4);
        QueryPerformanceCounter(&now);
        dt = (double)(now.QuadPart - last.QuadPart) / freq.QuadPart;
        last = now;

        h = game_window();
        if (!h) continue;

        ZeroMemory(&st, sizeof st);
        if (get_state(0, &st) != 0) { prev = 0; continue; }
        b = st.Gamepad.wButtons;
        pressed = b & ~prev;
        released = prev & ~b;
        prev = b;

        lmag = stick(st.Gamepad.sThumbLX, st.Gamepad.sThumbLY, &lx, &ly);
        rmag = stick(st.Gamepad.sThumbRX, st.Gamepad.sThumbRY, &rx, &ry);

        if ((b & BTN_BACK) && lmag > cfg.deadzone) {
            /* free menu cursor */
            double k = (lmag - cfg.deadzone) / (1 - cfg.deadzone);
            g_cx += lx / lmag * k * k * cfg.cursor_speed * dt;
            g_cy -= ly / lmag * k * k * cfg.cursor_speed * dt;
            if (g_cx < 0) g_cx = 0;
            if (g_cy < 0) g_cy = 0;
            if (g_cx > cfg.game_w - 1) g_cx = cfg.game_w - 1;
            if (g_cy > cfg.game_h - 1) g_cy = cfg.game_h - 1;
            aim_active = 0;
            moved = 1;
        } else {
            /* absolute aim: whichever stick is pushed further */
            if (rmag >= lmag) { sx = rx; sy = ry; smag = rmag; }
            else              { sx = lx; sy = ly; smag = lmag; }
            if (smag > cfg.deadzone) {
                /* stick up = straight down the board would be odd; on the
                   360 the stick points where the ball goes, so stick-down
                   aims down. atan2(x, -y): 0 deg = stick down. */
                aim_deg = atan2(sx, -sy) * 180.0 / 3.14159265358979;
                aim_active = 1;
                moved = 1;
            }
            /* triggers: fine aim */
            {
                double lt = st.Gamepad.bLeftTrigger / 255.0;
                double rt = st.Gamepad.bRightTrigger / 255.0;
                double d = (rt - lt) * cfg.fine_deg_per_sec * dt;
                if (lt > 0.1 || rt > 0.1) {
                    if (!aim_active) {
                        /* start fine aim from where the cursor is now */
                        aim_deg = atan2(g_cx - cfg.cannon_x, g_cy - cfg.cannon_y) * 180.0 / 3.14159265358979;
                        aim_active = 1;
                    }
                    aim_deg += d;   /* RT = right, LT = left */
                    moved = 1;
                }
            }
            if (moved && aim_active) {
                double a;
                if (aim_deg < cfg.min_deg) aim_deg = cfg.min_deg;
                if (aim_deg > cfg.max_deg) aim_deg = cfg.max_deg;
                a = aim_deg * 3.14159265358979 / 180.0;
                g_cx = cfg.cannon_x + sin(a) * cfg.radius;
                g_cy = cfg.cannon_y + cos(a) * cfg.radius;
            }
        }

        if (moved) send_mouse(h, WM_MOUSEMOVE);

        if (pressed & BTN_A)  { g_lbutton = 1; send_mouse(h, WM_LBUTTONDOWN); }
        if (released & BTN_A) { g_lbutton = 0; send_mouse(h, WM_LBUTTONUP); }
        if (pressed & BTN_RB)  { g_rbutton = 1; send_mouse(h, WM_RBUTTONDOWN); }
        if (released & BTN_RB) { g_rbutton = 0; send_mouse(h, WM_RBUTTONUP); }
        if (pressed & (BTN_B | BTN_START))  send_key(h, VK_ESCAPE, 1);
        if (released & (BTN_B | BTN_START)) send_key(h, VK_ESCAPE, 0);
    }
    return 0;
}

BOOL WINAPI DllMain(HINSTANCE inst, DWORD reason, LPVOID reserved)
{
    (void)reserved;
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(inst);
        CreateThread(NULL, 0, pad_thread, NULL, 0, NULL);
    }
    return TRUE;
}
