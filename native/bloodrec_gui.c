#define COBJMACROS
#define CINTERFACE
#define D2D_USE_C_DEFINITIONS
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include "bloodrec_win.h"

#include <windows.h>
#include <d2d1.h>
#include <dwmapi.h>
#include <shellapi.h>

#include <math.h>
#include <stdlib.h>
#include <string.h>

// ---- Verified C COM vtables for Direct2D (exact slot indices from Windows SDK 10.0.19041 d2d1.h) ----

typedef struct FrID2D1Factory FrID2D1Factory;
typedef struct FrID2D1SolidColorBrush FrID2D1SolidColorBrush;
typedef struct FrID2D1Bitmap FrID2D1Bitmap;
typedef struct FrID2D1DCRenderTarget FrID2D1DCRenderTarget;

typedef struct {
    HRESULT (__stdcall *QueryInterface)(FrID2D1Factory*, REFIID, void**); // 0
    ULONG (__stdcall *AddRef)(FrID2D1Factory*); // 1
    ULONG (__stdcall *Release)(FrID2D1Factory*); // 2
    void* _m3_15[13]; // slots 3..15
    HRESULT (__stdcall *CreateDCRenderTarget)(FrID2D1Factory*, const D2D1_RENDER_TARGET_PROPERTIES*, FrID2D1DCRenderTarget**); // 16
} FrID2D1FactoryVtbl;
struct FrID2D1Factory { const FrID2D1FactoryVtbl* lpVtbl; };

typedef struct {
    HRESULT (__stdcall *QueryInterface)(FrID2D1SolidColorBrush*, REFIID, void**); // 0
    ULONG (__stdcall *AddRef)(FrID2D1SolidColorBrush*); // 1
    ULONG (__stdcall *Release)(FrID2D1SolidColorBrush*); // 2
    void* _res_brush[5]; // slots 3..7
    void (__stdcall *SetColor)(FrID2D1SolidColorBrush*, const D2D1_COLOR_F*); // 8
} FrID2D1SolidColorBrushVtbl;
struct FrID2D1SolidColorBrush { const FrID2D1SolidColorBrushVtbl* lpVtbl; };

typedef struct {
    HRESULT (__stdcall *QueryInterface)(FrID2D1Bitmap*, REFIID, void**); // 0
    ULONG (__stdcall *AddRef)(FrID2D1Bitmap*); // 1
    ULONG (__stdcall *Release)(FrID2D1Bitmap*); // 2
    void* _m3_9[7]; // slots 3..9
    HRESULT (__stdcall *CopyFromMemory)(FrID2D1Bitmap*, const D2D1_RECT_U*, const void*, UINT32); // 10
} FrID2D1BitmapVtbl;
struct FrID2D1Bitmap { const FrID2D1BitmapVtbl* lpVtbl; };

typedef struct {
    HRESULT (__stdcall *QueryInterface)(FrID2D1DCRenderTarget*, REFIID, void**); // 0
    ULONG (__stdcall *AddRef)(FrID2D1DCRenderTarget*); // 1
    ULONG (__stdcall *Release)(FrID2D1DCRenderTarget*); // 2
    void* _m3; // slot 3 (GetFactory)
    HRESULT (__stdcall *CreateBitmap)(FrID2D1DCRenderTarget*, D2D1_SIZE_U, const void*, UINT32, const D2D1_BITMAP_PROPERTIES*, FrID2D1Bitmap**); // 4
    void* _m5_7[3]; // slots 5..7
    HRESULT (__stdcall *CreateSolidColorBrush)(FrID2D1DCRenderTarget*, const D2D1_COLOR_F*, const D2D1_BRUSH_PROPERTIES*, FrID2D1SolidColorBrush**); // 8
    void* _m9_14[6]; // slots 9..14
    void (__stdcall *DrawLine)(FrID2D1DCRenderTarget*, D2D1_POINT_2F, D2D1_POINT_2F, void*, FLOAT, void*); // 15
    void* _m16; // slot 16
    void (__stdcall *FillRectangle)(FrID2D1DCRenderTarget*, const D2D1_RECT_F*, void*); // 17
    void (__stdcall *DrawRoundedRectangle)(FrID2D1DCRenderTarget*, const D2D1_ROUNDED_RECT*, void*, FLOAT, void*); // 18
    void (__stdcall *FillRoundedRectangle)(FrID2D1DCRenderTarget*, const D2D1_ROUNDED_RECT*, void*); // 19
    void (__stdcall *DrawEllipse)(FrID2D1DCRenderTarget*, const D2D1_ELLIPSE*, void*, FLOAT, void*); // 20
    void (__stdcall *FillEllipse)(FrID2D1DCRenderTarget*, const D2D1_ELLIPSE*, void*); // 21
    void* _m22_25[4]; // slots 22..25
    void (__stdcall *DrawBitmap)(FrID2D1DCRenderTarget*, FrID2D1Bitmap*, const D2D1_RECT_F*, FLOAT, D2D1_BITMAP_INTERPOLATION_MODE, const D2D1_RECT_F*); // 26
    void (__stdcall *DrawText)(FrID2D1DCRenderTarget*, const WCHAR*, UINT32, void*, const D2D1_RECT_F*, void*, D2D1_DRAW_TEXT_OPTIONS, DWRITE_MEASURING_MODE); // 27
    void* _m28_46[19]; // slots 28..46
    void (__stdcall *Clear)(FrID2D1DCRenderTarget*, const D2D1_COLOR_F*); // 47
    void (__stdcall *BeginDraw)(FrID2D1DCRenderTarget*); // 48
    HRESULT (__stdcall *EndDraw)(FrID2D1DCRenderTarget*, D2D1_TAG*, D2D1_TAG*); // 49
    void* _m50; // slot 50
    void (__stdcall *SetDpi)(FrID2D1DCRenderTarget*, FLOAT, FLOAT); // 51
    void* _m52_56[5]; // slots 52..56
    HRESULT (__stdcall *BindDC)(FrID2D1DCRenderTarget*, const HDC, const RECT*); // 57
} FrID2D1DCRenderTargetVtbl;
struct FrID2D1DCRenderTarget { const FrID2D1DCRenderTargetVtbl* lpVtbl; };

#define WM_TRAY           (WM_APP + 10)
#define WM_APP_REC_UPDATE (WM_APP + 25)
#define TIMER_UI          1

#define PILL_W            204
#define PILL_H            34
#define PREV_W            960
#define PREV_H            540
#define MIN_WIN_W_DIP     680
#define MIN_WIN_H_DIP     472
#define TF_COUNT          15

#ifndef DWMWA_USE_IMMERSIVE_DARK_MODE
#define DWMWA_USE_IMMERSIVE_DARK_MODE 20
#endif
#ifndef DWMWA_WINDOW_CORNER_PREFERENCE
#define DWMWA_WINDOW_CORNER_PREFERENCE 33
#endif
#ifndef DWMWA_BORDER_COLOR
#define DWMWA_BORDER_COLOR 34
#endif
#ifndef DWMWA_CAPTION_COLOR
#define DWMWA_CAPTION_COLOR 35
#endif
#ifndef DWMWA_TEXT_COLOR
#define DWMWA_TEXT_COLOR 36
#endif
#ifndef WDA_EXCLUDEFROMCAPTURE
#define WDA_EXCLUDEFROMCAPTURE 0x00000011
#endif
#ifndef WDA_NONE
#define WDA_NONE 0x00000000
#endif

// ---- DirectWrite C COM vtables (verified against Windows SDK 10.0.19041 dwrite.h) ----

typedef struct FrIDWriteTextFormat FrIDWriteTextFormat;
typedef struct FrIDWriteTextLayout FrIDWriteTextLayout;
typedef struct FrIDWriteInlineObject FrIDWriteInlineObject;
typedef struct FrIDWriteFactory FrIDWriteFactory;
typedef struct FrIDWriteFontCollection FrIDWriteFontCollection;

typedef struct {
    void* _m0_1[2];
    ULONG (__stdcall *Release)(FrIDWriteFontCollection*);
    void* _m3_4[2];
    HRESULT (__stdcall *FindFamilyName)(FrIDWriteFontCollection*, const WCHAR*, UINT32*, BOOL*); // 5
} FrIDWriteFontCollectionVtbl;
struct FrIDWriteFontCollection { const FrIDWriteFontCollectionVtbl* lpVtbl; };

typedef struct {
    UINT32 granularity;
    UINT32 delimiter;
    UINT32 delimiterCount;
} FrDWriteTrimming;

typedef struct {
    FLOAT left;
    FLOAT top;
    FLOAT width;
    FLOAT widthIncludingTrailingWhitespace;
    FLOAT height;
    FLOAT layoutWidth;
    FLOAT layoutHeight;
    UINT32 maxBidiReorderingDepth;
    UINT32 lineCount;
} FrDWriteTextMetrics;

