// nxx.dll: menu y HUD en una ventana transparente propia.
// No lee ni modifica la memoria del juego.
#include <windows.h>
#include <windowsx.h>
#include <magnification.h>
#include <deque>
#include <string>
#include <cstdio>
#include <cstdlib>

#ifndef max
#define max(a, b) (((a) > (b)) ? (a) : (b))
#define min(a, b) (((a) < (b)) ? (a) : (b))
#endif

static const COLORREF KEY = RGB(1, 0, 1);       // color transparente
static const COLORREF PANEL = RGB(14, 14, 15);
static const COLORREF CARD = RGB(30, 30, 33);
static const COLORREF ACCENT = RGB(128, 128, 136);
static const COLORREF WHITE = RGB(232, 232, 234);
static const COLORREF DIM = RGB(130, 130, 136);

struct Mod { const wchar_t* name; int tab; bool on; int x, y; };  // x,y: posicion en el HUD
enum { M_KEYS, M_CPS, M_CLOCK, M_DATE, M_SESSION, M_WATCH, M_RAM, M_CPU, M_BATTERY,
       M_CROSS, M_DOT, M_CIRCLE, M_ZOOM, COUNT };
static Mod mods[COUNT] = {
    {L"Keystrokes", 0, true, 8, 100}, {L"CPS", 0, true, 8, 8}, {L"Reloj", 0, true, 8, 32},
    {L"Fecha", 0, false, 8, 56}, {L"Sesion", 0, false, 120, 8}, {L"Cronometro", 0, false, 120, 32},
    {L"RAM", 0, false, 120, 56}, {L"CPU", 0, false, 232, 8}, {L"Bateria", 0, false, 232, 32},
    {L"Cruz", 1, false, 0, 0}, {L"Punto", 1, false, 0, 0}, {L"Circulo", 1, false, 0, 0},
    {L"Zoom (C)", 2, false, 0, 0}
};
static const wchar_t* TABS[3] = {L"HUD", L"Mira", L"Utilidad"};
static int g_tab = 0, g_size = 1, g_zoomLevel = 3, g_drag = -1, g_version = 0;
static POINT g_grab;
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
    return dir + L"\\config3.txt";
}

static void Load() {
    FILE* f = _wfopen(ConfigPath().c_str(), L"r");
    if (!f) return;
    int size, zoom;
    if (fwscanf(f, L"%d %d", &size, &zoom) == 2) {
        if (size >= 0 && size <= 2) g_size = size;
        if (zoom >= 2 && zoom <= 5) g_zoomLevel = zoom;
        for (int i = 0; i < COUNT; ++i) {
            int on, x, y;
            if (fwscanf(f, L"%d %d %d", &on, &x, &y) != 3) break;
            mods[i].on = on != 0;
            mods[i].x = x;
            mods[i].y = y;
        }
    }
    fclose(f);
}

static void Save() {
    FILE* f = _wfopen(ConfigPath().c_str(), L"w");
    if (!f) return;
    fwprintf(f, L"%d %d\n", g_size, g_zoomLevel);
    for (int i = 0; i < COUNT; ++i)
        fwprintf(f, L"%d %d %d\n", mods[i].on ? 1 : 0, mods[i].x, mods[i].y);
    fclose(f);
}

static bool Down(int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; }

// Tamano del HUD: 0 pequeno, 1 normal, 2 grande.
static int Sc(int v) { return v * (g_size == 0 ? 85 : g_size == 2 ? 130 : 100) / 100; }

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
    Box(dc, x, y, Sc(w), Sc(26), Down(vk) ? ACCENT : PANEL);
    Text(dc, x, y, Sc(w), Sc(26), s);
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

static RECT Widget(int i) {
    int w = i == M_KEYS ? Sc(82) : Sc(108);
    int h = i == M_KEYS ? Sc(110) : Sc(22);
    return RECT{mods[i].x, mods[i].y, mods[i].x + w, mods[i].y + h};
}

