// Funzioni di Windows tenute fuori da JUCE (windows.h qui non si mescola con il resto)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <psapi.h>
#pragma comment (lib, "psapi.lib")
#include <pdh.h>
#include <pdhmsg.h>
#include <intrin.h>
#include <dwmapi.h>
#include <wtsapi32.h>
#include <string>
#include <vector>
#pragma comment (lib, "pdh.lib")
#pragma comment (lib, "dwmapi.lib")
#pragma comment (lib, "wtsapi32.lib")

/** Memoria privata del processo in MB (per gli autotest). */
double bqProcessMemoryMB()
{
    PROCESS_MEMORY_COUNTERS_EX pmc {};
    if (GetProcessMemoryInfo (GetCurrentProcess(), (PROCESS_MEMORY_COUNTERS*) &pmc, sizeof (pmc)))
        return (double) pmc.PrivateUsage / (1024.0 * 1024.0);
    return 0.0;
}

/** Vero se in Windows gli effetti di animazione sono disattivati. Si rilegge al massimo ogni 2 secondi. */
bool bqReduceMotion()
{
    static ULONGLONG lastRead = 0;
    static bool reduce = false;
    const auto now = GetTickCount64();
    if (lastRead == 0 || now - lastRead > 2000)
    {
        lastRead = now;
        BOOL animations = TRUE;
        reduce = SystemParametersInfoW (SPI_GETCLIENTAREAANIMATION, 0, &animations, 0) && ! animations;
    }
    return reduce;
}

/** false se in Windows e' spento "Mostra animazioni" (Accessibilita' > Effetti visivi). */
bool bqAnimationsEnabled()
{
    return ! bqReduceMotion();
}

//==============================================================================
// Quanto si vede una finestra (WindowActivity.h)
enum class BqSeen { hidden, background, active };
void* bqTestActiveWindow = nullptr;
bool  bqTestActivity = false;

static void (*desktopEvent) (int) = nullptr;
static HWINEVENTHOOK desktopHooks[4] {};
static HWND desktopListener = nullptr;
static HPOWERNOTIFY displayNotify = nullptr;
static bool sessionLocked = false, displayOff = false;

static bool isCloaked (HWND h)   // altro desktop virtuale, app sospese
{
    DWORD c = 0;
    return SUCCEEDED (DwmGetWindowAttribute (h, DWMWA_CLOAKED, &c, sizeof (c))) && c != 0;
}

struct CoverSearch { HWND target; HRGN left, one; bool covered; };

static BOOL CALLBACK coverStep (HWND h, LPARAM lp)
{
    auto& s = *(CoverSearch*) lp;
    if (h == s.target) return FALSE;   // si va da davanti a dietro: piu' in la' non copre nessuno
    if (! IsWindowVisible (h) || IsIconic (h)) return TRUE;
    // nel dubbio non copre: trasparenti, a strati, disegnate da DirectComposition, con una sagoma, invisibili per DWM
    if ((GetWindowLongPtrW (h, GWL_EXSTYLE) & (WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOREDIRECTIONBITMAP)) != 0) return TRUE;
    RECT box {}, r {};
    if (GetWindowRgnBox (h, &box) != ERROR || isCloaked (h)) return TRUE;
    if (FAILED (DwmGetWindowAttribute (h, DWMWA_EXTENDED_FRAME_BOUNDS, &r, sizeof (r))) || r.right - r.left < 40 || r.bottom - r.top < 40) return TRUE;
    // angoli tondi di Windows 11: gli otto pixel d'angolo restano scoperti
    const int c = IsZoomed (h) ? 0 : 10;
    SetRectRgn (s.one, r.left + c, r.top, r.right - c, r.bottom);
    CombineRgn (s.left, s.left, s.one, RGN_DIFF);
    SetRectRgn (s.one, r.left, r.top + c, r.right, r.bottom - c);
    s.covered = CombineRgn (s.left, s.left, s.one, RGN_DIFF) == NULLREGION;
    return ! s.covered;
}

static bool isCovered (HWND h)
{
    RECT r {};
    if (! GetWindowRect (h, &r)) return false;
    // la parte fuori da tutti gli schermi non la vede nessuno
    static HRGN screens = CreateRectRgn (0, 0, 0, 0), left = CreateRectRgn (0, 0, 0, 0), one = CreateRectRgn (0, 0, 0, 0);
    SetRectRgn (screens, 0, 0, 0, 0);
    EnumDisplayMonitors (nullptr, nullptr, [] (HMONITOR, HDC, LPRECT m, LPARAM) -> BOOL
    {
        SetRectRgn (one, m->left, m->top, m->right, m->bottom);
        CombineRgn (screens, screens, one, RGN_OR);
        return TRUE;
    }, 0);
    SetRectRgn (left, r.left, r.top, r.right, r.bottom);
    if (CombineRgn (left, left, screens, RGN_AND) == NULLREGION) return true;
    CoverSearch s { h, left, one, false };
    EnumWindows (coverStep, (LPARAM) &s);
    return s.covered;
}