typedef struct {
    HRESULT (__stdcall *QueryInterface)(FrIDWriteTextFormat*, REFIID, void**);
    ULONG (__stdcall *AddRef)(FrIDWriteTextFormat*);
    ULONG (__stdcall *Release)(FrIDWriteTextFormat*);
    HRESULT (__stdcall *SetTextAlignment)(FrIDWriteTextFormat*, UINT32);
    HRESULT (__stdcall *SetParagraphAlignment)(FrIDWriteTextFormat*, UINT32);
    HRESULT (__stdcall *SetWordWrapping)(FrIDWriteTextFormat*, UINT32);
    HRESULT (__stdcall *SetReadingDirection)(FrIDWriteTextFormat*, UINT32);
    HRESULT (__stdcall *SetFlowDirection)(FrIDWriteTextFormat*, UINT32);
    HRESULT (__stdcall *SetIncrementalTabStop)(FrIDWriteTextFormat*, FLOAT);
    HRESULT (__stdcall *SetTrimming)(FrIDWriteTextFormat*, const FrDWriteTrimming*, FrIDWriteInlineObject*);
} FrIDWriteTextFormatVtbl;
struct FrIDWriteTextFormat { const FrIDWriteTextFormatVtbl* lpVtbl; };

typedef struct {
    HRESULT (__stdcall *QueryInterface)(FrIDWriteTextLayout*, REFIID, void**);
    ULONG (__stdcall *AddRef)(FrIDWriteTextLayout*);
    ULONG (__stdcall *Release)(FrIDWriteTextLayout*);
    void* _fmt[25];
    void* _layout_head[32];
    HRESULT (__stdcall *GetMetrics)(FrIDWriteTextLayout*, FrDWriteTextMetrics*); // slot 60
} FrIDWriteTextLayoutVtbl;
struct FrIDWriteTextLayout { const FrIDWriteTextLayoutVtbl* lpVtbl; };

typedef struct {
    HRESULT (__stdcall *QueryInterface)(FrIDWriteFactory*, REFIID, void**);
    ULONG (__stdcall *AddRef)(FrIDWriteFactory*);
    ULONG (__stdcall *Release)(FrIDWriteFactory*);
    HRESULT (__stdcall *GetSystemFontCollection)(FrIDWriteFactory*, FrIDWriteFontCollection**, BOOL); // 3
    void* _m4_14[11];
    HRESULT (__stdcall *CreateTextFormat)(
        FrIDWriteFactory*, const WCHAR*, void*, UINT32, UINT32, UINT32, FLOAT, const WCHAR*, FrIDWriteTextFormat**); // 15
    void* _m16_17[2];
    HRESULT (__stdcall *CreateTextLayout)(
        FrIDWriteFactory*, const WCHAR*, UINT32, FrIDWriteTextFormat*, FLOAT, FLOAT, FrIDWriteTextLayout**); // 18
    void* _m19;
    HRESULT (__stdcall *CreateEllipsisTrimmingSign)(
        FrIDWriteFactory*, FrIDWriteTextFormat*, FrIDWriteInlineObject**); // 20
} FrIDWriteFactoryVtbl;
struct FrIDWriteFactory { const FrIDWriteFactoryVtbl* lpVtbl; };

static const GUID FR_IID_IDWriteFactory =
    { 0xb859ee5a, 0xd838, 0x4b5b, { 0xa2, 0xe8, 0x1a, 0xdc, 0x7d, 0x93, 0xdb, 0x48 } };
static const GUID FR_IID_ID2D1Factory =
    { 0x06152247, 0x6f50, 0x465a, { 0x92, 0x45, 0x11, 0x8b, 0xfd, 0x3b, 0x60, 0x07 } };

typedef HRESULT (__stdcall *PFN_DWriteCreateFactory)(UINT32, REFIID, IUnknown**);

// ---- Event queue (pull-based: zero re-entrancy!) ----

#define EV_QUEUE_CAP 64
static FrUiEvent g_evq[EV_QUEUE_CAP];
static int g_ev_head = 0, g_ev_tail = 0, g_ev_count = 0;

static void ev_push(int32_t kind, int32_t p1, int32_t p2, float x, float y) {
    if (g_ev_count > 0 && (kind == FR_EV_PAINT || kind == FR_EV_POPUP_PAINT || kind == FR_EV_TIMER ||
                           kind == FR_EV_MOUSE_MOVE || kind == FR_EV_POPUP_MOVE || kind == FR_EV_RESIZE)) {
        int last = (g_ev_tail + EV_QUEUE_CAP - 1) % EV_QUEUE_CAP;
        if (g_evq[last].kind == kind) {
            g_evq[last].param1 = p1;
            g_evq[last].param2 = p2;
            g_evq[last].x_dip = x;
            g_evq[last].y_dip = y;
            return;
        }
    }
    if (g_ev_count >= EV_QUEUE_CAP) {
        g_ev_head = (g_ev_head + 1) % EV_QUEUE_CAP;
        g_ev_count--;
    }
    FrUiEvent* e = &g_evq[g_ev_tail];
    e->kind = kind; e->param1 = p1; e->param2 = p2; e->_pad = 0; e->x_dip = x; e->y_dip = y;
    g_ev_tail = (g_ev_tail + 1) % EV_QUEUE_CAP;
    g_ev_count++;
}

static int ev_pop(FrUiEvent* out) {
    if (g_ev_count == 0) return 0;
    *out = g_evq[g_ev_head];
    g_ev_head = (g_ev_head + 1) % EV_QUEUE_CAP;
    g_ev_count--;
    return 1;
}

typedef struct {
    HWND hwnd;
    FrID2D1DCRenderTarget* rt;
    FrID2D1SolidColorBrush* brush;
    HDC mem_dc;
    HBITMAP bmp;
    HGDIOBJ old_bmp;
    int buf_w;
    int buf_h;
    int drawing;
} RtSurface;

static struct {
    int initialized;
    HRESULT com_hr;
    UINT dpi;
    float scale;
    float client_w_dip;
    float client_h_dip;
    int is_fullscreen;
    WINDOWPLACEMENT saved_placement;
    DWORD saved_style;
    DWORD saved_ex_style;
    int tracking_mouse;

    FrID2D1Factory* d2d;
    FrIDWriteFactory* dw;
    FrIDWriteTextFormat* tf[TF_COUNT];
    RtSurface main_s;
    RtSurface popup_s;

    // Reusable lightweight live preview resources (zero 3D GPU load)
    FrID2D1Bitmap* preview_d2d_bmp;
    HDC prev_dc;
    HBITMAP prev_dib;
    HGDIOBJ prev_old;
    void* prev_bits;
    int prev_valid;
    int prev_src_w;
    int prev_src_h;
    ULONGLONG prev_last_tick;

    // Overlay pill
    HWND overlay_hwnd;
    FrID2D1DCRenderTarget* overlay_rt;
    FrID2D1SolidColorBrush* overlay_brush;
    HDC ov_dc;
    HBITMAP ov_bmp;
    HGDIOBJ ov_old;
    int ov_w, ov_h;

    HICON icon_idle, icon_rec, icon_pause;
    int tray_added;
    int tray_mode;
    HCURSOR cur_arrow, cur_hand;
    int use_hand_cursor;
    int lang_en;
    int quit_flag;
} g_ui;

static D2D1_COLOR_F make_color(uint32_t hex, float alpha) {
    D2D1_COLOR_F c;
    c.r = (float)((hex >> 16) & 0xFF) / 255.0f;
    c.g = (float)((hex >> 8) & 0xFF) / 255.0f;
    c.b = (float)(hex & 0xFF) / 255.0f;
    c.a = alpha;
    return c;
}

static COLORREF bgr_colorref(uint32_t hex) {
    return RGB((hex >> 16) & 0xFF, (hex >> 8) & 0xFF, hex & 0xFF);
}

static int u8_to_w(const uint8_t* s, size_t len, wchar_t* dst, int cap) {
    if (!dst || cap <= 0) return 0;
    dst[0] = 0;
    if (!s || len == 0) return 0;
    int n = MultiByteToWideChar(CP_UTF8, 0, (const char*)s, (int)len, dst, cap - 1);
    if (n < 0) n = 0;
    dst[n] = 0;
    return n;
}

static void surface_free_backbuffer(RtSurface* s) {
    if (s->mem_dc) {
        if (s->old_bmp) SelectObject(s->mem_dc, s->old_bmp);
        if (s->bmp) DeleteObject(s->bmp);
        DeleteDC(s->mem_dc);
    }
    s->mem_dc = NULL; s->bmp = NULL; s->old_bmp = NULL;
    s->buf_w = s->buf_h = 0;
}

static int surface_ensure_backbuffer(RtSurface* s, HDC ref_dc, int w, int h) {
    if (w < 1) w = 1;
    if (h < 1) h = 1;
    if (s->mem_dc && s->bmp && s->buf_w == w && s->buf_h == h) return 1;
    surface_free_backbuffer(s);
    s->mem_dc = CreateCompatibleDC(ref_dc);
    if (!s->mem_dc) return 0;
    s->bmp = CreateCompatibleBitmap(ref_dc, w, h);
    if (!s->bmp) { DeleteDC(s->mem_dc); s->mem_dc = NULL; return 0; }
    s->old_bmp = SelectObject(s->mem_dc, s->bmp);
    s->buf_w = w;
    s->buf_h = h;
    return 1;
}

