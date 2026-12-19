// Separato dal resto: <windows.h> qui non si mescola con JUCE
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <dwmapi.h>
#pragma comment (lib, "dwmapi.lib")

void bqSetDarkTitleBar (void* handle)
{
    auto hwnd = (HWND) handle;
    if (hwnd == nullptr) return;
    const BOOL dark = TRUE;
    // 20 = DWMWA_USE_IMMERSIVE_DARK_MODE (Windows 10 2004+ / 11); su Windows 10 1809-1909 lo stesso attributo era il 19
    if (FAILED (DwmSetWindowAttribute (hwnd, 20, &dark, sizeof (dark))))
        DwmSetWindowAttribute (hwnd, 19, &dark, sizeof (dark));
    // Windows 11: colori esatti (sulle versioni vecchie queste due chiamate falliscono e resta il tema scuro)
    const COLORREF caption = RGB (0, 0, 0), text = RGB (255, 255, 255), border = RGB (40, 40, 40);
    DwmSetWindowAttribute (hwnd, 35 /* DWMWA_CAPTION_COLOR */, &caption, sizeof (caption));
    DwmSetWindowAttribute (hwnd, 36 /* DWMWA_TEXT_COLOR */, &text, sizeof (text));
    DwmSetWindowAttribute (hwnd, 34 /* DWMWA_BORDER_COLOR */, &border, sizeof (border));
}