BqSeen bqWindowSeen (void* handle, bool dragging, bool& covered)
{
    const auto h = (HWND) handle;
    covered = false;
    if (bqTestActivity && bqTestActiveWindow == (void*) -1) return BqSeen::active;   // prove dei comandi e foto: valgono anche a schermo spento
    if (! IsWindowVisible (h) || IsIconic (h) || sessionLocked || displayOff || isCloaked (h)) return BqSeen::hidden;
    if (bqTestActivity) { if (h == bqTestActiveWindow) return BqSeen::active; }
    else
    {
        const auto front = GetForegroundWindow();
        if (front == h || (front != nullptr && GetAncestor (front, GA_ROOTOWNER) == h)) return BqSeen::active;
        POINT p {};
        if (GetCursorPos (&p))
            if (const auto under = WindowFromPoint (p); under != nullptr && GetAncestor (under, GA_ROOT) == h) return BqSeen::active;
    }
    if (dragging) return BqSeen::background;   // qualcuno sta spostando una finestra: puo' scoprirci da un momento all'altro
    covered = isCovered (h);
    return covered ? BqSeen::hidden : BqSeen::background;
}

static LRESULT CALLBACK desktopProc (HWND h, UINT m, WPARAM w, LPARAM l)
{
    bool changed = false;
    if (m == WM_WTSSESSION_CHANGE)
    {
        if (w == WTS_SESSION_LOCK || w == WTS_CONSOLE_DISCONNECT || w == WTS_REMOTE_DISCONNECT)    { sessionLocked = true;  changed = true; }
        if (w == WTS_SESSION_UNLOCK || w == WTS_CONSOLE_CONNECT || w == WTS_REMOTE_CONNECT)        { sessionLocked = false; changed = true; }
    }
    if (m == WM_POWERBROADCAST && w == PBT_POWERSETTINGCHANGE && l != 0)
    {
        const auto& s = *(const POWERBROADCAST_SETTING*) l;
        if (s.PowerSetting == GUID_CONSOLE_DISPLAY_STATE && s.DataLength >= sizeof (DWORD)) { displayOff = *(const DWORD*) s.Data == 0; changed = true; }
    }
    if (changed && desktopEvent != nullptr) desktopEvent (0);
    return DefWindowProcW (h, m, w, l);
}

static void CALLBACK desktopHook (HWINEVENTHOOK, DWORD event, HWND, LONG object, LONG child, DWORD, DWORD)
{
    if (desktopEvent == nullptr || object != OBJID_WINDOW || child != CHILDID_SELF) return;
    desktopEvent (event == EVENT_SYSTEM_MOVESIZESTART ? 1 : event == EVENT_SYSTEM_MOVESIZEEND ? 2 : 0);
}

void bqWatchDesktop (void (*onEvent) (int))
{
    desktopEvent = onEvent;
    const DWORD ranges[4][2] = { { EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND }, { EVENT_SYSTEM_MOVESIZESTART, EVENT_SYSTEM_MOVESIZEEND },
                                 { EVENT_SYSTEM_MINIMIZESTART, EVENT_SYSTEM_MINIMIZEEND }, { EVENT_OBJECT_CLOAKED, EVENT_OBJECT_UNCLOAKED } };
    for (int i = 0; i < 4; ++i) desktopHooks[i] = SetWinEventHook (ranges[i][0], ranges[i][1], nullptr, desktopHook, 0, 0, WINEVENT_OUTOFCONTEXT);
    WNDCLASSW wc {};
    wc.lpfnWndProc = desktopProc;
    wc.hInstance = GetModuleHandleW (nullptr);
    wc.lpszClassName = L"BackqualizerDesktopWatch";
    RegisterClassW (&wc);
    desktopListener = CreateWindowExW (0, wc.lpszClassName, L"", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, wc.hInstance, nullptr);   // mai mostrata
    if (desktopListener == nullptr) return;
    WTSRegisterSessionNotification (desktopListener, NOTIFY_FOR_THIS_SESSION);
    displayNotify = RegisterPowerSettingNotification (desktopListener, &GUID_CONSOLE_DISPLAY_STATE, DEVICE_NOTIFY_WINDOW_HANDLE);
}