static HICON make_tray_icon(uint8_t r_ch, uint8_t g_ch, uint8_t b_ch) {
    const int size = 32;
    BITMAPINFO bmi;
    ZeroMemory(&bmi, sizeof(bmi));
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = size;
    bmi.bmiHeader.biHeight = -size;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    void* bits = NULL;
    HBITMAP color_bmp = CreateDIBSection(NULL, &bmi, DIB_RGB_COLORS, &bits, NULL, 0);
    if (color_bmp && bits) {
        uint8_t* p = (uint8_t*)bits;
        for (int y = 0; y < size; ++y) {
            for (int x = 0; x < size; ++x) {
                float dx = (float)x - 15.5f;
                float dy = (float)y - 15.5f;
                float d = sqrtf(dx * dx + dy * dy);
                int idx = (y * size + x) * 4;
                if (d <= 14.0f) {
                    int ring = (d >= 9.4f && d <= 12.2f);
                    int dot  = (d <= 5.2f);
                    if (ring || dot) {
                        p[idx + 0] = b_ch; p[idx + 1] = g_ch; p[idx + 2] = r_ch; p[idx + 3] = 255;
                    } else {
                        p[idx + 0] = 19; p[idx + 1] = 17; p[idx + 2] = 17; p[idx + 3] = 255;
                    }
                } else {
                    p[idx + 0] = p[idx + 1] = p[idx + 2] = p[idx + 3] = 0;
                }
            }
        }
    }
    HBITMAP mask_bmp = CreateBitmap(size, size, 1, 1, NULL);
    ICONINFO ii = { TRUE, 0, 0, mask_bmp, color_bmp };
    HICON ico = CreateIconIndirect(&ii);
    if (color_bmp) DeleteObject(color_bmp);
    if (mask_bmp) DeleteObject(mask_bmp);
    return ico;
}

// CreateTextFormat can succeed for a missing family and substitute a font
// without our private-use glyphs. Resolve each family explicitly at startup.
static const WCHAR* prefer_font(FrIDWriteFontCollection* fonts, const WCHAR* name, const WCHAR* fallback) {
    UINT32 index;
    BOOL exists = FALSE;
    if (fonts && SUCCEEDED(fonts->lpVtbl->FindFamilyName(fonts, name, &index, &exists)) && exists)
        return name;
    return fallback;
}

static FrIDWriteTextFormat* make_tf(const wchar_t* family, float size, UINT32 weight, UINT32 align, int trim) {
    FrIDWriteTextFormat* tf = NULL;
    if (!g_ui.dw) return NULL;
    if (FAILED(g_ui.dw->lpVtbl->CreateTextFormat(g_ui.dw, family, NULL, weight, 0, 5, size, L"pt-BR", &tf)) || !tf) {
        return NULL;
    }
    tf->lpVtbl->SetTextAlignment(tf, align);
    tf->lpVtbl->SetParagraphAlignment(tf, 2); // CENTER
    tf->lpVtbl->SetWordWrapping(tf, 1); // NO_WRAP
    if (trim) {
        FrIDWriteInlineObject* ell = NULL;
        if (SUCCEEDED(g_ui.dw->lpVtbl->CreateEllipsisTrimmingSign(g_ui.dw, tf, &ell)) && ell) {
            FrDWriteTrimming tr = { 1, 0, 0 };
            tf->lpVtbl->SetTrimming(tf, &tr, ell);
            ((IUnknown*)ell)->lpVtbl->Release((IUnknown*)ell);
        }
    }
    return tf;
}

static LRESULT CALLBACK overlay_wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static LRESULT CALLBACK popup_wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            if (hdc && g_ui.popup_s.mem_dc) {
                BitBlt(hdc, 0, 0, g_ui.popup_s.buf_w, g_ui.popup_s.buf_h, g_ui.popup_s.mem_dc, 0, 0, SRCCOPY);
            }
            EndPaint(hwnd, &ps);
            ev_push(FR_EV_POPUP_PAINT, 0, 0, 0, 0);
            return 0;
        }
        case WM_MOUSEMOVE: {
            float x = (float)(short)LOWORD(lp) / g_ui.scale;
            float y = (float)(short)HIWORD(lp) / g_ui.scale;
            ev_push(FR_EV_POPUP_MOVE, 0, 0, x, y);
            return 0;
        }
        case WM_LBUTTONDOWN: {
            float x = (float)(short)LOWORD(lp) / g_ui.scale;
            float y = (float)(short)HIWORD(lp) / g_ui.scale;
            ev_push(FR_EV_POPUP_CLICK, 0, 0, x, y);
            return 0;
        }
        case WM_SETCURSOR:
            if (LOWORD(lp) == HTCLIENT) {
                SetCursor(g_ui.use_hand_cursor ? g_ui.cur_hand : g_ui.cur_arrow);
                return TRUE;
            }
            break;
        case WM_KEYDOWN:
            if (wp == VK_ESCAPE) ev_push(FR_EV_POPUP_CLOSE, 0, 0, 0, 0);
            return 0;
        case WM_KILLFOCUS:
            ev_push(FR_EV_POPUP_CLOSE, 0, 0, 0, 0);
            return 0;
        case WM_ACTIVATE:
            if (LOWORD(wp) == WA_INACTIVE) ev_push(FR_EV_POPUP_CLOSE, 0, 0, 0, 0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static LRESULT CALLBACK main_wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_ERASEBKGND:
            return 1;
        case WM_GETMINMAXINFO: {
            MINMAXINFO* mmi = (MINMAXINFO*)lp;
            float sc = g_ui.scale > 0.5f ? g_ui.scale : 1.0f;
            RECT r = { 0, 0, (LONG)llround(MIN_WIN_W_DIP * sc), (LONG)llround(MIN_WIN_H_DIP * sc) };
            AdjustWindowRectExForDpi(&r, WS_OVERLAPPEDWINDOW, FALSE, 0, g_ui.dpi ? g_ui.dpi : 96);
            mmi->ptMinTrackSize.x = r.right - r.left;
            mmi->ptMinTrackSize.y = r.bottom - r.top;
            return 0;
        }
        case WM_SIZE: {
            if (wp != SIZE_MINIMIZED) {
                int w = (int)LOWORD(lp);
                int h = (int)HIWORD(lp);
                if (w > 0 && h > 0 && g_ui.scale > 0.0f) {
                    g_ui.client_w_dip = (float)w / g_ui.scale;
                    g_ui.client_h_dip = (float)h / g_ui.scale;
                    ev_push(FR_EV_RESIZE, g_ui.is_fullscreen, 0, g_ui.client_w_dip, g_ui.client_h_dip);
                }
            }
            return 0;
        }
        case WM_DPICHANGED: {
            UINT ndpi = HIWORD(wp);
            if (ndpi >= 96) {
                g_ui.dpi = ndpi;
                g_ui.scale = (float)ndpi / 96.0f;
                RECT* sug = (RECT*)lp;
                if (sug) {
                    SetWindowPos(hwnd, NULL, sug->left, sug->top, sug->right - sug->left, sug->bottom - sug->top, SWP_NOZORDER | SWP_NOACTIVATE);
                }
            }
            return 0;
        }
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            if (hdc && g_ui.main_s.mem_dc) {
                BitBlt(hdc, 0, 0, g_ui.main_s.buf_w, g_ui.main_s.buf_h, g_ui.main_s.mem_dc, 0, 0, SRCCOPY);
            }
            EndPaint(hwnd, &ps);
            ev_push(FR_EV_PAINT, 0, 0, 0, 0);
            return 0;
        }
        case WM_MOUSEMOVE: {
            if (!g_ui.tracking_mouse) {
                TRACKMOUSEEVENT tme = { sizeof(tme), TME_LEAVE, hwnd, 0 };
                TrackMouseEvent(&tme);
                g_ui.tracking_mouse = 1;
            }
            float x = (float)(short)LOWORD(lp) / g_ui.scale;
            float y = (float)(short)HIWORD(lp) / g_ui.scale;
            ev_push(FR_EV_MOUSE_MOVE, 0, 0, x, y);
            return 0;
        }
        case WM_MOUSELEAVE:
            g_ui.tracking_mouse = 0;
            ev_push(FR_EV_MOUSE_LEAVE, 0, 0, 0, 0);
            return 0;
        case WM_LBUTTONDOWN: {
            float x = (float)(short)LOWORD(lp) / g_ui.scale;
            float y = (float)(short)HIWORD(lp) / g_ui.scale;
            ev_push(FR_EV_LBUTTON_DOWN, 0, 0, x, y);
            return 0;
        }
        case WM_KEYDOWN:
        case WM_SYSKEYDOWN: {
            int alt = (GetKeyState(VK_MENU) & 0x8000) ? 1 : 0;
            if (wp == VK_F11 || (wp == VK_RETURN && alt) || wp == VK_ESCAPE) {
                ev_push(FR_EV_KEY_DOWN, (int32_t)wp, alt, 0, 0);
                return 0;
            }
            break;
        }
        case WM_SETCURSOR:
            if (LOWORD(lp) == HTCLIENT) {
                SetCursor(g_ui.use_hand_cursor ? g_ui.cur_hand : g_ui.cur_arrow);
                return TRUE;
            }
            break;
        case WM_TIMER:
            if (wp == TIMER_UI) ev_push(FR_EV_TIMER, 0, 0, 0, 0);
            return 0;
        case WM_HOTKEY:
            ev_push(FR_EV_HOTKEY, (int32_t)wp, 0, 0, 0);
            return 0;
        case WM_APP_REC_UPDATE:
            ev_push(FR_EV_REC_UPDATE, 0, 0, 0, 0);
            return 0;
        case WM_TRAY: {
            UINT ev = LOWORD(lp);
            if (ev == WM_LBUTTONDOWN || ev == WM_LBUTTONDBLCLK) {
                ev_push(FR_EV_TRAY_CMD, FR_TRAY_SHOW, 0, 0, 0);
            } else if (ev == WM_RBUTTONUP) {
                HMENU menu = CreatePopupMenu();
                if (menu) {
                    int is_rec = (g_ui.tray_mode != 0);
                    int is_en = g_ui.lang_en;
                    const wchar_t* lbl_rec = is_en
                        ? (is_rec ? L"Stop recording (F9)" : L"Start recording (F9)")
                        : (is_rec ? L"Parar grava\x00E7\x00E3o (F9)" : L"Iniciar grava\x00E7\x00E3o (F9)");
                    const wchar_t* lbl_pause = is_en ? L"Pause / Resume (F10)" : L"Pausar / Retomar (F10)";
                    const wchar_t* lbl_shot = is_en ? L"PNG Screenshot (F12)" : L"Captura de tela PNG (F12)";
                    const wchar_t* lbl_show = is_en ? L"Open BloodRec" : L"Abrir BloodRec";
                    const wchar_t* lbl_folder = is_en ? L"Open videos folder" : L"Abrir pasta de v\x00ED" L"deos";
                    const wchar_t* lbl_exit = is_en ? L"Exit" : L"Sair";
                    AppendMenuW(menu, MF_STRING, FR_TRAY_RECORD, lbl_rec);
                    if (is_rec) AppendMenuW(menu, MF_STRING, FR_TRAY_PAUSE, lbl_pause);
                    AppendMenuW(menu, MF_STRING, FR_TRAY_SCREENSHOT, lbl_shot);
                    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
                    AppendMenuW(menu, MF_STRING, FR_TRAY_SHOW, lbl_show);
                    AppendMenuW(menu, MF_STRING, FR_TRAY_FOLDER, lbl_folder);
                    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
                    AppendMenuW(menu, MF_STRING, FR_TRAY_EXIT, lbl_exit);
                    POINT pt;
                    GetCursorPos(&pt);
                    SetForegroundWindow(hwnd);
                    int cmd = (int)TrackPopupMenuEx(menu, TPM_LEFTALIGN | TPM_BOTTOMALIGN | TPM_RETURNCMD, pt.x, pt.y, hwnd, NULL);
                    DestroyMenu(menu);
                    if (cmd > 0) ev_push(FR_EV_TRAY_CMD, cmd, 0, 0, 0);
                }
            }
            return 0;
        }
        case WM_CLOSE:
            ev_push(FR_EV_CLOSE, 0, 0, 0, 0);
            return 0;
        case WM_DESTROY:
            g_ui.quit_flag = 1;
            ev_push(FR_EV_QUIT, 0, 0, 0, 0);
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