static bool Label(int i, wchar_t* buf) {
    SYSTEMTIME t;
    GetLocalTime(&t);
    if (i == M_CPS) swprintf(buf, 64, L"CPS %d | %d", (int)g_left.size(), (int)g_right.size());
    else if (i == M_CLOCK) swprintf(buf, 64, L"%02d:%02d", t.wHour, t.wMinute);
    else if (i == M_DATE) swprintf(buf, 64, L"%02d/%02d/%04d", t.wDay, t.wMonth, t.wYear);
    else if (i == M_SESSION) {
        int s = (int)((GetTickCount64() - g_start) / 1000);
        swprintf(buf, 64, L"Sesion %02d:%02d:%02d", s / 3600, s / 60 % 60, s % 60);
    } else if (i == M_WATCH) {
        ULONGLONG ms = g_watchSaved + (g_watchStart ? GetTickCount64() - g_watchStart : 0);
        swprintf(buf, 64, L"F6  %02d:%02d.%d", (int)(ms / 60000), (int)(ms / 1000 % 60),
            (int)(ms / 100 % 10));
    } else if (i == M_RAM) {
        MEMORYSTATUSEX m{};
        m.dwLength = sizeof(m);
        GlobalMemoryStatusEx(&m);
        swprintf(buf, 64, L"RAM %d%%", (int)m.dwMemoryLoad);
    } else if (i == M_CPU) swprintf(buf, 64, L"CPU %d%%", g_cpu);
    else if (i == M_BATTERY) {
        SYSTEM_POWER_STATUS p{};
        if (!GetSystemPowerStatus(&p) || p.BatteryLifePercent > 100) swprintf(buf, 64, L"Sin bateria");
        else swprintf(buf, 64, L"Bateria %d%%", p.BatteryLifePercent);
    } else return false;
    return true;
}

// Menu de 420x270 centrado. Devuelve su esquina.
static POINT MenuOrigin(int W, int H) { return POINT{W / 2 - 210, H / 2 - 135}; }

static void Draw(HDC dc, int W, int H) {
    wchar_t buf[64];
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, WHITE);

    for (int i = 0; i <= M_BATTERY; ++i) {
        if (!mods[i].on) continue;
        RECT r = Widget(i);
        if (g_menu) Box(dc, r.left - 1, r.top - 1, r.right - r.left + 2, r.bottom - r.top + 2, ACCENT);
        if (i == M_KEYS) {
            if (g_menu) Box(dc, r.left, r.top, r.right - r.left, r.bottom - r.top, CARD);
            KeyBox(dc, r.left + Sc(28), r.top, 26, L"W", 'W');
            KeyBox(dc, r.left, r.top + Sc(28), 26, L"A", 'A');
            KeyBox(dc, r.left + Sc(28), r.top + Sc(28), 26, L"S", 'S');
            KeyBox(dc, r.left + Sc(56), r.top + Sc(28), 26, L"D", 'D');
            KeyBox(dc, r.left, r.top + Sc(56), 40, L"LMB", VK_LBUTTON);
            KeyBox(dc, r.left + Sc(42), r.top + Sc(56), 40, L"RMB", VK_RBUTTON);
            KeyBox(dc, r.left, r.top + Sc(84), 82, L"ESPACIO", VK_SPACE);
        } else if (Label(i, buf)) {
            Box(dc, r.left, r.top, r.right - r.left, r.bottom - r.top, PANEL);
            Text(dc, r.left, r.top, r.right - r.left, r.bottom - r.top, buf);
        }
    }
    int cx = W / 2, cy = H / 2;
    if (mods[M_CROSS].on) {
        Box(dc, cx - 7, cy - 1, 14, 2, WHITE);
        Box(dc, cx - 1, cy - 7, 2, 14, WHITE);
    }
    if (mods[M_DOT].on) Box(dc, cx - 2, cy - 2, 4, 4, WHITE);
    if (mods[M_CIRCLE].on) {
        HPEN pen = CreatePen(PS_SOLID, 1, WHITE);
        HGDIOBJ oldPen = SelectObject(dc, pen);
        HGDIOBJ oldBrush = SelectObject(dc, GetStockObject(NULL_BRUSH));
        Ellipse(dc, cx - 9, cy - 9, cx + 9, cy + 9);
        SelectObject(dc, oldBrush);
        SelectObject(dc, oldPen);
        DeleteObject(pen);
    }
    if (!g_menu) return;

    POINT o = MenuOrigin(W, H);
    Box(dc, o.x, o.y, 420, 270, PANEL);
    Box(dc, o.x, o.y, 420, 2, ACCENT);
    Text(dc, o.x, o.y + 6, 100, 26, L"nxx client");
    for (int t = 0; t < 3; ++t) {
        Box(dc, o.x + 120 + t * 98, o.y + 8, 92, 24, g_tab == t ? ACCENT : CARD);
        Text(dc, o.x + 120 + t * 98, o.y + 8, 92, 24, TABS[t]);
    }
    int n = 0;
    for (int i = 0; i < COUNT; ++i) {
        if (mods[i].tab != g_tab) continue;
        int x = o.x + 10 + (n % 3) * 135, y = o.y + 42 + (n / 3) * 58;
        ++n;
        Box(dc, x, y, 130, 52, CARD);
        Box(dc, x, y + 49, 130, 3, mods[i].on ? WHITE : CARD);
        SetTextColor(dc, mods[i].on ? WHITE : DIM);
        Text(dc, x, y + 4, 130, 24, mods[i].name);
        Text(dc, x, y + 26, 130, 20, mods[i].on ? L"Activado" : L"Desactivado");
        SetTextColor(dc, WHITE);
    }
    const wchar_t* sizes[3] = {L"HUD: pequeno", L"HUD: normal", L"HUD: grande"};
    Box(dc, o.x + 10, o.y + 222, 196, 24, CARD);
    Text(dc, o.x + 10, o.y + 222, 196, 24, sizes[g_size]);
    swprintf(buf, 64, L"Zoom: x%d", g_zoomLevel);
    Box(dc, o.x + 214, o.y + 222, 196, 24, CARD);
    Text(dc, o.x + 214, o.y + 222, 196, 24, buf);
    SetTextColor(dc, DIM);
    Text(dc, o.x, o.y + 248, 420, 20, L"Arrastra los elementos del HUD para moverlos");
}

