// nxx launcher: abre Minecraft Bedrock e inyecta nxx.dll
#include <windows.h>
#include <tlhelp32.h>
#include <shellapi.h>
#include <string>

static const wchar_t* GAME = L"Minecraft.Windows.exe";
static HWND g_status, g_button;

static void Status(const wchar_t* t) { SetWindowTextW(g_status, t); }

static DWORD FindGame() {
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return 0;
    PROCESSENTRY32W pe{};
    pe.dwSize = sizeof(pe);
    DWORD pid = 0;
    if (Process32FirstW(snap, &pe)) {
        do {
            if (!_wcsicmp(pe.szExeFile, GAME)) { pid = pe.th32ProcessID; break; }
        } while (Process32NextW(snap, &pe));
    }
    CloseHandle(snap);
    return pid;
}

static bool IsLoaded(DWORD pid) {
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, pid);
    if (snap == INVALID_HANDLE_VALUE) return false;
    MODULEENTRY32W me{};
    me.dwSize = sizeof(me);
    bool found = false;
    if (Module32FirstW(snap, &me)) {
        do {
            if (!_wcsicmp(me.szModule, L"nxx.dll")) { found = true; break; }
        } while (Module32NextW(snap, &me));
    }
    CloseHandle(snap);
    return found;
}

static bool Inject(DWORD pid, const std::wstring& dll) {
    HANDLE proc = OpenProcess(PROCESS_CREATE_THREAD | PROCESS_QUERY_INFORMATION |
        PROCESS_VM_OPERATION | PROCESS_VM_WRITE | PROCESS_VM_READ, FALSE, pid);
    if (!proc) return false;
    bool ok = false;
    SIZE_T size = (dll.size() + 1) * sizeof(wchar_t);
    void* mem = VirtualAllocEx(proc, nullptr, size, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (mem && WriteProcessMemory(proc, mem, dll.c_str(), size, nullptr)) {
        auto load = reinterpret_cast<LPTHREAD_START_ROUTINE>(
            GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "LoadLibraryW"));
        HANDLE th = CreateRemoteThread(proc, nullptr, 0, load, mem, 0, nullptr);
        if (th) {
            if (WaitForSingleObject(th, 10000) == WAIT_OBJECT_0) {
                DWORD code = 0;
                GetExitCodeThread(th, &code);
                ok = code != 0;
                VirtualFreeEx(proc, mem, 0, MEM_RELEASE);
            }
            CloseHandle(th);
        }
    }
    CloseHandle(proc);
    return ok;
}

struct Search { DWORD pid; bool found; };

static BOOL CALLBACK FindWindowProc(HWND h, LPARAM p) {
    Search* q = (Search*)p;
    DWORD pid = 0;
    GetWindowThreadProcessId(h, &pid);
    if (pid == q->pid && IsWindowVisible(h)) { q->found = true; return FALSE; }
    return TRUE;
}

static bool WaitForGameWindow(DWORD pid) {
    for (int i = 0; i < 120; ++i) {
        Search q{pid, false};
        EnumWindows(FindWindowProc, (LPARAM)&q);
        if (q.found) { Sleep(3000); return true; }
        Sleep(500);
    }
    return false;
}

static DWORD WINAPI Play(LPVOID) {
    wchar_t path[MAX_PATH];
    GetModuleFileNameW(nullptr, path, MAX_PATH);
    std::wstring dll(path);
    dll = dll.substr(0, dll.find_last_of(L'\\') + 1) + L"nxx.dll";

    if (GetFileAttributesW(dll.c_str()) == INVALID_FILE_ATTRIBUTES) {
        Status(L"Falta nxx.dll junto al launcher");
    } else {
        DWORD pid = FindGame();
        if (!pid) {
            Status(L"Abriendo Minecraft...");
            ShellExecuteW(nullptr, L"open", L"minecraft://", nullptr, nullptr, SW_SHOWNORMAL);
            for (int i = 0; i < 120 && !(pid = FindGame()); ++i) Sleep(500);
                    }
        if (!pid) Status(L"No se encontro Minecraft");
        else if (!(Status(L"Esperando a que cargue..."), WaitForGameWindow(pid)))
            Status(L"Minecraft no mostro su ventana");
        else if (IsLoaded(pid)) Status(L"nxx ya esta activo");
        else if (Inject(pid, dll)) {
            Status(L"Listo. Shift derecho = menu");
            Sleep(2000);
            PostMessageW(GetParent(g_button), WM_CLOSE, 0, 0);
        }
        else Status(L"Fallo la inyeccion (prueba como admin)");
    }
    EnableWindow(g_button, TRUE);
    return 0;
}

static LRESULT CALLBACK Proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_COMMAND && LOWORD(w) == 1) {
        EnableWindow(g_button, FALSE);
        HANDLE t = CreateThread(nullptr, 0, Play, nullptr, 0, nullptr);
        if (t) CloseHandle(t);
        return 0;
    }
    if (m == WM_DRAWITEM) {
        DRAWITEMSTRUCT* d = (DRAWITEMSTRUCT*)l;
        bool busy = (d->itemState & (ODS_DISABLED | ODS_SELECTED)) != 0;
        HBRUSH b = CreateSolidBrush(busy ? RGB(32, 32, 34) : RGB(72, 72, 78));
        FillRect(d->hDC, &d->rcItem, b);
        DeleteObject(b);
        SetBkMode(d->hDC, TRANSPARENT);
        SetTextColor(d->hDC, RGB(232, 232, 234));
        DrawTextW(d->hDC, L"JUGAR", -1, &d->rcItem, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        return TRUE;
    }
    if (m == WM_CTLCOLORSTATIC) {
        static HBRUSH bg = CreateSolidBrush(RGB(14, 14, 15));
        SetTextColor((HDC)w, RGB(232, 232, 234));
        SetBkColor((HDC)w, RGB(14, 14, 15));
        return (LRESULT)bg;
    }
    if (m == WM_DESTROY) { PostQuitMessage(0); return 0; }
    return DefWindowProcW(h, m, w, l);
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int show) {
    WNDCLASSW wc{};
    wc.lpfnWndProc = Proc;
    wc.hInstance = inst;
    wc.lpszClassName = L"nxxLauncher";
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hbrBackground = CreateSolidBrush(RGB(14, 14, 15));
    RegisterClassW(&wc);

    HWND win = CreateWindowW(wc.lpszClassName, L"nxx client",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
        CW_USEDEFAULT, CW_USEDEFAULT, 360, 230, nullptr, nullptr, inst, nullptr);
    HWND title = CreateWindowW(L"STATIC", L"n x x", WS_CHILD | WS_VISIBLE | SS_CENTER,
        20, 18, 304, 40, win, nullptr, inst, nullptr);
    HFONT big = CreateFontW(34, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0,
        CLEARTYPE_QUALITY, 0, L"Segoe UI");
    SendMessageW(title, WM_SETFONT, (WPARAM)big, TRUE);
    g_button = CreateWindowW(L"BUTTON", L"JUGAR", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
        90, 75, 165, 48, win, (HMENU)1, inst, nullptr);
    g_status = CreateWindowW(L"STATIC", L"Listo para iniciar", WS_CHILD | WS_VISIBLE | SS_CENTER,
        20, 145, 304, 24, win, nullptr, inst, nullptr);
    ShowWindow(win, show);

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return 0;
}