int32_t fr_ui_init(float width_dip, float height_dip) {
    ZeroMemory(&g_ui, sizeof(g_ui));
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    g_ui.com_hr = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);

    HINSTANCE hInst = GetModuleHandleW(NULL);
    g_ui.cur_arrow = LoadCursorW(NULL, MAKEINTRESOURCEW(32512));
    g_ui.cur_hand  = LoadCursorW(NULL, MAKEINTRESOURCEW(32649));
    g_ui.icon_idle = (HICON)LoadImageW(hInst, MAKEINTRESOURCEW(1), IMAGE_ICON, 32, 32, 0);
    if (!g_ui.icon_idle) g_ui.icon_idle = make_tray_icon(0xF2, 0x2F, 0x44);
    g_ui.icon_rec  = make_tray_icon(0xFF, 0x35, 0x50);
    g_ui.icon_pause = make_tray_icon(0xF5, 0x9E, 0x0B);

    WNDCLASSW wc = {0};
    wc.lpfnWndProc = main_wnd_proc;
    wc.hInstance = hInst;
    wc.lpszClassName = L"BloodRecMain";
    wc.hCursor = g_ui.cur_arrow;
    wc.hIcon = g_ui.icon_idle;
    RegisterClassW(&wc);

    WNDCLASSW pwc = {0};
    pwc.lpfnWndProc = popup_wnd_proc;
    pwc.hInstance = hInst;
    pwc.lpszClassName = L"BloodRecPopup";
    pwc.hCursor = g_ui.cur_arrow;
    RegisterClassW(&pwc);

    WNDCLASSW owc = {0};
    owc.lpfnWndProc = overlay_wnd_proc;
    owc.hInstance = hInst;
    owc.lpszClassName = L"BloodRecOverlay";
    RegisterClassW(&owc);

    g_ui.dpi = 96;
    g_ui.scale = 1.0f;
    g_ui.client_w_dip = width_dip;
    g_ui.client_h_dip = height_dip;

    // Resizable + maximizable + fullscreen-capable studio window
    g_ui.main_s.hwnd = CreateWindowExW(
        0, L"BloodRecMain", L"BloodRec",
        WS_OVERLAPPEDWINDOW | WS_VISIBLE,
        140, 100, (int)width_dip, (int)height_dip, NULL, NULL, hInst, NULL
    );
    if (!g_ui.main_s.hwnd) return 0;

    g_ui.dpi = GetDpiForWindow(g_ui.main_s.hwnd);
    if (g_ui.dpi < 96) g_ui.dpi = 96;
    g_ui.scale = (float)g_ui.dpi / 96.0f;

    BOOL dark = TRUE;
    DwmSetWindowAttribute(g_ui.main_s.hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark, sizeof(dark));
    UINT corner = 2; // DWMWCP_ROUND
    DwmSetWindowAttribute(g_ui.main_s.hwnd, DWMWA_WINDOW_CORNER_PREFERENCE, &corner, sizeof(corner));
    COLORREF cap_col = bgr_colorref(0x0D0D10);
    DwmSetWindowAttribute(g_ui.main_s.hwnd, DWMWA_CAPTION_COLOR, &cap_col, sizeof(cap_col));
    COLORREF txt_col = bgr_colorref(0xA1A1AA);
    DwmSetWindowAttribute(g_ui.main_s.hwnd, DWMWA_TEXT_COLOR, &txt_col, sizeof(txt_col));
    COLORREF brd_col = bgr_colorref(0x2B2B30);
    DwmSetWindowAttribute(g_ui.main_s.hwnd, DWMWA_BORDER_COLOR, &brd_col, sizeof(brd_col));

    RECT wr = { 0, 0, (LONG)llround(width_dip * g_ui.scale), (LONG)llround(height_dip * g_ui.scale) };
    AdjustWindowRectExForDpi(&wr, WS_OVERLAPPEDWINDOW, FALSE, 0, g_ui.dpi);
    int ww = wr.right - wr.left;
    int wh = wr.bottom - wr.top;
    int sw = GetSystemMetrics(SM_CXSCREEN);
    int sh = GetSystemMetrics(SM_CYSCREEN);
    SetWindowPos(g_ui.main_s.hwnd, NULL, (sw - ww) / 2, (sh - wh) / 2, ww, wh, SWP_NOACTIVATE);

    RECT cr;
    if (GetClientRect(g_ui.main_s.hwnd, &cr)) {
        g_ui.client_w_dip = (float)(cr.right - cr.left) / g_ui.scale;
        g_ui.client_h_dip = (float)(cr.bottom - cr.top) / g_ui.scale;
    }

    g_ui.popup_s.hwnd = CreateWindowExW(
        WS_EX_TOPMOST | WS_EX_TOOLWINDOW, L"BloodRecPopup", L"", WS_POPUP,
        0, 0, 220, 100, g_ui.main_s.hwnd, NULL, hInst, NULL
    );
    if (g_ui.popup_s.hwnd) {
        DwmSetWindowAttribute(g_ui.popup_s.hwnd, DWMWA_WINDOW_CORNER_PREFERENCE, &corner, sizeof(corner));
        COLORREF pb = bgr_colorref(0x3F3F46);
        DwmSetWindowAttribute(g_ui.popup_s.hwnd, DWMWA_BORDER_COLOR, &pb, sizeof(pb));
    }

    g_ui.ov_w = (int)llround(PILL_W * g_ui.scale);
    g_ui.ov_h = (int)llround(PILL_H * g_ui.scale);
    g_ui.overlay_hwnd = CreateWindowExW(
        WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
        L"BloodRecOverlay", L"", WS_POPUP,
        20, 20, g_ui.ov_w, g_ui.ov_h, NULL, NULL, hInst, NULL
    );
    if (g_ui.overlay_hwnd) {
        SetWindowDisplayAffinity(g_ui.overlay_hwnd, WDA_EXCLUDEFROMCAPTURE);
    }

    if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &FR_IID_ID2D1Factory, NULL, (void**)&g_ui.d2d)) || !g_ui.d2d) {
        return 0;
    }
    HMODULE hDw = LoadLibraryW(L"dwrite.dll");
    PFN_DWriteCreateFactory pDw = hDw ? (PFN_DWriteCreateFactory)GetProcAddress(hDw, "DWriteCreateFactory") : NULL;
    if (!pDw || FAILED(pDw(0, &FR_IID_IDWriteFactory, (IUnknown**)&g_ui.dw)) || !g_ui.dw) {
        return 0;
    }

    D2D1_RENDER_TARGET_PROPERTIES props;
    ZeroMemory(&props, sizeof(props));
    props.type = D2D1_RENDER_TARGET_TYPE_SOFTWARE;
    props.pixelFormat.format = DXGI_FORMAT_B8G8R8A8_UNORM;
    props.pixelFormat.alphaMode = D2D1_ALPHA_MODE_IGNORE;
    props.dpiX = (float)g_ui.dpi;
    props.dpiY = (float)g_ui.dpi;

    g_ui.d2d->lpVtbl->CreateDCRenderTarget(g_ui.d2d, &props, &g_ui.main_s.rt);
    g_ui.d2d->lpVtbl->CreateDCRenderTarget(g_ui.d2d, &props, &g_ui.popup_s.rt);
    props.pixelFormat.alphaMode = D2D1_ALPHA_MODE_PREMULTIPLIED;
    g_ui.d2d->lpVtbl->CreateDCRenderTarget(g_ui.d2d, &props, &g_ui.overlay_rt);

    D2D1_COLOR_F white = make_color(0xFFFFFF, 1.0f);
    if (g_ui.main_s.rt)  g_ui.main_s.rt->lpVtbl->CreateSolidColorBrush(g_ui.main_s.rt, &white, NULL, &g_ui.main_s.brush);
    if (g_ui.popup_s.rt) g_ui.popup_s.rt->lpVtbl->CreateSolidColorBrush(g_ui.popup_s.rt, &white, NULL, &g_ui.popup_s.brush);
    if (g_ui.overlay_rt) g_ui.overlay_rt->lpVtbl->CreateSolidColorBrush(g_ui.overlay_rt, &white, NULL, &g_ui.overlay_brush);

    // Pre-create reusable live-preview DIB + D2D bitmap (480x270)
    HDC sdc = GetDC(NULL);
    g_ui.prev_dc = CreateCompatibleDC(sdc);
    BITMAPINFO pbmi;
    ZeroMemory(&pbmi, sizeof(pbmi));
    pbmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    pbmi.bmiHeader.biWidth = PREV_W;
    pbmi.bmiHeader.biHeight = -PREV_H;
    pbmi.bmiHeader.biPlanes = 1;
    pbmi.bmiHeader.biBitCount = 32;
    pbmi.bmiHeader.biCompression = BI_RGB;
    g_ui.prev_dib = CreateDIBSection(g_ui.prev_dc, &pbmi, DIB_RGB_COLORS, &g_ui.prev_bits, NULL, 0);
    if (g_ui.prev_dib) g_ui.prev_old = SelectObject(g_ui.prev_dc, g_ui.prev_dib);

    if (g_ui.main_s.rt) {
        D2D1_SIZE_U bsz = { PREV_W, PREV_H };
        D2D1_BITMAP_PROPERTIES bprops;
        bprops.pixelFormat.format = DXGI_FORMAT_B8G8R8A8_UNORM;
        bprops.pixelFormat.alphaMode = D2D1_ALPHA_MODE_IGNORE;
        bprops.dpiX = 96.0f;
        bprops.dpiY = 96.0f;
        g_ui.main_s.rt->lpVtbl->CreateBitmap(g_ui.main_s.rt, bsz, NULL, 0, &bprops, &g_ui.preview_d2d_bmp);
    }

    // Reusable overlay pill DIBSection
    g_ui.ov_dc = CreateCompatibleDC(sdc);
    BITMAPINFO obmi;
    ZeroMemory(&obmi, sizeof(obmi));
    obmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    obmi.bmiHeader.biWidth = g_ui.ov_w;
    obmi.bmiHeader.biHeight = -g_ui.ov_h;
    obmi.bmiHeader.biPlanes = 1;
    obmi.bmiHeader.biBitCount = 32;
    obmi.bmiHeader.biCompression = BI_RGB;
    void* obits = NULL;
    g_ui.ov_bmp = CreateDIBSection(g_ui.ov_dc, &obmi, DIB_RGB_COLORS, &obits, NULL, 0);
    if (g_ui.ov_bmp) g_ui.ov_old = SelectObject(g_ui.ov_dc, g_ui.ov_bmp);
    ReleaseDC(NULL, sdc);

    FrIDWriteFontCollection* fonts = NULL;
    if (FAILED(g_ui.dw->lpVtbl->GetSystemFontCollection(g_ui.dw, &fonts, FALSE))) fonts = NULL;
    const WCHAR* ui_f = prefer_font(fonts, L"Segoe UI Variable", L"Segoe UI");
    const WCHAR* mo_f = prefer_font(fonts, L"Cascadia Mono", L"Consolas");
    const WCHAR* icon_f = prefer_font(fonts, L"Segoe Fluent Icons", L"Segoe MDL2 Assets");
    if (fonts) fonts->lpVtbl->Release(fonts);

    g_ui.tf[FR_TF_ICON]         = make_tf(icon_f, 17.0f, 400, 2, 0);
    g_ui.tf[FR_TF_BRAND]        = make_tf(ui_f, 20.0f, 700, 0, 0);
    g_ui.tf[FR_TF_TIMER]        = make_tf(mo_f, 40.0f, 500, 0, 0);
    g_ui.tf[FR_TF_SECTION]      = make_tf(ui_f, 16.0f, 600, 0, 0);
    g_ui.tf[FR_TF_BODY]         = make_tf(ui_f, 14.0f, 400, 0, 1);
    g_ui.tf[FR_TF_BODY_MED]     = make_tf(ui_f, 14.0f, 600, 0, 1);
    g_ui.tf[FR_TF_BODY_RIGHT]   = make_tf(ui_f, 12.0f, 400, 1, 1);
    g_ui.tf[FR_TF_SMALL]        = make_tf(ui_f, 12.5f, 400, 0, 1);
    g_ui.tf[FR_TF_SMALL_MED]    = make_tf(ui_f, 13.0f, 600, 0, 1);
    g_ui.tf[FR_TF_SMALL_RIGHT]  = make_tf(ui_f, 12.5f, 400, 1, 1);
    g_ui.tf[FR_TF_SMALL_CENTER] = make_tf(ui_f, 13.0f, 600, 2, 1);
    g_ui.tf[FR_TF_BTN_PRIMARY]  = make_tf(ui_f, 16.0f, 650, 2, 0);
    g_ui.tf[FR_TF_POPUP_ITEM]   = make_tf(ui_f, 14.0f, 400, 0, 1);
    g_ui.tf[FR_TF_PILL_TEXT]    = make_tf(mo_f, 11.5f, 600, 0, 0);
    g_ui.tf[FR_TF_COUNTDOWN]    = make_tf(mo_f, 48.0f, 700, 2, 0);

    NOTIFYICONDATAW nid = {0};
    nid.cbSize = sizeof(nid);
    nid.hWnd = g_ui.main_s.hwnd;
    nid.uID = 1;
    nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    nid.uCallbackMessage = WM_TRAY;
    nid.hIcon = g_ui.icon_idle;
    wcsncpy(nid.szTip, L"BloodRec - Pronto (F9)", 127);
    g_ui.tray_added = Shell_NotifyIconW(NIM_ADD, &nid) ? 1 : 0;

    RegisterHotKey(g_ui.main_s.hwnd, FR_HK_RECORD, 0, VK_F9);
    RegisterHotKey(g_ui.main_s.hwnd, FR_HK_PAUSE, 0, VK_F10);
    RegisterHotKey(g_ui.main_s.hwnd, FR_HK_SCREENSHOT, 0, VK_F12);
    SetTimer(g_ui.main_s.hwnd, TIMER_UI, 100, NULL); // 10 Hz for smooth VU meters & responsive countdown

    fr_rec_set_notify_hwnd(g_ui.main_s.hwnd);
    g_ui.initialized = 1;
    ev_push(FR_EV_PAINT, 0, 0, 0, 0);
    return 1;
}