static bool Inside(int px, int py, int x, int y, int w, int h) {
    return px >= x && px < x + w && py >= y && py < y + h;
}

static void Click(HWND h, int px, int py) {
    RECT r;
    GetClientRect(h, &r);
    POINT o = MenuOrigin(r.right, r.bottom);
    if (Inside(px, py, o.x, o.y, 420, 270)) {
        for (int t = 0; t < 3; ++t)
            if (Inside(px, py, o.x + 120 + t * 98, o.y + 8, 92, 24)) g_tab = t;
        int n = 0;
        for (int i = 0; i < COUNT; ++i) {
            if (mods[i].tab != g_tab) continue;
            int x = o.x + 10 + (n % 3) * 135, y = o.y + 42 + (n / 3) * 58;
            ++n;
            if (Inside(px, py, x, y, 130, 52)) mods[i].on = !mods[i].on;
        }
        if (Inside(px, py, o.x + 10, o.y + 222, 196, 24)) g_size = (g_size + 1) % 3;
        if (Inside(px, py, o.x + 214, o.y + 222, 196, 24))
            g_zoomLevel = g_zoomLevel >= 5 ? 2 : g_zoomLevel + 1;
        Save();
    } else {
        for (int i = M_BATTERY; i >= 0; --i) {
            RECT w = Widget(i);
            if (mods[i].on && Inside(px, py, w.left, w.top, w.right - w.left, w.bottom - w.top)) {
                g_drag = i;
                g_grab = POINT{px - w.left, py - w.top};
                SetCapture(h);
                break;
            }
        }
    }
    ++g_version;
}

static LRESULT CALLBACK Proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
    if (m == WM_ERASEBKGND) return 1;
    if (m == WM_LBUTTONDOWN && g_menu) {
        Click(h, GET_X_LPARAM(l), GET_Y_LPARAM(l));
        return 0;
    }
    if (m == WM_MOUSEMOVE && g_drag >= 0) {
        RECT r;
        GetClientRect(h, &r);
        RECT box = Widget(g_drag);
        int x = GET_X_LPARAM(l) - g_grab.x, y = GET_Y_LPARAM(l) - g_grab.y;
        x = max(0, min(x, (int)(r.right - (box.right - box.left))));
        y = max(0, min(y, (int)(r.bottom - (box.bottom - box.top))));
        mods[g_drag].x = x;
        mods[g_drag].y = y;
        ++g_version;
        return 0;
    }
    if (m == WM_LBUTTONUP && g_drag >= 0) {
        g_drag = -1;
        ReleaseCapture();
        Save();
        return 0;
    }
    if (m == WM_PAINT) {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        RECT r; GetClientRect(h, &r);
        HDC mem = CreateCompatibleDC(dc);
        HBITMAP bmp = CreateCompatibleBitmap(dc, r.right, r.bottom);
        HGDIOBJ oldBmp = SelectObject(mem, bmp);
        HFONT font = CreateFontW(Sc(14), 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0,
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
            float level = zoom ? (float)g_zoomLevel : 1.0f;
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
                state += std::to_wstring(g_version) + L":";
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