void bqUnwatchDesktop()
{
    desktopEvent = nullptr;
    for (auto& k : desktopHooks) if (k != nullptr) { UnhookWinEvent (k); k = nullptr; }
    if (displayNotify != nullptr) { UnregisterPowerSettingNotification (displayNotify); displayNotify = nullptr; }
    if (desktopListener != nullptr) { WTSUnRegisterSessionNotification (desktopListener); DestroyWindow (desktopListener); desktopListener = nullptr; }
}

/** Finestra di servizio (icona nella tray) fuori da ogni schermo: JUCE smette di svegliare il programma a ogni quadro del monitor per lei. */
void bqParkWindow (void* h)
{
    SetWindowPos ((HWND) h, nullptr, -32000, -32000, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}

//==============================================================================
// Misure e finestre per --test-background (BackgroundTest.h)
struct BqUsage { double process = 0.0, thread = 0.0, gpu = 0.0; };
static ULONG64 usageProc = 0, usageThread = 0, usageTsc = 0;
static double usageTicks = 1.0;
static PDH_HQUERY gpuQuery = nullptr;
static PDH_HCOUNTER gpuCounter = nullptr;

unsigned long long bqThreadCycles() { ULONG64 c = 0; QueryThreadCycleTime (GetCurrentThread(), &c); return c; }
double bqCyclesToPercent (unsigned long long cycles) { return 100.0 * (double) cycles / usageTicks; }

void bqUsageBegin()
{
    if (gpuQuery == nullptr && PdhOpenQueryW (nullptr, 0, &gpuQuery) == ERROR_SUCCESS)
        PdhAddEnglishCounterW (gpuQuery, (L"\\GPU Engine(pid_" + std::to_wstring (GetCurrentProcessId()) + L"_*engtype_3D)\\Utilization Percentage").c_str(), 0, &gpuCounter);
    PdhCollectQueryData (gpuQuery);
    usageThread = bqThreadCycles();
    QueryProcessCycleTime (GetCurrentProcess(), &usageProc);
    usageTsc = __rdtsc();
}

BqUsage bqUsageEnd()
{
    BqUsage u;
    ULONG64 p = 0;
    const auto t = bqThreadCycles();
    QueryProcessCycleTime (GetCurrentProcess(), &p);
    usageTicks = (double) (__rdtsc() - usageTsc);
    u.process = bqCyclesToPercent (p - usageProc);
    u.thread = bqCyclesToPercent (t - usageThread);
    PdhCollectQueryData (gpuQuery);
    DWORD size = 0, count = 0;
    if (PdhGetFormattedCounterArrayW (gpuCounter, PDH_FMT_DOUBLE | PDH_FMT_NOCAP100, &size, &count, nullptr) == (PDH_STATUS) PDH_MORE_DATA)
    {
        std::vector<char> buf (size);
        auto* items = (PDH_FMT_COUNTERVALUE_ITEM_W*) buf.data();
        if (PdhGetFormattedCounterArrayW (gpuCounter, PDH_FMT_DOUBLE | PDH_FMT_NOCAP100, &size, &count, items) == ERROR_SUCCESS)
            for (DWORD i = 0; i < count; ++i) if (items[i].FmtValue.CStatus == ERROR_SUCCESS) u.gpu += items[i].FmtValue.doubleValue;
    }
    return u;
}

void bqTestNoActivate (void* h) { SetWindowLongPtrW ((HWND) h, GWL_EXSTYLE, GetWindowLongPtrW ((HWND) h, GWL_EXSTYLE) | WS_EX_NOACTIVATE); }
void bqTestShow (void* h, int mode)
{
    if (mode == 0) SetWindowPos ((HWND) h, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    else ShowWindow ((HWND) h, mode == 1 ? SW_SHOWMINNOACTIVE : SW_SHOWNOACTIVATE);
}
void* bqTestCover (int x, int y, int w, int h)
{
    return CreateWindowExW (WS_EX_TOPMOST | WS_EX_NOACTIVATE, L"STATIC", L"", WS_POPUP | WS_VISIBLE, x, y, w, h, nullptr, nullptr, GetModuleHandleW (nullptr), nullptr);
}
void bqTestUncover (void* h) { DestroyWindow ((HWND) h); }
void bqTestPhysicalBounds (void* h, int& x, int& y, int& w, int& hh)
{
    RECT r {};
    GetWindowRect ((HWND) h, &r);
    x = r.left; y = r.top; w = r.right - r.left; hh = r.bottom - r.top;
}
unsigned int bqUserIdleMs()
{
    LASTINPUTINFO l { sizeof (l), 0 };
    GetLastInputInfo (&l);
    return GetTickCount() - l.dwTime;
}
