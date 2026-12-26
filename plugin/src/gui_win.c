/* SPDX-License-Identifier: MPL-2.0 */
/* The window on Windows (VST3): a child window showing panel.c's picture, handing it the mouse. */
#include "panel.h"
#if CPLUG_WANT_GUI
#include <stdio.h>
#include <stdlib.h>
#include <windows.h>
#include <windowsx.h>

#define TIMER_ID 1

typedef struct {
    Plugin *plugin;
    Panel *panel;
    HWND hwnd;
    char cls[64];
    float scale;
    int dragging;
} Gui;

static void at(Gui *g, LPARAM lp, float *x, float *y)
{
    RECT r;
    GetClientRect(g->hwnd, &r);
    *x = GET_X_LPARAM(lp) * (float)PANEL_W / (r.right > 0 ? r.right : PANEL_W);
    *y = GET_Y_LPARAM(lp) * (float)PANEL_H / (r.bottom > 0 ? r.bottom : PANEL_H);
}

static LRESULT CALLBACK proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    Gui *g = (Gui *)GetWindowLongPtrA(hwnd, 0);
    float x, y;
    if (!g)
        return DefWindowProcA(hwnd, msg, wp, lp);
    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps;
        RECT r;
        HDC dc = BeginPaint(hwnd, &ps);
        BITMAPINFO bi;
        GetClientRect(hwnd, &r);
        if (g->panel) {
            panel_draw(g->panel);
            memset(&bi, 0, sizeof bi);
            bi.bmiHeader.biSize = sizeof bi.bmiHeader;
            bi.bmiHeader.biWidth = PANEL_W * PANEL_PX;
            bi.bmiHeader.biHeight = -(PANEL_H * PANEL_PX);      /* (top down) */
            bi.bmiHeader.biPlanes = 1;
            bi.bmiHeader.biBitCount = 32;
            bi.bmiHeader.biCompression = BI_RGB;
            SetStretchBltMode(dc, HALFTONE);
            SetBrushOrgEx(dc, 0, 0, NULL);
            StretchDIBits(dc, 0, 0, r.right, r.bottom, 0, 0, PANEL_W * PANEL_PX, PANEL_H * PANEL_PX,
                          panel_pixels(g->panel), &bi, DIB_RGB_COLORS, SRCCOPY);
        }
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_LBUTTONDOWN:
        SetCapture(hwnd);
        g->dragging = 1;
        at(g, lp, &x, &y);
        if (g->panel)
            panel_mouse_down(g->panel, x, y);
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;
    case WM_MOUSEMOVE:
        if (g->dragging && g->panel) {
            at(g, lp, &x, &y);
            panel_mouse_move(g->panel, x, y);
        }
        return 0;
    case WM_LBUTTONUP:
    case WM_CAPTURECHANGED:
        if (g->dragging) {
            g->dragging = 0;
            if (msg == WM_LBUTTONUP)
                ReleaseCapture();
            if (g->panel)
                panel_mouse_up(g->panel);
            InvalidateRect(hwnd, NULL, FALSE);
        }
        return 0;
    case WM_MOUSEWHEEL: {
        POINT pt;
        pt.x = GET_X_LPARAM(lp);
        pt.y = GET_Y_LPARAM(lp);
        ScreenToClient(hwnd, &pt);
        at(g, MAKELPARAM(pt.x, pt.y), &x, &y);
        if (g->panel)
            panel_wheel(g->panel, x, y, (float)GET_WHEEL_DELTA_WPARAM(wp));
        return 0;
    }
    case WM_TIMER:
        if (g->panel && panel_tick(g->panel, 16))
            InvalidateRect(hwnd, NULL, FALSE);
        return 0;
    default:
        return DefWindowProcA(hwnd, msg, wp, lp);
    }
}

void *cplug_createGUI(void *userPlugin)
{
    Gui *g = (Gui *)calloc(1, sizeof *g);
    WNDCLASSEXA wc;
    LARGE_INTEGER t;
    if (!g)
        return NULL;
    g->plugin = (Plugin *)userPlugin;
    g->scale = 1;
    g->panel = panel_new(g->plugin);
    QueryPerformanceCounter(&t);
    snprintf(g->cls, sizeof g->cls, "Subtract101-%llx", (unsigned long long)t.QuadPart);
    memset(&wc, 0, sizeof wc);
    wc.cbSize = sizeof wc;
    wc.style = CS_OWNDC;
    wc.lpfnWndProc = proc;
    wc.lpszClassName = g->cls;
    wc.cbWndExtra = sizeof(void *);
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    RegisterClassExA(&wc);
    g->hwnd = CreateWindowExA(0, g->cls, "Subtract 101", WS_CHILD | WS_CLIPSIBLINGS, 0, 0, PANEL_W, PANEL_H,
                              GetDesktopWindow(), NULL, NULL, NULL);
    SetWindowLongPtrA(g->hwnd, 0, (LONG_PTR)g);
    g->plugin->gui = g;
    return g;
}

void cplug_destroyGUI(void *userGUI)
{
    Gui *g = (Gui *)userGUI;
    KillTimer(g->hwnd, TIMER_ID);
    g->plugin->gui = NULL;
    SetWindowLongPtrA(g->hwnd, 0, 0);
    DestroyWindow(g->hwnd);
    UnregisterClassA(g->cls, NULL);
    panel_free(g->panel);
    free(g);
}

void cplug_setParent(void *userGUI, void *parent)
{
    Gui *g = (Gui *)userGUI;
    if (GetParent(g->hwnd)) {
        KillTimer(g->hwnd, TIMER_ID);
        SetParent(g->hwnd, NULL);
    }
    if (parent) {
        SetParent(g->hwnd, (HWND)parent);
        ShowWindow(g->hwnd, SW_SHOW);
        SetTimer(g->hwnd, TIMER_ID, 16, NULL);
    }
}

void cplug_setVisible(void *userGUI, bool visible) { ShowWindow(((Gui *)userGUI)->hwnd, visible ? SW_SHOW : SW_HIDE); }

void cplug_setScaleFactor(void *userGUI, float scale)
{
    Gui *g = (Gui *)userGUI;
    g->scale = scale > 0.5f ? scale : 1.0f;
    SetWindowPos(g->hwnd, HWND_TOP, 0, 0, (int)(PANEL_W * g->scale), (int)(PANEL_H * g->scale),
                 SWP_NOACTIVATE | SWP_NOOWNERZORDER | SWP_NOZORDER | SWP_NOMOVE);
}

void cplug_getSize(void *userGUI, uint32_t *width, uint32_t *height)
{
    Gui *g = (Gui *)userGUI;
    *width = (uint32_t)(PANEL_W * g->scale);
    *height = (uint32_t)(PANEL_H * g->scale);
}

void cplug_checkSize(void *userGUI, uint32_t *width, uint32_t *height) { cplug_getSize(userGUI, width, height); }

bool cplug_setSize(void *userGUI, uint32_t width, uint32_t height)
{
    Gui *g = (Gui *)userGUI;
    return SetWindowPos(g->hwnd, HWND_TOP, 0, 0, (int)width, (int)height,
                        SWP_NOACTIVATE | SWP_NOOWNERZORDER | SWP_NOZORDER | SWP_NOMOVE) != 0;
}
#endif
