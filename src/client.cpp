// nxx.dll: menu y HUD en una ventana transparente propia.
// No lee ni modifica la memoria del juego.
#include <windows.h>
#include <windowsx.h>
#include <magnification.h>
#include <deque>
#include <string>
#include <cstdio>
#include <cstdlib>

static const COLORREF KEY = RGB(1, 0, 1);       // color transparente
static const COLORREF PANEL = RGB(14, 14, 15);
static const COLORREF OFFBG = RGB(32, 32, 34);
static const COLORREF ACCENT = RGB(120, 120, 126);
static const COLORREF WHITE = RGB(232, 232, 234);
static const COLORREF DIM = RGB(130, 130, 136);

struct Mod { const wchar_t* name; bool on; };
static Mod mods[] = {
    {L"Keystrokes", true}, {L"CPS", true}, {L"Reloj", true}, {L"Fecha", false},
    {L"Sesion", false}, {L"Cronometro", false}, {L"RAM", false}, {L"CPU", false},
    {L"Bateria", false}, {L"Mira cruz", false}, {L"Mira punto", false}, {L"Zoom (C)", false}
};
static const int COUNT = 12;
enum { M_KEYS, M_CPS, M_CLOCK, M_DATE, M_SESSION, M_WATCH, M_RAM, M_CPU, M_BATTERY, M_CROSS, M_DOT, M_ZOOM };
static ULONGLONG g_watchStart = 0, g_watchSaved = 0;
static int g_cpu = 0;

static HINSTANCE g_inst;
static bool g_menu = false;
static std::deque<ULONGLONG> g_left, g_right;
static ULONGLONG g_start;

static std::wstring ConfigPath() {
    const wchar_t* base = _wgetenv(L"APPDATA");
    if (!base) return L"";
    std::wstring dir = std::wstring(base) + L"\\nxx";
    CreateDirectoryW(dir.c_str(), nullptr);
    return dir + L"\\config2.txt";
}

static void Load() {
    FILE* f = _wfopen(ConfigPath().c_str(), L"r");
    if (!f) return;
    for (int i = 0; i < COUNT; ++i) {
        int v;
        if (fwscanf(f, L"%d", &v) == 1) mods[i].on = v != 0;
    }
    fclose(f);
}

static void Save() {
    FILE* f = _wfopen(ConfigPath().c_str(), L"w");
    if (!f) return;
    for (int i = 0; i < COUNT; ++i) fwprintf(f, L"%d\n", mods[i].on ? 1 : 0);
    fclose(f);
}

static bool Down(int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; }

static void Box(HDC dc, int x, int y, int w, int h, COLORREF c) {
    RECT r{x, y, x + w, y + h};
    HBRUSH b = CreateSolidBrush(c);
    FillRect(dc, &r, b);
    DeleteObject(b);
}

