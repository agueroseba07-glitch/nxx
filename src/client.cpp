// nxx.dll: menu y HUD en una ventana transparente propia.
// No lee ni modifica la memoria del juego.
#include <windows.h>
#include <windowsx.h>
#include <deque>
#include <string>
#include <cstdio>
#include <cstdlib>

static const COLORREF KEY = RGB(1, 0, 1);       // color transparente
static const COLORREF PANEL = RGB(18, 18, 24);
static const COLORREF ACCENT = RGB(140, 90, 255);

struct Mod { const wchar_t* name; bool on; };
static Mod mods[] = {
    {L"Keystrokes", true}, {L"CPS", true}, {L"Reloj", true},
    {L"Tiempo de sesion", false}, {L"Mira", false}
};
static const int COUNT = 5;

static HINSTANCE g_inst;
static bool g_menu = false;
static std::deque<ULONGLONG> g_left, g_right;
static ULONGLONG g_start;

static std::wstring ConfigPath() {
    const wchar_t* base = _wgetenv(L"APPDATA");
    if (!base) return L"";
    std::wstring dir = std::wstring(base) + L"\\nxx";
    CreateDirectoryW(dir.c_str(), nullptr);
    return dir + L"\\config.txt";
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
    Box(dc, x, y, w, 38, Down(vk) ? ACCENT : PANEL);
    Text(dc, x, y, w, 38, s);
}

static void Draw(HDC dc, int W, int H) {
    wchar_t buf[64];
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(240, 240, 250));
    int y = 12;

    if (mods[1].on) {
        swprintf(buf, 64, L"CPS  %d | %d", (int)g_left.size(), (int)g_right.size());
        Box(dc, 12, y, 128, 30, PANEL); Text(dc, 12, y, 128, 30, buf); y += 36;
    }
    if (mods[2].on) {
        SYSTEMTIME t; GetLocalTime(&t);
        swprintf(buf, 64, L"%02d:%02d", t.wHour, t.wMinute);
        Box(dc, 12, y, 128, 30, PANEL); Text(dc, 12, y, 128, 30, buf); y += 36;
    }
    if (mods[3].on) {
        int s = (int)((GetTickCount64() - g_start) / 1000);
        swprintf(buf, 64, L"Sesion %02d:%02d:%02d", s / 3600, s / 60 % 60, s % 60);
        Box(dc, 12, y, 128, 30, PANEL); Text(dc, 12, y, 128, 30, buf); y += 36;
    }
    if (mods[0].on) {
        y += 8;
        KeyBox(dc, 56, y, 38, L"W", 'W');
        KeyBox(dc, 12, y + 42, 38, L"A", 'A');
        KeyBox(dc, 56, y + 42, 38, L"S", 'S');
        KeyBox(dc, 100, y + 42, 38, L"D", 'D');
        KeyBox(dc, 12, y + 84, 61, L"LMB", VK_LBUTTON);
        KeyBox(dc, 77, y + 84, 61, L"RMB", VK_RBUTTON);
        KeyBox(dc, 12, y + 126, 126, L"ESPACIO", VK_SPACE);
    }
    if (mods[4].on) {
        Box(dc, W / 2 - 8, H / 2 - 1, 16, 2, ACCENT);
        Box(dc, W / 2 - 1, H / 2 - 8, 2, 16, ACCENT);
    }
    if (g_menu) {
        int x = W / 2 - 150, top = H / 2 - 140;
        Box(dc, x, top, 300, 280, PANEL);
        Box(dc, x, top, 300, 4, ACCENT);
        Text(dc, x, top + 10, 300, 36, L"nxx client");
        for (int i = 0; i < COUNT; ++i) {
            int my = top + 56 + i * 42;
            Box(dc, x + 16, my, 268, 36, mods[i].on ? ACCENT : RGB(45, 45, 56));
            swprintf(buf, 64, L"%ls   %ls", mods[i].name, mods[i].on ? L"ON" : L"OFF");
            Text(dc, x + 16, my, 268, 36, buf);
        }
    }
}

static LRESULT CALLBACK Proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
    if (m == WM_ERASEBKGND) return 1;
    if (m == WM_LBUTTONDOWN && g_menu) {
        RECT r; GetClientRect(h, &r);
        int x = GET_X_LPARAM(l) - (r.right / 2 - 150);
        int y = GET_Y_LPARAM(l) - (r.bottom / 2 - 140) - 56;
        if (x >= 16 && x < 284 && y >= 0 && y / 42 < COUNT && y % 42 < 36) {
            mods[y / 42].on = !mods[y / 42].on;
            Save();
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
        HFONT font = CreateFontW(17, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0,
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

    bool wasL = false, wasR = false, wasShift = false;
    ULONGLONG lastDraw = 0;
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

        if (now - lastDraw >= 30) {
            lastDraw = now;
            Find f{nullptr, 0};
            EnumWindows(EnumProc, (LPARAM)&f);
            if (focused && f.best && !IsIconic(f.best)) {
                RECT rc; GetClientRect(f.best, &rc);
                POINT p{0, 0};
                ClientToScreen(f.best, &p);
                SetWindowPos(o, HWND_TOPMOST, p.x, p.y, rc.right, rc.bottom,
                    SWP_NOACTIVATE | SWP_SHOWWINDOW);
                InvalidateRect(o, nullptr, FALSE);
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