void fr_ui_shutdown(void) {
    if (!g_ui.initialized) return;
    fr_compress_cancel();
    fr_rec_stop_async();
    fr_rec_wait_idle(5000);
    fr_rec_set_notify_hwnd(NULL);

    if (g_ui.tray_added) {
        NOTIFYICONDATAW nid = {0};
        nid.cbSize = sizeof(nid);
        nid.hWnd = g_ui.main_s.hwnd;
        nid.uID = 1;
        Shell_NotifyIconW(NIM_DELETE, &nid);
        g_ui.tray_added = 0;
    }
    if (g_ui.main_s.hwnd) {
        KillTimer(g_ui.main_s.hwnd, TIMER_UI);
        UnregisterHotKey(g_ui.main_s.hwnd, FR_HK_RECORD);
        UnregisterHotKey(g_ui.main_s.hwnd, FR_HK_PAUSE);
        UnregisterHotKey(g_ui.main_s.hwnd, FR_HK_SCREENSHOT);
    }
    if (g_ui.popup_s.hwnd) DestroyWindow(g_ui.popup_s.hwnd);
    if (g_ui.overlay_hwnd) DestroyWindow(g_ui.overlay_hwnd);
    if (g_ui.icon_idle) DestroyIcon(g_ui.icon_idle);
    if (g_ui.icon_rec) DestroyIcon(g_ui.icon_rec);
    if (g_ui.icon_pause) DestroyIcon(g_ui.icon_pause);

    surface_free_backbuffer(&g_ui.main_s);
    surface_free_backbuffer(&g_ui.popup_s);
    if (g_ui.preview_d2d_bmp) g_ui.preview_d2d_bmp->lpVtbl->Release(g_ui.preview_d2d_bmp);
    if (g_ui.prev_dc) {
        if (g_ui.prev_old) SelectObject(g_ui.prev_dc, g_ui.prev_old);
        if (g_ui.prev_dib) DeleteObject(g_ui.prev_dib);
        DeleteDC(g_ui.prev_dc);
    }
    if (g_ui.ov_dc) {
        if (g_ui.ov_old) SelectObject(g_ui.ov_dc, g_ui.ov_old);
        if (g_ui.ov_bmp) DeleteObject(g_ui.ov_bmp);
        DeleteDC(g_ui.ov_dc);
    }
    for (int i = 0; i < TF_COUNT; ++i) {
        if (g_ui.tf[i]) g_ui.tf[i]->lpVtbl->Release(g_ui.tf[i]);
    }
    if (g_ui.main_s.brush) g_ui.main_s.brush->lpVtbl->Release(g_ui.main_s.brush);
    if (g_ui.popup_s.brush) g_ui.popup_s.brush->lpVtbl->Release(g_ui.popup_s.brush);
    if (g_ui.overlay_brush) g_ui.overlay_brush->lpVtbl->Release(g_ui.overlay_brush);
    if (g_ui.main_s.rt) g_ui.main_s.rt->lpVtbl->Release(g_ui.main_s.rt);
    if (g_ui.popup_s.rt) g_ui.popup_s.rt->lpVtbl->Release(g_ui.popup_s.rt);
    if (g_ui.overlay_rt) g_ui.overlay_rt->lpVtbl->Release(g_ui.overlay_rt);
    if (g_ui.dw) g_ui.dw->lpVtbl->Release(g_ui.dw);
    if (g_ui.d2d) g_ui.d2d->lpVtbl->Release(g_ui.d2d);
    if (SUCCEEDED(g_ui.com_hr)) CoUninitialize();
    g_ui.initialized = 0;
}

