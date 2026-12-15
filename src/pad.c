/*
 * peggle-pad: gamepad (XInput) controls for Peggle Deluxe / Peggle Nights.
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

#define PI 3.14159265358979

/* ---------- log ---------- */

static char g_dir[MAX_PATH];   /* folder of the host exe, with trailing \ */
static FILE *g_log;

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
        /* asking for an empty slot is slow, so do that only once a second */
        if (!connected[i] && (int)(now_ms - next_probe[i]) < 0) continue;
        ZeroMemory(&st[i], sizeof st[i]);
        r = g_get_state(i, &st[i]);
        if (r == 0) {
            if (!connected[i]) {
                logf_("pad: controller connected in slot %d", i);
                connected[i] = 1;
                last_pkt[i] = st[i].dwPacketNumber;
                if (active < 0) active = i;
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
            next_probe[i] = now_ms + 1000;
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
} cfg;

static void load_config(void)
{
    char ini[MAX_PATH], buf[64];
    lstrcpyA(ini, g_dir);
    lstrcatA(ini, "peggle-pad.ini");

    if (GetFileAttributesA(ini) == INVALID_FILE_ATTRIBUTES) {
        FILE *f = fopen(ini, "w");
        if (f) {
            fputs("; peggle-pad settings. Coordinates are in the game's 800x600 space.\n"
                  "[pad]\n"
                  "CannonX=400\n"
                  "CannonY=80\n"
                  "Radius=260\n"
                  "MinAngle=-88\n"
                  "MaxAngle=88\n"
                  "AimDegPerSec=120\n"
                  "SlowFactor=0.25\n"
                  "StepDeg=0.2\n"
                  "StepRepeatDegPerSec=4\n"
                  "Deadzone=0.30\n"
                  "MenuCursorSpeed=700\n"
                  "MoveRealCursor=1\n"
                  "; 0 = the picture keeps 4:3 inside the window, 1 = it is stretched to fill it\n"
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
#undef RD
    logf_("config: cannon=(%.0f,%.0f) radius=%.0f deadzone=%.2f realcursor=%d stretch=%d",
          cfg.cannon_x, cfg.cannon_y, cfg.radius, cfg.deadzone, cfg.move_real_cursor, cfg.stretch);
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

/* ---------- synthetic mouse ---------- */

static double g_cx = 400, g_cy = 300;   /* cursor in game coords */
static int g_lbutton, g_rbutton;

/* game coords (800x600) -> client coords of the game window */
static void game_to_client(HWND h, int *x, int *y)
{
    RECT r;
    double sx, sy, ox = 0, oy = 0;
    GetClientRect(h, &r);
    sx = (double)r.right / cfg.game_w;
    sy = (double)r.bottom / cfg.game_h;
    if (!cfg.stretch) {
        if (sx > sy) { ox = (r.right - cfg.game_w * sy) / 2; sx = sy; }
        else         { oy = (r.bottom - cfg.game_h * sx) / 2; sy = sx; }
    }
    *x = (int)(ox + g_cx * sx + 0.5);
    *y = (int)(oy + g_cy * sy + 0.5);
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

static DWORD WINAPI pad_thread(LPVOID unused)
{
    PAD_STATE st;
    WORD prev = 0;
    double aim_deg = 0;   /* 0 = straight down, positive = to the right */
    int aim_active = 0, prev_step = 0;
    double step_held = 0;
    DWORD next_aim_log = 0;
    LARGE_INTEGER freq, last, now;
    char path[MAX_PATH], *slash;
    (void)unused;

    GetModuleFileNameA(NULL, path, MAX_PATH);
    lstrcpyA(g_dir, path);
    slash = strrchr(g_dir, '\\');
    if (slash) slash[1] = 0;
    {
        char lp[MAX_PATH];
        lstrcpyA(lp, g_dir);
        lstrcatA(lp, "peggle-pad.log");
        g_log = fopen(lp, "w");
    }
    logf_("peggle-pad loaded in %s (pid %lu)", path, GetCurrentProcessId());

    if (!load_xinput()) return 0;
    load_config();
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&last);

    for (;;) {
        HWND h;
        double dt, lx, ly, rx, ry, lmag, rmag;
        WORD b, pressed, released;
        int moved = 0;
        DWORD ms;

        Sleep(4);
        QueryPerformanceCounter(&now);
        dt = (double)(now.QuadPart - last.QuadPart) / freq.QuadPart;
        last = now;
        ms = GetTickCount();

        h = game_window(ms);
        if (!read_pad(&st, ms)) { prev = 0; continue; }
        if (!h) { prev = 0; continue; }

        b = st.Gamepad.wButtons;
        pressed = b & ~prev;
        released = prev & ~b;
        prev = b;
        if (pressed) logf_("pad: buttons pressed 0x%04x", pressed);

        lmag = stick(st.Gamepad.sThumbLX, st.Gamepad.sThumbLY, &lx, &ly);
        rmag = stick(st.Gamepad.sThumbRX, st.Gamepad.sThumbRY, &rx, &ry);
        (void)ly; (void)lmag;

        if (rmag > cfg.deadzone) {
            /* right stick: free cursor, for menus until they get their own
               button-to-button navigation */
            double k = (rmag - cfg.deadzone) / (1 - cfg.deadzone);
            g_cx += rx / rmag * k * k * cfg.cursor_speed * dt;
            g_cy -= ry / rmag * k * k * cfg.cursor_speed * dt;
            clamp_cursor();
            aim_active = 0;
            moved = 1;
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
                moved = 1;
            }
        }

        if (moved) {
            send_mouse(h, WM_MOUSEMOVE);
            if ((int)(ms - next_aim_log) >= 0) {
                int x, y;
                game_to_client(h, &x, &y);
                logf_("move: %s game=(%.0f,%.0f) client=(%d,%d) foreground=%d",
                      aim_active ? "aim" : "cursor", g_cx, g_cy, x, y,
                      GetForegroundWindow() == h);
                next_aim_log = ms + 1000;
            }
        }

        if (pressed & BTN_A)  { g_lbutton = 1; send_mouse(h, WM_LBUTTONDOWN); }
        if (released & BTN_A) { g_lbutton = 0; send_mouse(h, WM_LBUTTONUP); }
        if (pressed & BTN_X)  { g_rbutton = 1; send_mouse(h, WM_RBUTTONDOWN); }
        if (released & BTN_X) { g_rbutton = 0; send_mouse(h, WM_RBUTTONUP); }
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
        /* Under Wine the unpacked game may load this DLL too. Only the
           first process (the shell) runs the pad thread. */
        CreateMutexA(NULL, TRUE, "peggle-pad-single-instance");
        if (GetLastError() != ERROR_ALREADY_EXISTS)
            CreateThread(NULL, 0, pad_thread, NULL, 0, NULL);
    }
    return TRUE;
}
