/*
 * focus_jumper.c
 * CSC413/CSE315 - Design of Operating Systems
 * Part B: The Wandering Active Window (Focus Jumper)
 *
 * A small background Win32 tool that watches for mouse clicks inside the
 * current foreground window and nudges that window 50 pixels left/right
 * every time it's clicked, bouncing off the screen edges.
 *
 * Key Win32 APIs used (as required by the spec):
 *   GetForegroundWindow() - identify the window the user is interacting with
 *   GetWindowRect()       - read its current screen position/size
 *   SetWindowPos()        - move it (chosen over MoveWindow so we can keep
 *                           its size unchanged and skip z-order/activation
 *                           changes with SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE)
 *   GetSystemMetrics()    - read screen width/height so we know the bounds
 *                           to bounce off of
 *   RegisterHotKey()      - global hotkeys to pause/resume and to quit,
 *                           since this tool has no visible window/menu
 *
 * How it detects "the user clicked inside the window":
 *   A low-level mouse hook (WH_MOUSE_LL, via SetWindowsHookEx) is used to
 *   observe WM_LBUTTONDOWN system-wide. On each left click we simply ask
 *   GetForegroundWindow() who's currently active and nudge that window.
 *   (A low-level hook needs a live message loop in this thread, which is
 *   also what lets RegisterHotKey's WM_HOTKEY messages get delivered.)
 *
 * Hotkeys:
 *   Ctrl+Alt+P  - toggle the effect on/off (Pause/resume)
 *   Ctrl+Alt+Q  - quit the tool
 *
 * Safety behavior:
 *   - Never moves the desktop, the shell/taskbar window, or a window
 *     belonging to this program's own process (so it doesn't yank around
 *     its own console window while you're trying to read its output).
 *   - Skips minimized windows (nothing sensible to move).
 *   - Clamps movement to the screen bounds and flips direction when it
 *     would go off-screen, so the window "bounces" back and forth instead
 *     of walking off the edge of the monitor.
 *
 * Build (from Windows, with MinGW/MSYS2 or in an IDE like CodeBlocks/
 * Visual Studio - see README.md in this folder):
 *     gcc -O2 -o focus_jumper.exe focus_jumper.c -luser32
 *
 * Run:
 *     focus_jumper.exe
 * (Console window shows status; click inside any other window to see it jump.)
 */

#include <windows.h>
#include <stdio.h>

#define JUMP_DISTANCE      50
#define HOTKEY_ID_TOGGLE   1
#define HOTKEY_ID_QUIT     2

static HHOOK g_mouse_hook = NULL;
static BOOL  g_enabled = TRUE;
static int   g_direction = 1; /* +1 = move right next time, -1 = move left */

/* Returns TRUE if hwnd belongs to this process (so we never move our own
 * console window out from under ourselves). */
static BOOL is_own_window(HWND hwnd) {
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    return pid == GetCurrentProcessId();
}

/* Nudges the current foreground window 50px left/right, bouncing off the
 * edges of the primary screen. */
static void jump_foreground_window(void) {
    HWND fg = GetForegroundWindow();
    if (fg == NULL) return;
    if (fg == GetDesktopWindow() || fg == GetShellWindow()) return;
    if (is_own_window(fg)) return;
    if (IsIconic(fg)) return; /* minimized - nothing useful to move */

    RECT rect;
    if (!GetWindowRect(fg, &rect)) return;

    int width = rect.right - rect.left;
    int screen_w = GetSystemMetrics(SM_CXSCREEN);

    int new_x = rect.left + (g_direction * JUMP_DISTANCE);

    /* Bounce off screen edges instead of walking off-screen */
    if (new_x < 0) {
        new_x = 0;
        g_direction = 1;
    } else if (new_x + width > screen_w) {
        new_x = screen_w - width;
        if (new_x < 0) new_x = 0;
        g_direction = -1;
    } else {
        /* Flip direction for next time so the window visibly "wanders"
         * back and forth rather than always drifting one way */
        g_direction = -g_direction;
    }

    SetWindowPos(fg, NULL, new_x, rect.top, 0, 0,
                 SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);

    printf("[jump] moved window to x=%d (screen width=%d)\n", new_x, screen_w);
    fflush(stdout);
}

/* Low-level mouse hook callback: fires for every mouse event system-wide.
 * We only act on left-button-down, and only pass through / never swallow
 * the click, so normal clicking still works everywhere - we just also
 * nudge the window afterward. */
LRESULT CALLBACK LowLevelMouseProc(int nCode, WPARAM wParam, LPARAM lParam) {
    if (nCode == HC_ACTION && wParam == WM_LBUTTONDOWN && g_enabled) {
        jump_foreground_window();
    }
    return CallNextHookEx(g_mouse_hook, nCode, wParam, lParam);
}

int main(void) {
    printf("=== Focus Jumper (Wandering Active Window) ===\n");
    printf("Click inside any window to make it wander %d px per click.\n", JUMP_DISTANCE);
    printf("Hotkeys:  Ctrl+Alt+P = pause/resume    Ctrl+Alt+Q = quit\n\n");

    g_mouse_hook = SetWindowsHookEx(WH_MOUSE_LL, LowLevelMouseProc, GetModuleHandle(NULL), 0);
    if (g_mouse_hook == NULL) {
        fprintf(stderr, "Failed to install mouse hook (error %lu). "
                        "Try running as Administrator.\n", GetLastError());
        return 1;
    }

    if (!RegisterHotKey(NULL, HOTKEY_ID_TOGGLE, MOD_CONTROL | MOD_ALT, 'P')) {
        fprintf(stderr, "Warning: could not register Ctrl+Alt+P hotkey (error %lu)\n", GetLastError());
    }
    if (!RegisterHotKey(NULL, HOTKEY_ID_QUIT, MOD_CONTROL | MOD_ALT, 'Q')) {
        fprintf(stderr, "Warning: could not register Ctrl+Alt+Q hotkey (error %lu)\n", GetLastError());
    }

    MSG msg;
    BOOL running = TRUE;
    while (running && GetMessage(&msg, NULL, 0, 0)) {
        if (msg.message == WM_HOTKEY) {
            if (msg.wParam == HOTKEY_ID_TOGGLE) {
                g_enabled = !g_enabled;
                printf("[hotkey] Focus Jumper %s\n", g_enabled ? "RESUMED" : "PAUSED");
                fflush(stdout);
            } else if (msg.wParam == HOTKEY_ID_QUIT) {
                printf("[hotkey] Quit requested.\n");
                running = FALSE;
            }
        }
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }

    UnregisterHotKey(NULL, HOTKEY_ID_TOGGLE);
    UnregisterHotKey(NULL, HOTKEY_ID_QUIT);
    UnhookWindowsHookEx(g_mouse_hook);

    printf("Focus Jumper exited cleanly.\n");
    return 0;
}