int32_t fr_ui_poll_event(FrUiEvent* out_ev) {
    if (ev_pop(out_ev)) return 1;
    if (g_ui.quit_flag) {
        out_ev->kind = FR_EV_QUIT;
        return 0;
    }
    MSG msg;
    while (ev_pop(out_ev) == 0) {
        BOOL r = GetMessageW(&msg, NULL, 0, 0);
        if (r <= 0) {
            out_ev->kind = FR_EV_QUIT;
            return 0;
        }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
        if (ev_pop(out_ev)) return 1;
    }
    return 1;
}

void fr_ui_invalidate(int32_t target) {
    HWND h = (target == FR_RT_POPUP) ? g_ui.popup_s.hwnd : g_ui.main_s.hwnd;
    if (h) InvalidateRect(h, NULL, FALSE);
}

void fr_ui_set_cursor(int32_t hand) {
    g_ui.use_hand_cursor = hand ? 1 : 0;
    SetCursor(hand ? g_ui.cur_hand : g_ui.cur_arrow);
}

void fr_ui_show_main(int32_t show_mode) {
    if (!g_ui.main_s.hwnd) return;
    if (show_mode == 0) {
        ShowWindow(g_ui.main_s.hwnd, SW_HIDE);
    } else if (show_mode == 1) {
        ShowWindow(g_ui.main_s.hwnd, SW_RESTORE);
        ShowWindow(g_ui.main_s.hwnd, SW_SHOW);
        SetForegroundWindow(g_ui.main_s.hwnd);
    } else {
        if (IsWindowVisible(g_ui.main_s.hwnd)) ShowWindow(g_ui.main_s.hwnd, SW_HIDE);
        else {
            ShowWindow(g_ui.main_s.hwnd, SW_RESTORE);
            ShowWindow(g_ui.main_s.hwnd, SW_SHOW);
            SetForegroundWindow(g_ui.main_s.hwnd);
        }
    }
}

void fr_ui_destroy_main(void) {
    if (g_ui.main_s.hwnd) DestroyWindow(g_ui.main_s.hwnd);
}