static void Text(HDC dc, int x, int y, int w, int h, const wchar_t* s) {
    RECT r{x, y, x + w, y + h};
    DrawTextW(dc, s, -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}

static void KeyBox(HDC dc, int x, int y, int w, const wchar_t* s, int vk) {
    bool d = Down(vk);
    Box(dc, x, y, w, 26, d ? ACCENT : PANEL);
    Text(dc, x, y, w, 26, s);
}

static void Line(HDC dc, int& y, const wchar_t* s) {
    Box(dc, 8, y, 108, 20, PANEL);
    Text(dc, 8, y, 108, 20, s);
    y += 22;
}

static void UpdateCpu() {
    static ULONGLONG lastIdle = 0, lastTotal = 0, lastTime = 0;
    ULONGLONG now = GetTickCount64();
    if (now - lastTime < 1000) return;
    lastTime = now;
    FILETIME i, k, u;
    if (!GetSystemTimes(&i, &k, &u)) return;
    auto n = [](FILETIME f) { return ((ULONGLONG)f.dwHighDateTime << 32) | f.dwLowDateTime; };
    ULONGLONG idle = n(i), total = n(k) + n(u);
    if (lastTotal && total > lastTotal)
        g_cpu = (int)(100 - (idle - lastIdle) * 100 / (total - lastTotal));
    lastIdle = idle;
    lastTotal = total;
}

static void Draw(HDC dc, int W, int H) {
    wchar_t buf[64];
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, WHITE);
    int y = 8;
    SYSTEMTIME t;
    GetLocalTime(&t);

    if (mods[M_CPS].on) {
        swprintf(buf, 64, L"CPS %d | %d", (int)g_left.size(), (int)g_right.size());
        Line(dc, y, buf);
    }
    if (mods[M_CLOCK].on) { swprintf(buf, 64, L"%02d:%02d", t.wHour, t.wMinute); Line(dc, y, buf); }
    if (mods[M_DATE].on) {
        swprintf(buf, 64, L"%02d/%02d/%04d", t.wDay, t.wMonth, t.wYear);
        Line(dc, y, buf);
    }
    if (mods[M_SESSION].on) {
        int s = (int)((GetTickCount64() - g_start) / 1000);
        swprintf(buf, 64, L"Sesion %02d:%02d:%02d", s / 3600, s / 60 % 60, s % 60);
        Line(dc, y, buf);
    }
    if (mods[M_WATCH].on) {
        ULONGLONG ms = g_watchSaved + (g_watchStart ? GetTickCount64() - g_watchStart : 0);
        swprintf(buf, 64, L"F6  %02d:%02d.%d", (int)(ms / 60000), (int)(ms / 1000 % 60),
            (int)(ms / 100 % 10));
        Line(dc, y, buf);
    }
    if (mods[M_RAM].on) {
        MEMORYSTATUSEX m{};
        m.dwLength = sizeof(m);
        GlobalMemoryStatusEx(&m);
        swprintf(buf, 64, L"RAM %d%%", (int)m.dwMemoryLoad);
        Line(dc, y, buf);
    }
    if (mods[M_CPU].on) { swprintf(buf, 64, L"CPU %d%%", g_cpu); Line(dc, y, buf); }
    if (mods[M_BATTERY].on) {
        SYSTEM_POWER_STATUS p{};
        if (GetSystemPowerStatus(&p) && p.BatteryLifePercent <= 100) {
            swprintf(buf, 64, L"Bateria %d%%", p.BatteryLifePercent);
            Line(dc, y, buf);
        }
    }
    if (mods[M_KEYS].on) {
        y += 4;
        KeyBox(dc, 49, y, 26, L"W", 'W');
        KeyBox(dc, 21, y + 28, 26, L"A", 'A');
        KeyBox(dc, 49, y + 28, 26, L"S", 'S');
        KeyBox(dc, 77, y + 28, 26, L"D", 'D');
        KeyBox(dc, 21, y + 56, 40, L"LMB", VK_LBUTTON);
        KeyBox(dc, 63, y + 56, 40, L"RMB", VK_RBUTTON);
        KeyBox(dc, 21, y + 84, 82, L"ESPACIO", VK_SPACE);
    }
    if (mods[M_CROSS].on) {
        Box(dc, W / 2 - 7, H / 2 - 1, 14, 2, WHITE);
        Box(dc, W / 2 - 1, H / 2 - 7, 2, 14, WHITE);
    }
    if (mods[M_DOT].on) Box(dc, W / 2 - 2, H / 2 - 2, 4, 4, WHITE);

    if (g_menu) {
        int x = W / 2 - 160, top = H / 2 - 114;
        Box(dc, x, top, 320, 222, PANEL);
        Box(dc, x, top, 320, 1, ACCENT);
        Text(dc, x, top + 4, 320, 28, L"nxx");
        for (int i = 0; i < COUNT; ++i) {
            int mx = x + 8 + (i % 2) * 156, my = top + 36 + (i / 2) * 30;
            Box(dc, mx, my, 148, 26, OFFBG);
            if (mods[i].on) Box(dc, mx, my, 3, 26, WHITE);
            SetTextColor(dc, mods[i].on ? WHITE : DIM);
            Text(dc, mx, my, 148, 26, mods[i].name);
        }
    }
}