void fr_ui_toggle_fullscreen(void) {
    HWND hwnd = g_ui.main_s.hwnd;
    if (!hwnd) return;
    if (!g_ui.is_fullscreen) {
        g_ui.saved_placement.length = sizeof(WINDOWPLACEMENT);
        GetWindowPlacement(hwnd, &g_ui.saved_placement);
        g_ui.saved_style = (DWORD)GetWindowLongPtrW(hwnd, GWL_STYLE);
        g_ui.saved_ex_style = (DWORD)GetWindowLongPtrW(hwnd, GWL_EXSTYLE);

        MONITORINFO mi = { sizeof(mi) };
        GetMonitorInfoW(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &mi);
        DWORD new_style = (g_ui.saved_style & ~(DWORD)WS_OVERLAPPEDWINDOW) | WS_POPUP | WS_VISIBLE;
        SetWindowLongPtrW(hwnd, GWL_STYLE, (LONG_PTR)new_style);
        g_ui.is_fullscreen = 1;
        SetWindowPos(
            hwnd, HWND_TOP,
            mi.rcMonitor.left, mi.rcMonitor.top,
            mi.rcMonitor.right - mi.rcMonitor.left,
            mi.rcMonitor.bottom - mi.rcMonitor.top,
            SWP_NOOWNERZORDER | SWP_FRAMECHANGED | SWP_SHOWWINDOW
        );
    } else {
        g_ui.is_fullscreen = 0;
        SetWindowLongPtrW(hwnd, GWL_STYLE, (LONG_PTR)g_ui.saved_style);
        SetWindowLongPtrW(hwnd, GWL_EXSTYLE, (LONG_PTR)g_ui.saved_ex_style);
        SetWindowPlacement(hwnd, &g_ui.saved_placement);
        SetWindowPos(hwnd, NULL, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
    }
    RECT cr;
    if (GetClientRect(hwnd, &cr)) {
        g_ui.client_w_dip = (float)(cr.right - cr.left) / g_ui.scale;
        g_ui.client_h_dip = (float)(cr.bottom - cr.top) / g_ui.scale;
        ev_push(FR_EV_RESIZE, g_ui.is_fullscreen, 0, g_ui.client_w_dip, g_ui.client_h_dip);
    }
}

int32_t fr_ui_is_fullscreen(void) {
    return g_ui.is_fullscreen;
}

void fr_ui_set_exclude_from_capture(int32_t exclude) {
    if (g_ui.main_s.hwnd) {
        SetWindowDisplayAffinity(g_ui.main_s.hwnd, exclude ? WDA_EXCLUDEFROMCAPTURE : WDA_NONE);
    }
}

void fr_ui_get_client_size(float* out_w, float* out_h) {
    if (out_w) *out_w = g_ui.client_w_dip;
    if (out_h) *out_h = g_ui.client_h_dip;
}

void fr_ui_set_client_size(float width_dip, float height_dip) {
    HWND hwnd = g_ui.main_s.hwnd;
    if (!hwnd || g_ui.is_fullscreen || IsZoomed(hwnd)) return;
    RECT wr = { 0, 0, (LONG)llround(width_dip * g_ui.scale), (LONG)llround(height_dip * g_ui.scale) };
    AdjustWindowRectExForDpi(&wr, WS_OVERLAPPEDWINDOW, FALSE, 0, g_ui.dpi ? g_ui.dpi : 96);
    int ww = wr.right - wr.left;
    int wh = wr.bottom - wr.top;
    RECT cur;
    GetWindowRect(hwnd, &cur);
    int cx = (cur.left + cur.right - ww) / 2;
    int cy = (cur.top + cur.bottom - wh) / 2;
    MONITORINFO mi = { sizeof(mi) };
    GetMonitorInfoW(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &mi);
    if (ww > mi.rcWork.right - mi.rcWork.left) ww = mi.rcWork.right - mi.rcWork.left;
    if (wh > mi.rcWork.bottom - mi.rcWork.top) wh = mi.rcWork.bottom - mi.rcWork.top;
    if (cx + ww > mi.rcWork.right) cx = mi.rcWork.right - ww;
    if (cy + wh > mi.rcWork.bottom) cy = mi.rcWork.bottom - wh;
    if (cx < mi.rcWork.left) cx = mi.rcWork.left;
    if (cy < mi.rcWork.top) cy = mi.rcWork.top;
    SetWindowPos(hwnd, NULL, cx, cy, ww, wh, SWP_NOZORDER | SWP_NOACTIVATE);
}

void fr_ui_popup_open(float anchor_left, float anchor_top, float anchor_bottom, float w_dip, float h_dip) {
    if (!g_ui.popup_s.hwnd || !g_ui.main_s.hwnd) return;
    int pw = (int)llround(w_dip * g_ui.scale);
    int ph = (int)llround(h_dip * g_ui.scale);
    POINT pt = { (LONG)llround(anchor_left * g_ui.scale), (LONG)llround((anchor_bottom + 4.0f) * g_ui.scale) };
    ClientToScreen(g_ui.main_s.hwnd, &pt);

    MONITORINFO mi = { sizeof(mi) };
    GetMonitorInfoW(MonitorFromWindow(g_ui.main_s.hwnd, MONITOR_DEFAULTTONEAREST), &mi);
    if (pt.x + pw > mi.rcMonitor.right - 8) pt.x = (mi.rcMonitor.right - pw - 8) > mi.rcMonitor.left + 8 ? (mi.rcMonitor.right - pw - 8) : mi.rcMonitor.left + 8;
    if (pt.y + ph > mi.rcMonitor.bottom - 12) {
        POINT tpt = { (LONG)llround(anchor_left * g_ui.scale), (LONG)llround((anchor_top - 4.0f) * g_ui.scale) };
        ClientToScreen(g_ui.main_s.hwnd, &tpt);
        pt.y = (tpt.y - ph) > mi.rcMonitor.top + 8 ? (tpt.y - ph) : mi.rcMonitor.top + 8;
    }
    SetWindowPos(g_ui.popup_s.hwnd, HWND_TOPMOST, pt.x, pt.y, pw, ph, SWP_SHOWWINDOW);
    SetFocus(g_ui.popup_s.hwnd);
    ev_push(FR_EV_POPUP_PAINT, 0, 0, 0, 0);
}

void fr_ui_popup_close(void) {
    if (g_ui.popup_s.hwnd) ShowWindow(g_ui.popup_s.hwnd, SW_HIDE);
}

void fr_ui_set_language(int32_t is_en) {
    int en = is_en ? 1 : 0;
    g_ui.lang_en = en;
    fr_rec_set_language(en);
}

void fr_ui_update_tray(int32_t mode, const uint8_t* tip, size_t tip_len) {
    g_ui.tray_mode = mode;
    if (!g_ui.tray_added) return;
    NOTIFYICONDATAW nid = {0};
    nid.cbSize = sizeof(nid);
    nid.hWnd = g_ui.main_s.hwnd;
    nid.uID = 1;
    nid.uFlags = NIF_ICON | NIF_TIP;
    nid.hIcon = (mode == 1) ? g_ui.icon_rec : (mode == 2 ? g_ui.icon_pause : g_ui.icon_idle);
    u8_to_w(tip, tip_len, nid.szTip, 128);
    Shell_NotifyIconW(NIM_MODIFY, &nid);
}

void fr_ui_update_overlay(int32_t visible, int32_t paused, int32_t blink_on, const uint8_t* label, size_t label_len) {
    if (!g_ui.overlay_hwnd) return;
    if (!visible) {
        ShowWindow(g_ui.overlay_hwnd, SW_HIDE);
        return;
    }
    if (!g_ui.overlay_rt || !g_ui.overlay_brush || !g_ui.ov_dc) return;

    RECT bind_rc = { 0, 0, g_ui.ov_w, g_ui.ov_h };
    if (SUCCEEDED(g_ui.overlay_rt->lpVtbl->BindDC(g_ui.overlay_rt, g_ui.ov_dc, &bind_rc))) {
        g_ui.overlay_rt->lpVtbl->BeginDraw(g_ui.overlay_rt);
        D2D1_COLOR_F transparent = {0, 0, 0, 0};
        g_ui.overlay_rt->lpVtbl->Clear(g_ui.overlay_rt, &transparent);

        D2D1_ROUNDED_RECT pr = { { 1.0f, 1.0f, (float)PILL_W - 1.0f, (float)PILL_H - 1.0f }, 16.0f, 16.0f };
        D2D1_COLOR_F bg = make_color(0x0D0D10, 0.92f);
        g_ui.overlay_brush->lpVtbl->SetColor(g_ui.overlay_brush, &bg);
        g_ui.overlay_rt->lpVtbl->FillRoundedRectangle(g_ui.overlay_rt, &pr, g_ui.overlay_brush);

        D2D1_COLOR_F brd = make_color(0x3F3F46, 0.78f);
        g_ui.overlay_brush->lpVtbl->SetColor(g_ui.overlay_brush, &brd);
        g_ui.overlay_rt->lpVtbl->DrawRoundedRectangle(g_ui.overlay_rt, &pr, g_ui.overlay_brush, 1.0f, NULL);

        D2D1_COLOR_F dot = make_color(paused ? 0xFFCA76 : 0xFF354F, (paused || blink_on) ? 1.0f : 0.35f);
        g_ui.overlay_brush->lpVtbl->SetColor(g_ui.overlay_brush, &dot);
        D2D1_ELLIPSE el = { { 18.0f, 17.0f }, 4.5f, 4.5f };
        g_ui.overlay_rt->lpVtbl->FillEllipse(g_ui.overlay_rt, &el, g_ui.overlay_brush);

        wchar_t wlbl[128];
        int wlen = u8_to_w(label, label_len, wlbl, 128);
        if (wlen > 0 && g_ui.tf[FR_TF_PILL_TEXT]) {
            D2D1_COLOR_F fg = make_color(0xF4F4F5, 1.0f);
            g_ui.overlay_brush->lpVtbl->SetColor(g_ui.overlay_brush, &fg);
            D2D1_RECT_F tr = { 30.0f, 0.0f, (float)PILL_W - 8.0f, (float)PILL_H };
            g_ui.overlay_rt->lpVtbl->DrawText(
                g_ui.overlay_rt, wlbl, (UINT32)wlen,
                g_ui.tf[FR_TF_PILL_TEXT],
                &tr, g_ui.overlay_brush,
                D2D1_DRAW_TEXT_OPTIONS_CLIP, DWRITE_MEASURING_MODE_NATURAL
            );
        }
        g_ui.overlay_rt->lpVtbl->EndDraw(g_ui.overlay_rt, NULL, NULL);
    }

    HDC sdc = GetDC(NULL);
    POINT dst = { 20, 20 }, src = { 0, 0 };
    SIZE sz = { g_ui.ov_w, g_ui.ov_h };
    BLENDFUNCTION bf = { AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
    UpdateLayeredWindow(g_ui.overlay_hwnd, sdc, &dst, &sz, g_ui.ov_dc, &src, 0, &bf, ULW_ALPHA);
    ReleaseDC(NULL, sdc);
    ShowWindow(g_ui.overlay_hwnd, SW_SHOWNOACTIVATE);
    SetWindowPos(g_ui.overlay_hwnd, HWND_TOPMOST, 20, 20, g_ui.ov_w, g_ui.ov_h, SWP_NOACTIVATE | SWP_SHOWWINDOW | SWP_NOMOVE | SWP_NOSIZE);
}

// ---- Direct2D Drawing Primitives ----

static RtSurface* get_surf(int32_t target) {
    return (target == FR_RT_POPUP) ? &g_ui.popup_s : &g_ui.main_s;
}

int32_t fr_d2d_begin(int32_t target) {
    RtSurface* s = get_surf(target);
    if (!s->hwnd || !s->rt || !s->brush) return 0;
    if (target == FR_RT_MAIN && (!IsWindowVisible(s->hwnd) || IsIconic(s->hwnd))) return 0;
    RECT rc;
    if (!GetClientRect(s->hwnd, &rc)) return 0;
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;
    if (w < 1 || h < 1) return 0;
    HDC wdc = GetDC(s->hwnd);
    if (!wdc) return 0;
    int ok = surface_ensure_backbuffer(s, wdc, w, h);
    ReleaseDC(s->hwnd, wdc);
    if (!ok) return 0;

    RECT bind_rc = { 0, 0, w, h };
    s->rt->lpVtbl->SetDpi(s->rt, (float)g_ui.dpi, (float)g_ui.dpi);
    if (FAILED(s->rt->lpVtbl->BindDC(s->rt, s->mem_dc, &bind_rc))) return 0;
    s->rt->lpVtbl->BeginDraw(s->rt);
    s->drawing = 1;
    return 1;
}

void fr_d2d_end(int32_t target) {
    RtSurface* s = get_surf(target);
    if (!s->drawing) return;
    s->rt->lpVtbl->EndDraw(s->rt, NULL, NULL);
    s->drawing = 0;
    HDC wdc = GetDC(s->hwnd);
    if (wdc && s->mem_dc) {
        BitBlt(wdc, 0, 0, s->buf_w, s->buf_h, s->mem_dc, 0, 0, SRCCOPY);
        ReleaseDC(s->hwnd, wdc);
    }
}

void fr_d2d_clear(int32_t target, uint32_t hex_rgb, float alpha) {
    RtSurface* s = get_surf(target);
    if (!s->drawing) return;
    D2D1_COLOR_F c = make_color(hex_rgb, alpha);
    s->rt->lpVtbl->Clear(s->rt, &c);
}

void fr_d2d_fill_rect(int32_t target, float x, float y, float w, float h, uint32_t hex_rgb, float alpha) {
    RtSurface* s = get_surf(target);
    if (!s->drawing) return;
    D2D1_COLOR_F c = make_color(hex_rgb, alpha);
    s->brush->lpVtbl->SetColor(s->brush, &c);
    D2D1_RECT_F rc = { x, y, x + w, y + h };
    s->rt->lpVtbl->FillRectangle(s->rt, &rc, s->brush);
}

void fr_d2d_fill_rr(int32_t target, float x, float y, float w, float h, float rad, uint32_t hex_rgb, float alpha) {
    RtSurface* s = get_surf(target);
    if (!s->drawing) return;
    D2D1_COLOR_F c = make_color(hex_rgb, alpha);
    s->brush->lpVtbl->SetColor(s->brush, &c);
    D2D1_ROUNDED_RECT rr = { { x, y, x + w, y + h }, rad, rad };
    s->rt->lpVtbl->FillRoundedRectangle(s->rt, &rr, s->brush);
}

void fr_d2d_stroke_rr(int32_t target, float x, float y, float w, float h, float rad, uint32_t hex_rgb, float alpha, float stroke_w) {
    RtSurface* s = get_surf(target);
    if (!s->drawing) return;
    D2D1_COLOR_F c = make_color(hex_rgb, alpha);
    s->brush->lpVtbl->SetColor(s->brush, &c);
    D2D1_ROUNDED_RECT rr = { { x, y, x + w, y + h }, rad, rad };
    s->rt->lpVtbl->DrawRoundedRectangle(s->rt, &rr, s->brush, stroke_w, NULL);
}

void fr_d2d_line(int32_t target, float x0, float y0, float x1, float y1, uint32_t hex_rgb, float alpha, float stroke_w) {
    RtSurface* s = get_surf(target);
    if (!s->drawing) return;
    D2D1_COLOR_F c = make_color(hex_rgb, alpha);
    s->brush->lpVtbl->SetColor(s->brush, &c);
    D2D1_POINT_2F p0 = { x0, y0 }, p1 = { x1, y1 };
    s->rt->lpVtbl->DrawLine(s->rt, p0, p1, s->brush, stroke_w, NULL);
}

void fr_d2d_circle(int32_t target, float cx, float cy, float rad, uint32_t hex_rgb, float alpha) {
    RtSurface* s = get_surf(target);
    if (!s->drawing) return;
    D2D1_COLOR_F c = make_color(hex_rgb, alpha);
    s->brush->lpVtbl->SetColor(s->brush, &c);
    D2D1_ELLIPSE el = { { cx, cy }, rad, rad };
    s->rt->lpVtbl->FillEllipse(s->rt, &el, s->brush);
}

void fr_d2d_circle_stroke(int32_t target, float cx, float cy, float rad, uint32_t hex_rgb, float alpha, float stroke_w) {
    RtSurface* s = get_surf(target);
    if (!s->drawing) return;
    D2D1_COLOR_F c = make_color(hex_rgb, alpha);
    s->brush->lpVtbl->SetColor(s->brush, &c);
    D2D1_ELLIPSE el = { { cx, cy }, rad, rad };
    s->rt->lpVtbl->DrawEllipse(s->rt, &el, s->brush, stroke_w, NULL);
}

void fr_d2d_text(int32_t target, int32_t tf_id, float x, float y, float w, float h, uint32_t hex_rgb, float alpha, const uint8_t* utf8, size_t len) {
    RtSurface* s = get_surf(target);
    if (!s->drawing || tf_id < 0 || tf_id >= TF_COUNT || !g_ui.tf[tf_id]) return;
    wchar_t wbuf[512];
    int wlen = u8_to_w(utf8, len, wbuf, 512);
    if (wlen <= 0) return;
    D2D1_COLOR_F c = make_color(hex_rgb, alpha);
    s->brush->lpVtbl->SetColor(s->brush, &c);
    D2D1_RECT_F rc = { x, y, x + w, y + h };
    s->rt->lpVtbl->DrawText(
        s->rt, wbuf, (UINT32)wlen,
        g_ui.tf[tf_id],
        &rc, s->brush,
        D2D1_DRAW_TEXT_OPTIONS_CLIP, DWRITE_MEASURING_MODE_NATURAL
    );
}

float fr_d2d_measure_text(int32_t tf_id, float max_w, float max_h, const uint8_t* utf8, size_t len) {
    if (!g_ui.dw || tf_id < 0 || tf_id >= TF_COUNT || !g_ui.tf[tf_id]) return 0.0f;
    wchar_t wbuf[512];
    int wlen = u8_to_w(utf8, len, wbuf, 512);
    if (wlen <= 0) return 0.0f;
    FrIDWriteTextLayout* layout = NULL;
    if (FAILED(g_ui.dw->lpVtbl->CreateTextLayout(g_ui.dw, wbuf, (UINT32)wlen, g_ui.tf[tf_id], max_w, max_h, &layout)) || !layout) {
        return 0.0f;
    }
    FrDWriteTextMetrics m;
    ZeroMemory(&m, sizeof(m));
    layout->lpVtbl->GetMetrics(layout, &m);
    layout->lpVtbl->Release(layout);
    return m.width;
}

static void refresh_preview_bitmap(int32_t monitor_idx, int32_t source_kind, const uint8_t* win_hint, size_t win_hint_len) {
    if (!g_ui.prev_dc || !g_ui.prev_bits || !g_ui.preview_d2d_bmp) return;
    if (!IsWindowVisible(g_ui.main_s.hwnd) || IsIconic(g_ui.main_s.hwnd)) return;

    // Clear preview buffer to dark matte
    ZeroMemory(g_ui.prev_bits, PREV_W * PREV_H * 4);
    int captured = 0;
    int sw = 16, sh = 9;

    if (source_kind == 0) {
        RECT mr;
        fr_get_monitor_rect_internal(monitor_idx, &mr);
        sw = mr.right - mr.left;
        sh = mr.bottom - mr.top;
        if (sw > 0 && sh > 0) {
            HDC sdc = GetDC(NULL);
            if (sdc) {
                SetStretchBltMode(g_ui.prev_dc, HALFTONE);
                SetBrushOrgEx(g_ui.prev_dc, 0, 0, NULL);
                StretchBlt(g_ui.prev_dc, 0, 0, PREV_W, PREV_H, sdc, mr.left, mr.top, sw, sh, SRCCOPY);
                ReleaseDC(NULL, sdc);
                captured = 1;
            }
        }
    } else {
        HWND th = (HWND)fr_find_window_by_hint_internal(win_hint, win_hint_len);
        if (th && IsWindow(th) && IsWindowVisible(th) && !IsIconic(th)) {
            RECT wr;
            if (GetWindowRect(th, &wr)) {
                sw = wr.right - wr.left;
                sh = wr.bottom - wr.top;
                if (sw > 16 && sh > 16) {
                    HDC sdc = GetDC(NULL);
                    HDC tmp_dc = CreateCompatibleDC(sdc);
                    HBITMAP tmp_bmp = CreateCompatibleBitmap(sdc, sw, sh);
                    if (tmp_dc && tmp_bmp) {
                        HGDIOBJ old = SelectObject(tmp_dc, tmp_bmp);
                        if (PrintWindow(th, tmp_dc, 2 /*PW_RENDERFULLCONTENT*/)) {
                            SetStretchBltMode(g_ui.prev_dc, HALFTONE);
                            SetBrushOrgEx(g_ui.prev_dc, 0, 0, NULL);
                            StretchBlt(g_ui.prev_dc, 0, 0, PREV_W, PREV_H, tmp_dc, 0, 0, sw, sh, SRCCOPY);
                            captured = 1;
                        }
                        SelectObject(tmp_dc, old);
                    }
                    if (tmp_bmp) DeleteObject(tmp_bmp);
                    if (tmp_dc) DeleteDC(tmp_dc);
                    if (sdc) ReleaseDC(NULL, sdc);
                }
            }
        }
    }

    if (captured) {
        g_ui.prev_src_w = sw;
        g_ui.prev_src_h = sh;
        g_ui.prev_valid = 1;
        D2D1_RECT_U dst_u = { 0, 0, PREV_W, PREV_H };
        g_ui.preview_d2d_bmp->lpVtbl->CopyFromMemory(g_ui.preview_d2d_bmp, &dst_u, g_ui.prev_bits, PREV_W * 4);
    } else {
        g_ui.prev_valid = 0;
    }
}

int32_t fr_d2d_draw_preview(int32_t target, float x, float y, float w, float h, int32_t monitor_idx, int32_t source_kind, const uint8_t* win_hint, size_t win_hint_len, int32_t force_refresh) {
    RtSurface* s = get_surf(target);
    if (!s->drawing || !g_ui.preview_d2d_bmp) return 0;

    // CRITICAL FOR GAMEPLAY FPS: NEVER run GDI GetDC/StretchBlt readbacks during active recording
    // or when BloodRec is occluded behind another window (e.g., fullscreen Fortnite).
    int rec_active = (fr_rec_get_state() != FR_STATE_IDLE);
    if (!rec_active) {
        int is_fg = (GetForegroundWindow() == g_ui.main_s.hwnd);
        ULONGLONG now = GetTickCount64();
        if ((is_fg || force_refresh) && (force_refresh || !g_ui.prev_valid || (now - g_ui.prev_last_tick) >= 350)) {
            g_ui.prev_last_tick = now;
            refresh_preview_bitmap(monitor_idx, source_kind, win_hint, win_hint_len);
        }
    }
    if (!g_ui.prev_valid || g_ui.prev_src_w <= 0 || g_ui.prev_src_h <= 0) return 0;

    // Fit aspect ratio cleanly inside (x, y, w, h)
    float src_ar = (float)g_ui.prev_src_w / (float)g_ui.prev_src_h;
    float box_ar = w / h;
    float dw = w, dh = h;
    if (src_ar > box_ar) {
        dh = w / src_ar;
    } else {
        dw = h * src_ar;
    }
    float ox = x + (w - dw) * 0.5f;
    float oy = y + (h - dh) * 0.5f;
    D2D1_RECT_F dst = { ox, oy, ox + dw, oy + dh };
    D2D1_RECT_F src = { 0.0f, 0.0f, (float)PREV_W, (float)PREV_H };
    s->rt->lpVtbl->DrawBitmap(s->rt, g_ui.preview_d2d_bmp, &dst, 1.0f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR, &src);
    return 1;
}