static LRESULT CALLBACK Proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
    if (m == WM_ERASEBKGND) return 1;
    if (m == WM_LBUTTONDOWN && g_menu) {
        RECT r; GetClientRect(h, &r);
        int x = GET_X_LPARAM(l) - (r.right / 2 - 160) - 8;
        int y = GET_Y_LPARAM(l) - (r.bottom / 2 - 114) - 36;
        if (x >= 0 && x < 304 && x % 156 < 148 && y >= 0 && y % 30 < 26) {
            int i = (y / 30) * 2 + x / 156;
            if (i < COUNT) { mods[i].on = !mods[i].on; Save(); }
        }
        return 0;
    }
    if (m == WM_PAINT) {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        RECT r; GetClientRect(h, &r);
        HDC mem = CreateCompatibleDC(dc);
        HBITMAP bmp = CreateCompatibleBitmap(dc, r.right, r.bottom);
        HGDIOBJ oldBmp = SelectObject(mem, bmp);
        HFONT font = CreateFontW(14, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0,
            NONANTIALIASED_QUALITY, 0, L"Segoe UI");
        HGDIOBJ oldFont = SelectObject(mem, font);
        Box(mem, 0, 0, r.right, r.bottom, KEY);
        Draw(mem, r.right, r.bottom);
        BitBlt(dc, 0, 0, r.right, r.bottom, mem, 0, 0, SRCCOPY);
        SelectObject(mem, oldFont); DeleteObject(font);
        SelectObject(mem, oldBmp); DeleteObject(bmp);
        DeleteDC(mem);
        EndPaint(h, &ps);
        return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

struct Find { HWND best; long area; };

static BOOL CALLBACK EnumProc(HWND h, LPARAM p) {
    DWORD pid = 0;
    GetWindowThreadProcessId(h, &pid);
    if (pid != GetCurrentProcessId() || !IsWindowVisible(h)) return TRUE;
    wchar_t cls[32];
    GetClassNameW(h, cls, 32);
    if (!wcscmp(cls, L"nxxOverlay")) return TRUE;
    RECT r; GetClientRect(h, &r);
    Find* f = (Find*)p;
    long area = r.right * r.bottom;
    if (area > f->area) { f->best = h; f->area = area; }
    return TRUE;
}

static DWORD WINAPI Run(LPVOID) {
    SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    g_start = GetTickCount64();
    Load();

    WNDCLASSW wc{};
    wc.lpfnWndProc = Proc;
    wc.hInstance = g_inst;
    wc.lpszClassName = L"nxxOverlay";
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    RegisterClassW(&wc);
    HWND o = CreateWindowExW(
        WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT,
        wc.lpszClassName, L"nxx", WS_POPUP, 0, 0, 100, 100, nullptr, nullptr, g_inst, nullptr);
    if (!o) return 0;
    SetLayeredWindowAttributes(o, KEY, 225, LWA_COLORKEY | LWA_ALPHA);

    bool magOk = MagInitialize() != FALSE, zoomed = false;
    bool wasF6 = false;
    bool wasL = false, wasR = false, wasShift = false;
    ULONGLONG lastDraw = 0;
    std::wstring lastState;
    RECT lastRect{};
    MSG msg;
    for (;;) {
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        ULONGLONG now = GetTickCount64();
        DWORD pid = 0;
        GetWindowThreadProcessId(GetForegroundWindow(), &pid);
        bool focused = pid == GetCurrentProcessId();

        bool l = Down(VK_LBUTTON), r = Down(VK_RBUTTON), s = Down(VK_RSHIFT);
        if (focused && l && !wasL) g_left.push_back(now);
        if (focused && r && !wasR) g_right.push_back(now);
        while (!g_left.empty() && now - g_left.front() > 1000) g_left.pop_front();
        while (!g_right.empty() && now - g_right.front() > 1000) g_right.pop_front();
        if (focused && s && !wasShift) {
            g_menu = !g_menu;
            LONG_PTR ex = GetWindowLongPtrW(o, GWL_EXSTYLE);
            ex = g_menu ? (ex & ~WS_EX_TRANSPARENT) : (ex | WS_EX_TRANSPARENT);
            SetWindowLongPtrW(o, GWL_EXSTYLE, ex);
            if (g_menu) ClipCursor(nullptr);
        }
        wasL = l; wasR = r; wasShift = s;

        bool f6 = Down(VK_F6);
        if (focused && mods[M_WATCH].on && f6 && !wasF6) {
            if (g_watchStart) { g_watchSaved += now - g_watchStart; g_watchStart = 0; }
            else g_watchStart = now;
        }
        wasF6 = f6;
        if (focused && mods[M_WATCH].on && Down(VK_F7)) { g_watchStart = 0; g_watchSaved = 0; }
        UpdateCpu();

        bool zoom = focused && !g_menu && mods[M_ZOOM].on && Down('C');
        if (magOk && zoom != zoomed) {
            float level = zoom ? 3.0f : 1.0f;
            POINT c{0, 0};
            RECT area;
            HWND game = GetForegroundWindow();
            if (zoom && GetClientRect(game, &area)) {
                c.x = area.right / 2;
                c.y = area.bottom / 2;
                ClientToScreen(game, &c);
            }
            MagSetFullscreenTransform(level, (int)(c.x - c.x / level), (int)(c.y - c.y / level));
            zoomed = zoom;
        }

        if (now - lastDraw >= 30) {
            lastDraw = now;
            Find f{nullptr, 0};
            EnumWindows(EnumProc, (LPARAM)&f);
            if (focused && f.best && !IsIconic(f.best)) {
                RECT rc; GetClientRect(f.best, &rc);
                POINT p{0, 0};
                ClientToScreen(f.best, &p);
                RECT place{p.x, p.y, p.x + rc.right, p.y + rc.bottom};
                bool moved = !IsWindowVisible(o) || !EqualRect(&place, &lastRect);
                if (moved) {
                    SetWindowPos(o, HWND_TOPMOST, p.x, p.y, rc.right, rc.bottom,
                        SWP_NOACTIVATE | SWP_SHOWWINDOW);
                    lastRect = place;
                }
                // Solo se redibuja si cambia algo de lo que se ve.
                std::wstring state;
                for (int i = 0; i < COUNT; ++i) state += mods[i].on ? L'1' : L'0';
                const int watched[] = {'W', 'A', 'S', 'D', VK_SPACE, VK_LBUTTON, VK_RBUTTON};
                for (int vk : watched)
                    state += Down(vk) ? L'1' : L'0';
                state += std::to_wstring(g_menu) + L"," + std::to_wstring(g_left.size()) + L"," +
                    std::to_wstring(g_right.size()) + L"," + std::to_wstring(g_cpu) + L"," +
                    std::to_wstring(now / 1000);
                if (mods[M_WATCH].on && g_watchStart) state += std::to_wstring(now / 100);
                if (moved || state != lastState) {
                    lastState = state;
                    InvalidateRect(o, nullptr, FALSE);
                }
            } else {
                ShowWindow(o, SW_HIDE);
            }
        }
        Sleep(5);
    }
}

BOOL WINAPI DllMain(HINSTANCE inst, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_inst = inst;
        DisableThreadLibraryCalls(inst);
        HANDLE t = CreateThread(nullptr, 0, Run, nullptr, 0, nullptr);
        if (t) CloseHandle(t);
    }
    return TRUE;
}
