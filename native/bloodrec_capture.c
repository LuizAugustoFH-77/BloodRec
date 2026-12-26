#define COBJMACROS
#define CINTERFACE
#define WIN32_LEAN_AND_MEAN
#define INITGUID

#include "bloodrec_win.h"

#include <windows.h>
#include <d3d11_4.h>
#include <dxgi1_2.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <mferror.h>
#include <codecapi.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <functiondiscoverykeys_devpkey.h>
#include <psapi.h>
#include <timeapi.h>
#include <shellapi.h>
#include <shobjidl.h>
#include <dwmapi.h>
#include <wincodec.h>
#include <roapi.h>
#include <winstring.h>
#include <windows.graphics.capture.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#define WM_APP_REC_UPDATE (WM_APP + 25)
#define AUDIO_SAMPLE_RATE 48000
#define AUDIO_CHANNELS    2
#define AUDIO_BITS        16
#define NV12_POOL_LEN     16
#define AUDIO_RING_CAP    (AUDIO_SAMPLE_RATE * 2) // 1s stereo float ring

// Explicit GUID definitions for COM/WinRT interfaces omitted from uuid.lib
const CLSID CLSID_MMDeviceEnumerator =
    { 0xBCDE0395, 0xE52F, 0x467C, { 0x8E, 0x3D, 0xC4, 0x57, 0x92, 0x91, 0x69, 0x2E } };
const IID IID_IMMDeviceEnumerator =
    { 0xA95664D2, 0x9614, 0x4F35, { 0xA7, 0x46, 0xDE, 0x8D, 0xB6, 0x36, 0x17, 0xE6 } };
const IID IID_IAudioClient =
    { 0x1CB9AD4C, 0xDBFA, 0x4C32, { 0xB1, 0x78, 0xC2, 0xF5, 0x68, 0xA7, 0x03, 0xB2 } };
const IID IID_IAudioCaptureClient =
    { 0xC8ADBD64, 0xE71E, 0x48A0, { 0xA4, 0xDE, 0x18, 0x5C, 0x39, 0x5C, 0xD3, 0x17 } };
const IID IID___x_ABI_CWindows_CGraphics_CDirectX_CDirect3D11_CIDirect3DDevice =
    { 0xA37624AB, 0x8D5F, 0x4650, { 0x9D, 0x3E, 0x9E, 0xAE, 0x3D, 0x9B, 0xC6, 0x70 } };
const IID IID___x_ABI_CWindows_CFoundation_CIClosable =
    { 0x30D5A829, 0x7FA4, 0x4026, { 0x83, 0xBB, 0xD7, 0x5B, 0xAE, 0x4E, 0xA9, 0x9E } };
const IID IID___x_ABI_CWindows_CGraphics_CCapture_CIGraphicsCaptureItem =
    { 0x79C3F95B, 0x31F7, 0x4EC2, { 0xA4, 0x64, 0x63, 0x2E, 0xF5, 0xD3, 0x07, 0x60 } };
const IID IID___x_ABI_CWindows_CGraphics_CCapture_CIDirect3D11CaptureFramePoolStatics2 =
    { 0x589B103F, 0x6BBC, 0x5DF5, { 0xA9, 0x91, 0x02, 0xE2, 0x8B, 0x3B, 0x66, 0xD5 } };
const IID IID___x_ABI_CWindows_CGraphics_CCapture_CIGraphicsCaptureSession2 =
    { 0x2C39AE40, 0x7D2E, 0x5044, { 0x80, 0x4E, 0x8B, 0x67, 0x99, 0xD4, 0xCF, 0x9E } };

// ---- UTF-8 / UTF-16 helpers ----

static int utf8_to_wide(const uint8_t* src, size_t src_len, wchar_t* dst, int dst_cap) {
    if (!dst || dst_cap <= 0) return 0;
    dst[0] = L'\0';
    if (!src || src_len == 0) return 0;
    int n = MultiByteToWideChar(CP_UTF8, 0, (const char*)src, (int)src_len, dst, dst_cap - 1);
    if (n < 0) n = 0;
    dst[n] = L'\0';
    return n;
}

static size_t wide_to_utf8(const wchar_t* src, uint8_t* dst, size_t dst_cap) {
    if (!dst || dst_cap == 0) return 0;
    if (!src || !src[0]) { dst[0] = 0; return 0; }
    int n = WideCharToMultiByte(CP_UTF8, 0, src, -1, (char*)dst, (int)dst_cap, NULL, NULL);
    if (n <= 0) { dst[0] = 0; return 0; }
    return (size_t)(n - 1);
}

typedef struct {
    char* data;
    size_t len;
    size_t cap;
} StrBuf;

static void sb_init(StrBuf* sb, size_t cap) {
    sb->data = (char*)malloc(cap);
    sb->len = 0;
    sb->cap = sb->data ? cap : 0;
    if (sb->data) sb->data[0] = 0;
}

static void sb_grow(StrBuf* sb, size_t need) {
    if (sb->len + need + 1 <= sb->cap) return;
    size_t ncap = sb->cap ? sb->cap * 2 : 1024;
    while (ncap < sb->len + need + 1) ncap *= 2;
    char* p = (char*)realloc(sb->data, ncap);
    if (!p) return;
    sb->data = p;
    sb->cap = ncap;
}

static void sb_append(StrBuf* sb, const char* s) {
    if (!s) return;
    size_t n = strlen(s);
    sb_grow(sb, n);
    if (sb->len + n + 1 <= sb->cap) {
        memcpy(sb->data + sb->len, s, n);
        sb->len += n;
        sb->data[sb->len] = 0;
    }
}

static void sb_append_fmt(StrBuf* sb, const char* fmt, ...) {
    char tmp[512];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(tmp, sizeof(tmp), fmt, ap);
    va_end(ap);
    if (n > 0) sb_append(sb, tmp);
}

static void sb_append_json_str(StrBuf* sb, const char* s) {
    sb_append(sb, "\"");
    if (s) {
        for (const unsigned char* p = (const unsigned char*)s; *p; ++p) {
            unsigned char c = *p;
            if (c == '"') sb_append(sb, "\\\"");
            else if (c == '\\') sb_append(sb, "\\\\");
            else if (c == '\b') sb_append(sb, "\\b");
            else if (c == '\f') sb_append(sb, "\\f");
            else if (c == '\n') sb_append(sb, "\\n");
            else if (c == '\r') sb_append(sb, "\\r");
            else if (c == '\t') sb_append(sb, "\\t");
            else if (c < 0x20) sb_append_fmt(sb, "\\u%04x", (unsigned)c);
            else {
                sb_grow(sb, 1);
                if (sb->len + 2 <= sb->cap) {
                    sb->data[sb->len++] = (char)c;
                    sb->data[sb->len] = 0;
                }
            }
        }
    }
    sb_append(sb, "\"");
}

static void sb_append_json_wstr(StrBuf* sb, const wchar_t* ws) {
    uint8_t tmp[1024];
    wide_to_utf8(ws, tmp, sizeof(tmp));
    sb_append_json_str(sb, (const char*)tmp);
}

// ---- System / CLI helpers ----

int32_t fr_attach_console(void) {
    HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD mode = 0;
    if (hOut != NULL && hOut != INVALID_HANDLE_VALUE) {
        DWORD ftype = GetFileType(hOut);
        if (ftype == FILE_TYPE_PIPE || ftype == FILE_TYPE_DISK || GetConsoleMode(hOut, &mode)) {
            return 1;
        }
    }
    if (AttachConsole(ATTACH_PARENT_PROCESS)) {
        SetConsoleOutputCP(CP_UTF8);
        return 1;
    }
    return 0;
}

static void write_std_handle(DWORD std_id, const uint8_t* ptr, size_t len) {
    if (!ptr || len == 0) return;
    HANDLE h = GetStdHandle(std_id);
    if (!h || h == INVALID_HANDLE_VALUE) return;
    DWORD mode = 0;
    if (GetConsoleMode(h, &mode)) {
        int wlen = MultiByteToWideChar(CP_UTF8, 0, (const char*)ptr, (int)len, NULL, 0);
        if (wlen > 0) {
            wchar_t* wbuf = (wchar_t*)malloc((size_t)(wlen + 1) * sizeof(wchar_t));
            if (wbuf) {
                MultiByteToWideChar(CP_UTF8, 0, (const char*)ptr, (int)len, wbuf, wlen);
                DWORD written = 0;
                WriteConsoleW(h, wbuf, (DWORD)wlen, &written, NULL);
                free(wbuf);
                return;
            }
        }
    }
    DWORD written = 0;
    WriteFile(h, ptr, (DWORD)len, &written, NULL);
}

void fr_write_stdout(const uint8_t* ptr, size_t len) {
    write_std_handle(STD_OUTPUT_HANDLE, ptr, len);
}

void fr_write_stderr(const uint8_t* ptr, size_t len) {
    write_std_handle(STD_ERROR_HANDLE, ptr, len);
}

void fr_sleep_ms(uint32_t ms) {
    Sleep(ms);
}

size_t fr_local_timestamp(uint8_t* buf, size_t cap) {
    SYSTEMTIME st;
    GetLocalTime(&st);
    int n = snprintf((char*)buf, cap, "%04u-%02u-%02u_%02u-%02u-%02u",
        st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    return n > 0 ? (size_t)n : 0;
}

double fr_free_space_gb(const uint8_t* path_ptr, size_t path_len) {
    wchar_t wpath[MAX_PATH * 2];
    utf8_to_wide(path_ptr, path_len, wpath, MAX_PATH * 2);
    if (!wpath[0]) return -1.0;
    // Walk up until existing directory
    for (;;) {
        DWORD attr = GetFileAttributesW(wpath);
        if (attr != INVALID_FILE_ATTRIBUTES) break;
        wchar_t* slash = wcsrchr(wpath, L'\\');
        if (!slash) slash = wcsrchr(wpath, L'/');
        if (!slash) break;
        if (slash == wpath + 2 && wpath[1] == L':') {
            slash[1] = L'\0';
            break;
        }
        *slash = L'\0';
    }
    ULARGE_INTEGER avail = {0}, total = {0}, tfree = {0};
    if (GetDiskFreeSpaceExW(wpath, &avail, &total, &tfree)) {
        return (double)avail.QuadPart / (1024.0 * 1024.0 * 1024.0);
    }
    return -1.0;
}

double fr_process_memory_mb(void) {
    PROCESS_MEMORY_COUNTERS pmc;
    ZeroMemory(&pmc, sizeof(pmc));
    pmc.cb = sizeof(pmc);
    if (GetProcessMemoryInfo(GetCurrentProcess(), &pmc, pmc.cb)) {
        return (double)pmc.WorkingSetSize / (1024.0 * 1024.0);
    }
    return 0.0;
}

static double process_cpu_time_secs(void) {
    FILETIME cr, ex, kn, us;
    if (GetProcessTimes(GetCurrentProcess(), &cr, &ex, &kn, &us)) {
        uint64_t k = ((uint64_t)kn.dwHighDateTime << 32) | kn.dwLowDateTime;
        uint64_t u = ((uint64_t)us.dwHighDateTime << 32) | us.dwLowDateTime;
        return (double)(k + u) / 10000000.0;
    }
    return 0.0;
}

static void ensure_dir_recursive_w(const wchar_t* path) {
    wchar_t tmp[MAX_PATH * 2];
    wcsncpy(tmp, path, MAX_PATH * 2 - 1);
    tmp[MAX_PATH * 2 - 1] = 0;
    size_t len = wcslen(tmp);
    for (size_t i = 0; i < len; ++i) {
        if (tmp[i] == L'/') tmp[i] = L'\\';
    }
    for (size_t i = 3; i < len; ++i) {
        if (tmp[i] == L'\\') {
            tmp[i] = 0;
            CreateDirectoryW(tmp, NULL);
            tmp[i] = L'\\';
        }
    }
    CreateDirectoryW(tmp, NULL);
}

int32_t fr_open_folder(const uint8_t* path_ptr, size_t path_len) {
    wchar_t wpath[MAX_PATH * 2];
    utf8_to_wide(path_ptr, path_len, wpath, MAX_PATH * 2);
    if (!wpath[0]) return 0;
    ensure_dir_recursive_w(wpath);
    HINSTANCE res = ShellExecuteW(NULL, L"open", wpath, NULL, NULL, SW_SHOW);
    return ((INT_PTR)res > 32) ? 1 : 0;
}

int32_t fr_open_file(const uint8_t* path_ptr, size_t path_len) {
    wchar_t wpath[MAX_PATH * 2];
    utf8_to_wide(path_ptr, path_len, wpath, MAX_PATH * 2);
    if (!wpath[0]) return 0;
    HINSTANCE res = ShellExecuteW(NULL, L"open", wpath, NULL, NULL, SW_SHOW);
    return ((INT_PTR)res > 32) ? 1 : 0;
}

int fr_get_monitor_rect_internal(int monitor_idx, void* out_rect_ptr) {
    RECT* out_rect = (RECT*)out_rect_ptr;
    out_rect->left = 0; out_rect->top = 0;
    out_rect->right = GetSystemMetrics(SM_CXSCREEN);
    out_rect->bottom = GetSystemMetrics(SM_CYSCREEN);
    IDXGIFactory1* factory = NULL;
    if (FAILED(CreateDXGIFactory1(&IID_IDXGIFactory1, (void**)&factory)) || !factory) return 0;
    int global_idx = 0;
    int found = 0;
    for (UINT ai = 0; !found; ++ai) {
        IDXGIAdapter1* ad = NULL;
        if (FAILED(IDXGIFactory1_EnumAdapters1(factory, ai, &ad)) || !ad) break;
        for (UINT oi = 0; !found; ++oi) {
            IDXGIOutput* out = NULL;
            if (FAILED(IDXGIAdapter1_EnumOutputs(ad, oi, &out)) || !out) break;
            if (global_idx == monitor_idx) {
                DXGI_OUTPUT_DESC od;
                if (SUCCEEDED(IDXGIOutput_GetDesc(out, &od))) {
                    *out_rect = od.DesktopCoordinates;
                    found = 1;
                }
            }
            IDXGIOutput_Release(out);
            global_idx++;
        }
        IDXGIAdapter1_Release(ad);
    }
    IDXGIFactory1_Release(factory);
    return found;
}

int32_t fr_take_screenshot_png(int32_t monitor_idx, const uint8_t* out_path, size_t out_len) {
    wchar_t wpath[MAX_PATH * 2];
    utf8_to_wide(out_path, out_len, wpath, MAX_PATH * 2);
    if (!wpath[0]) return 0;

    HRESULT com_hr = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);

    wchar_t parent[MAX_PATH * 2];
    wcsncpy(parent, wpath, MAX_PATH * 2 - 1);
    parent[MAX_PATH * 2 - 1] = 0;
    wchar_t* slash = wcsrchr(parent, L'\\');
    if (!slash) slash = wcsrchr(parent, L'/');
    if (slash) { *slash = 0; ensure_dir_recursive_w(parent); }

    RECT mr;
    fr_get_monitor_rect_internal(monitor_idx, &mr);
    int w = mr.right - mr.left;
    int h = mr.bottom - mr.top;
    if (w <= 0 || h <= 0) return 0;

    HDC sdc = GetDC(NULL);
    if (!sdc) return 0;
    HDC mdc = CreateCompatibleDC(sdc);
    BITMAPINFO bmi;
    ZeroMemory(&bmi, sizeof(bmi));
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = w;
    bmi.bmiHeader.biHeight = -h;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    void* bits = NULL;
    HBITMAP bmp = CreateDIBSection(mdc, &bmi, DIB_RGB_COLORS, &bits, NULL, 0);
    if (!bmp || !bits) {
        if (bmp) DeleteObject(bmp);
        DeleteDC(mdc);
        ReleaseDC(NULL, sdc);
        return 0;
    }
    HGDIOBJ old = SelectObject(mdc, bmp);
    BitBlt(mdc, 0, 0, w, h, sdc, mr.left, mr.top, SRCCOPY | CAPTUREBLT);

    // Ensure alpha channel is 255 for opaque PNG
    uint8_t* px = (uint8_t*)bits;
    size_t total = (size_t)w * (size_t)h;
    for (size_t i = 0; i < total; ++i) px[i * 4 + 3] = 255;

    int ok = 0;
    IWICImagingFactory* wic = NULL;
    if (SUCCEEDED(CoCreateInstance(&CLSID_WICImagingFactory, NULL, CLSCTX_INPROC_SERVER, &IID_IWICImagingFactory, (void**)&wic)) && wic) {
        IWICStream* stream = NULL;
        if (SUCCEEDED(IWICImagingFactory_CreateStream(wic, &stream)) && stream) {
            if (SUCCEEDED(IWICStream_InitializeFromFilename(stream, wpath, GENERIC_WRITE))) {
                IWICBitmapEncoder* enc = NULL;
                if (SUCCEEDED(IWICImagingFactory_CreateEncoder(wic, &GUID_ContainerFormatPng, NULL, &enc)) && enc) {
                    if (SUCCEEDED(IWICBitmapEncoder_Initialize(enc, (IStream*)stream, WICBitmapEncoderNoCache))) {
                        IWICBitmapFrameEncode* frame = NULL;
                        if (SUCCEEDED(IWICBitmapEncoder_CreateNewFrame(enc, &frame, NULL)) && frame) {
                            if (SUCCEEDED(IWICBitmapFrameEncode_Initialize(frame, NULL))) {
                                IWICBitmapFrameEncode_SetSize(frame, (UINT)w, (UINT)h);
                                WICPixelFormatGUID fmt = GUID_WICPixelFormat32bppBGRA;
                                IWICBitmapFrameEncode_SetPixelFormat(frame, &fmt);
                                if (SUCCEEDED(IWICBitmapFrameEncode_WritePixels(frame, (UINT)h, (UINT)(w * 4), (UINT)(w * h * 4), (BYTE*)bits))) {
                                    if (SUCCEEDED(IWICBitmapFrameEncode_Commit(frame)) && SUCCEEDED(IWICBitmapEncoder_Commit(enc))) {
                                        ok = 1;
                                    }
                                }
                            }
                            IWICBitmapFrameEncode_Release(frame);
                        }
                    }
                    IWICBitmapEncoder_Release(enc);
                }
            }
            IWICStream_Release(stream);
        }
        IWICImagingFactory_Release(wic);
    }

    SelectObject(mdc, old);
    DeleteObject(bmp);
    DeleteDC(mdc);
    ReleaseDC(NULL, sdc);
    if (SUCCEEDED(com_hr)) CoUninitialize();
    return ok;
}

// Main HWND shared with bloodrec_gui.c for folder picker owner & async notifications
static HWND g_notify_hwnd = NULL;
static int32_t g_rec_lang_en = 0;

void fr_rec_set_notify_hwnd(void* hwnd) {
    g_notify_hwnd = (HWND)hwnd;
}

void fr_rec_set_language(int32_t is_en) {
    g_rec_lang_en = is_en ? 1 : 0;
}

size_t fr_pick_folder(uint8_t* out_buf, size_t out_cap) {
    if (!out_buf || out_cap == 0) return 0;
    IFileOpenDialog* dlg = NULL;
    HRESULT hr = CoCreateInstance(&CLSID_FileOpenDialog, NULL, CLSCTX_ALL, &IID_IFileOpenDialog, (void**)&dlg);
    if (FAILED(hr) || !dlg) return 0;
    DWORD opts = 0;
    IFileOpenDialog_GetOptions(dlg, &opts);
    IFileOpenDialog_SetOptions(dlg, opts | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM);
    IFileOpenDialog_SetTitle(dlg, g_rec_lang_en
        ? L"Recording output folder"
        : L"Pasta de sa\x00ED" L"da das grava\x00E7\x00F5" L"es");
    size_t written = 0;
    if (SUCCEEDED(IFileOpenDialog_Show(dlg, g_notify_hwnd))) {
        IShellItem* item = NULL;
        if (SUCCEEDED(IFileOpenDialog_GetResult(dlg, &item)) && item) {
            PWSTR pwsz = NULL;
            if (SUCCEEDED(IShellItem_GetDisplayName(item, SIGDN_FILESYSPATH, &pwsz)) && pwsz) {
                written = wide_to_utf8(pwsz, out_buf, out_cap);
                CoTaskMemFree(pwsz);
            }
            IShellItem_Release(item);
        }
    }
    IFileOpenDialog_Release(dlg);
    return written;
}

// ---- Probe: GPU, Monitors, HW Encoders, Audio Devices, Windows ----

static int check_amf_dll_available(void) {
    HMODULE h = LoadLibraryW(L"amfrt64.dll");
    if (h) { FreeLibrary(h); return 1; }
    return 0;
}

static void append_audio_devices_json(StrBuf* sb, int is_capture) {
    sb_append(sb, "[");
    IMMDeviceEnumerator* en = NULL;
    HRESULT hr = CoCreateInstance(&CLSID_MMDeviceEnumerator, NULL, CLSCTX_ALL, &IID_IMMDeviceEnumerator, (void**)&en);
    if (SUCCEEDED(hr) && en) {
        IMMDeviceCollection* col = NULL;
        hr = IMMDeviceEnumerator_EnumAudioEndpoints(en, is_capture ? eCapture : eRender, DEVICE_STATE_ACTIVE, &col);
        if (SUCCEEDED(hr) && col) {
            UINT count = 0;
            IMMDeviceCollection_GetCount(col, &count);
            int first = 1;
            for (UINT i = 0; i < count; ++i) {
                IMMDevice* dev = NULL;
                if (FAILED(IMMDeviceCollection_Item(col, i, &dev)) || !dev) continue;
                LPWSTR id = NULL;
                if (SUCCEEDED(IMMDevice_GetId(dev, &id)) && id) {
                    wchar_t name[256] = L"Dispositivo de \x00C1" L"udio";
                    IPropertyStore* store = NULL;
                    if (SUCCEEDED(IMMDevice_OpenPropertyStore(dev, STGM_READ, &store)) && store) {
                        PROPVARIANT pv;
                        PropVariantInit(&pv);
                        if (SUCCEEDED(IPropertyStore_GetValue(store, &PKEY_Device_FriendlyName, &pv))) {
                            if (pv.vt == VT_LPWSTR && pv.pwszVal) {
                                wcsncpy(name, pv.pwszVal, 255);
                                name[255] = 0;
                            }
                            PropVariantClear(&pv);
                        }
                        IPropertyStore_Release(store);
                    }
                    if (!first) sb_append(sb, ",");
                    first = 0;
                    sb_append(sb, "{\"id\":");
                    sb_append_json_wstr(sb, id);
                    sb_append(sb, ",\"name\":");
                    sb_append_json_wstr(sb, name);
                    sb_append_fmt(sb, ",\"is_capture\":%s}", is_capture ? "true" : "false");
                    CoTaskMemFree(id);
                }
                IMMDevice_Release(dev);
            }
            IMMDeviceCollection_Release(col);
        }
        IMMDeviceEnumerator_Release(en);
    }
    sb_append(sb, "]");
}

static int has_hw_mft_codec(const GUID* subtype, char* friendly_out, size_t friendly_cap) {
    MFT_REGISTER_TYPE_INFO out_info;
    out_info.guidMajorType = MFMediaType_Video;
    out_info.guidSubtype = *subtype;
    IMFActivate** acts = NULL;
    UINT32 count = 0;
    UINT32 flags = MFT_ENUM_FLAG_HARDWARE | MFT_ENUM_FLAG_ASYNCMFT | MFT_ENUM_FLAG_SORTANDFILTER;
    HRESULT hr = MFTEnumEx(MFT_CATEGORY_VIDEO_ENCODER, flags, NULL, &out_info, &acts, &count);
    int found = 0;
    if (SUCCEEDED(hr) && acts && count > 0) {
        found = 1;
        if (friendly_out && friendly_cap > 0 && acts[0]) {
            LPWSTR wname = NULL;
            UINT32 wlen = 0;
            if (SUCCEEDED(IMFActivate_GetAllocatedString(acts[0], &MFT_FRIENDLY_NAME_Attribute, &wname, &wlen)) && wname) {
                wide_to_utf8(wname, (uint8_t*)friendly_out, friendly_cap);
                CoTaskMemFree(wname);
            }
        }
        for (UINT32 i = 0; i < count; ++i) {
            if (acts[i]) IMFActivate_Release(acts[i]);
        }
        CoTaskMemFree(acts);
    }
    return found;
}

size_t fr_probe_json(uint8_t* buf, size_t cap) {
    HRESULT com_hr = CoInitializeEx(NULL, COINIT_MULTITHREADED);
    HRESULT mf_hr = MFStartup(MF_VERSION, 0);

    StrBuf sb;
    sb_init(&sb, 4096);

    wchar_t gpu_name[256] = L"GPU Desconhecida";
    StrBuf mon_sb;
    sb_init(&mon_sb, 1024);
    sb_append(&mon_sb, "[");

    IDXGIFactory1* factory = NULL;
    if (SUCCEEDED(CreateDXGIFactory1(&IID_IDXGIFactory1, (void**)&factory)) && factory) {
        UINT a_idx = 0;
        int global_idx = 0;
        int first_mon = 1;
        for (;;) {
            IDXGIAdapter1* adapter = NULL;
            if (FAILED(IDXGIFactory1_EnumAdapters1(factory, a_idx++, &adapter)) || !adapter) break;
            DXGI_ADAPTER_DESC1 adesc;
            ZeroMemory(&adesc, sizeof(adesc));
            IDXGIAdapter1_GetDesc1(adapter, &adesc);
            if (a_idx == 1 && adesc.Description[0]) {
                wcsncpy(gpu_name, adesc.Description, 255);
                gpu_name[255] = 0;
            }
            UINT o_idx = 0;
            for (;;) {
                IDXGIOutput* output = NULL;
                if (FAILED(IDXGIAdapter1_EnumOutputs(adapter, o_idx++, &output)) || !output) break;
                DXGI_OUTPUT_DESC odesc;
                ZeroMemory(&odesc, sizeof(odesc));
                if (SUCCEEDED(IDXGIOutput_GetDesc(output, &odesc))) {
                    if (first_mon && adesc.Description[0]) {
                        wcsncpy(gpu_name, adesc.Description, 255);
                        gpu_name[255] = 0;
                    }
                    if (!first_mon) sb_append(&mon_sb, ",");
                    first_mon = 0;
                    int w = odesc.DesktopCoordinates.right - odesc.DesktopCoordinates.left;
                    int h = odesc.DesktopCoordinates.bottom - odesc.DesktopCoordinates.top;
                    if (w < 0) w = 0;
                    if (h < 0) h = 0;
                    sb_append_fmt(&mon_sb, "{\"index\":%d,\"adapter_name\":", global_idx);
                    sb_append_json_wstr(&mon_sb, adesc.Description);
                    sb_append(&mon_sb, ",\"device_name\":");
                    sb_append_json_wstr(&mon_sb, odesc.DeviceName);
                    sb_append_fmt(&mon_sb, ",\"width\":%d,\"height\":%d,\"left\":%ld,\"top\":%ld}",
                        w, h, odesc.DesktopCoordinates.left, odesc.DesktopCoordinates.top);
                    global_idx++;
                }
                IDXGIOutput_Release(output);
            }
            IDXGIAdapter1_Release(adapter);
        }
        IDXGIFactory1_Release(factory);
    }
    sb_append(&mon_sb, "]");

    int has_amf = check_amf_dll_available();
    char hevc_name[128] = "";
    char h264_name[128] = "";
    int has_hevc = has_hw_mft_codec(&MFVideoFormat_HEVC, hevc_name, sizeof(hevc_name));
    int has_h264 = has_hw_mft_codec(&MFVideoFormat_H264, h264_name, sizeof(h264_name));
    if (has_amf) {
        if (!hevc_name[0]) strcpy(hevc_name, "AMF HEVC HW");
        if (!h264_name[0]) strcpy(h264_name, "AMF H.264 HW");
        has_hevc = 1;
        has_h264 = 1;
    }

    sb_append(&sb, "{\"gpu_name\":");
    sb_append_json_wstr(&sb, gpu_name);
    sb_append(&sb, ",\"monitors\":");
    sb_append(&sb, mon_sb.data ? mon_sb.data : "[]");
    sb_append_fmt(&sb, ",\"has_amf\":%s,\"has_hevc_hw\":%s,\"has_h264_hw\":%s",
        has_amf ? "true" : "false",
        has_hevc ? "true" : "false",
        has_h264 ? "true" : "false");
    sb_append(&sb, ",\"hevc_encoder\":");
    sb_append_json_str(&sb, hevc_name);
    sb_append(&sb, ",\"h264_encoder\":");
    sb_append_json_str(&sb, h264_name);
    sb_append(&sb, ",\"render_devices\":");
    append_audio_devices_json(&sb, 0);
    sb_append(&sb, ",\"capture_devices\":");
    append_audio_devices_json(&sb, 1);
    sb_append(&sb, "}");

    size_t out_len = 0;
    if (sb.data && buf && cap > 0) {
        out_len = sb.len < cap - 1 ? sb.len : cap - 1;
        memcpy(buf, sb.data, out_len);
        buf[out_len] = 0;
    }
    free(mon_sb.data);
    free(sb.data);

    if (SUCCEEDED(mf_hr)) MFShutdown();
    if (SUCCEEDED(com_hr)) CoUninitialize();
    return out_len;
}

typedef struct {
    HWND hwnd;
    wchar_t title[256];
    int width;
    int height;
    int is_fortnite;
} WinEntry;

typedef struct {
    WinEntry items[128];
    int count;
} WinList;

static int wstr_contains_ci(const wchar_t* hay, const wchar_t* needle) {
    if (!needle || !needle[0]) return 1;
    if (!hay || !hay[0]) return 0;
    wchar_t h[256], n[256];
    wcsncpy(h, hay, 255); h[255] = 0;
    wcsncpy(n, needle, 255); n[255] = 0;
    CharLowerW(h);
    CharLowerW(n);
    return wcsstr(h, n) != NULL;
}

static BOOL CALLBACK enum_windows_cb(HWND hwnd, LPARAM lp) {
    WinList* wl = (WinList*)lp;
    if (wl->count >= 128) return FALSE;
    if (!IsWindowVisible(hwnd) || IsIconic(hwnd)) return TRUE;
    if (GetWindow(hwnd, GW_OWNER) != NULL) return TRUE;
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (pid == GetCurrentProcessId()) return TRUE; // Never list/capture ourselves!
    // Skip Windows 11 DWM cloaked/background UWP windows (e.g. TextInputHost / Settings suspended)
    DWORD cloaked = 0;
    if (SUCCEEDED(DwmGetWindowAttribute(hwnd, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) && cloaked != 0) {
        return TRUE;
    }
    int len = GetWindowTextLengthW(hwnd);
    if (len <= 0) return TRUE;
    wchar_t title[256];
    int r = GetWindowTextW(hwnd, title, 255);
    if (r <= 0) return TRUE;
    title[r] = 0;
    if (wcscmp(title, L"Program Manager") == 0 || wcscmp(title, L"BloodRec") == 0) return TRUE;
    RECT rc;
    if (!GetWindowRect(hwnd, &rc)) return TRUE;
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;
    if (w < 200 || h < 120) return TRUE;

    WinEntry* e = &wl->items[wl->count++];
    e->hwnd = hwnd;
    wcsncpy(e->title, title, 255);
    e->title[255] = 0;
    e->width = w;
    e->height = h;
    e->is_fortnite = wstr_contains_ci(title, L"fortnite");
    return TRUE;
}

static int cmp_win_entry(const void* a, const void* b) {
    const WinEntry* wa = (const WinEntry*)a;
    const WinEntry* wb = (const WinEntry*)b;
    if (wa->is_fortnite != wb->is_fortnite) return wb->is_fortnite - wa->is_fortnite;
    return _wcsicmp(wa->title, wb->title);
}

static void collect_windows(WinList* wl) {
    wl->count = 0;
    EnumWindows(enum_windows_cb, (LPARAM)wl);
    if (wl->count > 1) qsort(wl->items, (size_t)wl->count, sizeof(WinEntry), cmp_win_entry);
}

size_t fr_list_windows_json(uint8_t* buf, size_t cap) {
    WinList wl;
    collect_windows(&wl);
    StrBuf sb;
    sb_init(&sb, 4096);
    sb_append(&sb, "[");
    for (int i = 0; i < wl.count; ++i) {
        if (i > 0) sb_append(&sb, ",");
        sb_append(&sb, "{\"title\":");
        sb_append_json_wstr(&sb, wl.items[i].title);
        sb_append_fmt(&sb, ",\"width\":%d,\"height\":%d,\"is_fortnite\":%s}",
            wl.items[i].width, wl.items[i].height,
            wl.items[i].is_fortnite ? "true" : "false");
    }
    sb_append(&sb, "]");
    size_t out_len = 0;
    if (sb.data && buf && cap > 0) {
        out_len = sb.len < cap - 1 ? sb.len : cap - 1;
        memcpy(buf, sb.data, out_len);
        buf[out_len] = 0;
    }
    free(sb.data);
    return out_len;
}

// ============================================================================
// AMD AMF Direct Runtime Interface (C ABI, LockDX11-synchronized, crash-safe)
// ============================================================================

typedef int32_t AMF_RESULT;
#define AMF_OK         0
#define AMF_EOF        23
#define AMF_REPEAT     24
#define AMF_INPUT_FULL 25
#define AMF_DX11_0     110
#define AMF_SURFACE_NV12 1

#define AMF_VARIANT_EMPTY     0
#define AMF_VARIANT_BOOL      1
#define AMF_VARIANT_INT64     2
#define AMF_VARIANT_SIZE      5
#define AMF_VARIANT_RATE      7
#define AMF_VARIANT_INTERFACE 12

typedef struct {
    uint32_t data1;
    uint16_t data2;
    uint16_t data3;
    uint8_t  data4[8];
} AmfGuid;

static const AmfGuid IID_AMF_BUFFER = {
    0xb04b7248, 0xb6f0, 0x4321,
    { 0xb6, 0x91, 0xba, 0xa4, 0x74, 0x0f, 0x9f, 0xcb }
};

typedef struct { int32_t width; int32_t height; } AmfSize;
typedef struct { uint32_t num; uint32_t den; } AmfRate;

typedef struct {
    int32_t type;
    int32_t _pad;
    union {
        uint8_t  bool_val;
        int64_t  int64_val;
        AmfSize  size_val;
        AmfRate  rate_val;
        void*    iface_val;
        uint8_t  raw[16];
    } val;
} AmfVariant;

static AmfVariant amf_v_empty(void) { AmfVariant v; ZeroMemory(&v, sizeof(v)); return v; }
static AmfVariant amf_v_bool(int b) { AmfVariant v = amf_v_empty(); v.type = AMF_VARIANT_BOOL; v.val.bool_val = b ? 1 : 0; return v; }
static AmfVariant amf_v_i64(int64_t x) { AmfVariant v = amf_v_empty(); v.type = AMF_VARIANT_INT64; v.val.int64_val = x; return v; }
static AmfVariant amf_v_size(int32_t w, int32_t h) { AmfVariant v = amf_v_empty(); v.type = AMF_VARIANT_SIZE; v.val.size_val.width = w; v.val.size_val.height = h; return v; }
static AmfVariant amf_v_rate(uint32_t n, uint32_t d) { AmfVariant v = amf_v_empty(); v.type = AMF_VARIANT_RATE; v.val.rate_val.num = n; v.val.rate_val.den = d; return v; }

typedef struct AmfFactory AmfFactory;
typedef struct AmfContext AmfContext;
typedef struct AmfComponent AmfComponent;
typedef struct AmfData AmfData;

// AMD AMF AMFSurfaceObserver (pure single-slot vtable, no IUnknown — verified against AMF/core/Surface.h)
typedef struct FrAmfSurfaceObserver FrAmfSurfaceObserver;
typedef struct {
    void (__stdcall *OnSurfaceDataRelease)(FrAmfSurfaceObserver* self, AmfData* surface);
} FrAmfSurfaceObserverVtbl;
struct FrAmfSurfaceObserver {
    const FrAmfSurfaceObserverVtbl* vtbl;
    volatile LONG* in_use_flag;
};

static void __stdcall fr_amf_surface_released(FrAmfSurfaceObserver* self, AmfData* surface) {
    (void)surface;
    if (self && self->in_use_flag) {
        InterlockedExchange(self->in_use_flag, 0);
    }
}

static const FrAmfSurfaceObserverVtbl g_amf_surf_obs_vtbl = {
    fr_amf_surface_released
};

// Session diagnostic logger (RAM-buffered during recording, flushed once at end — zero disk jitter)
typedef struct {
    StrBuf sb;
    int stall_logged;
    int max_stalls;
} SessionLog;

static void slog_init(SessionLog* lg) {
    sb_init(&lg->sb, 16384);
    lg->stall_logged = 0;
    lg->max_stalls = 120;
}

static void slog_line(SessionLog* lg, const char* fmt, ...) {
    char tmp[768];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(tmp, sizeof(tmp), fmt, ap);
    va_end(ap);
    if (n > 0) {
        sb_append(&lg->sb, tmp);
        sb_append(&lg->sb, "\n");
    }
}

static void slog_flush_to_appdata(SessionLog* lg) {
    if (!lg || !lg->sb.data || lg->sb.len == 0) return;
    wchar_t appdata[MAX_PATH * 2];
    DWORD n = GetEnvironmentVariableW(L"APPDATA", appdata, MAX_PATH * 2);
    if (n == 0 || n >= MAX_PATH * 2 - 48) return;
    wchar_t log_dir[MAX_PATH * 2];
    wchar_t log_file[MAX_PATH * 2];
    swprintf(log_dir, MAX_PATH * 2, L"%s\\BloodRec\\logs", appdata);
    ensure_dir_recursive_w(log_dir);
    swprintf(log_file, MAX_PATH * 2, L"%s\\last_session.log", log_dir);
    HANDLE h = CreateFileW(log_file, GENERIC_WRITE, FILE_SHARE_READ, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h != INVALID_HANDLE_VALUE) {
        DWORD wr = 0;
        WriteFile(h, lg->sb.data, (DWORD)lg->sb.len, &wr, NULL);
        CloseHandle(h);
    }
}

static void slog_free(SessionLog* lg) {
    if (lg && lg->sb.data) {
        free(lg->sb.data);
        lg->sb.data = NULL;
    }
}

// Dynamic MMCSS (avrt.dll) thread boost for real-time capture scheduling under heavy 3D games
typedef HANDLE (WINAPI *PFN_AvSetMmThreadCharacteristicsW)(LPCWSTR, LPDWORD);
typedef BOOL (WINAPI *PFN_AvRevertMmThreadCharacteristics)(HANDLE);

typedef struct {
    HMODULE dll;
    HANDLE handle;
    PFN_AvRevertMmThreadCharacteristics pRevert;
    int active;
} MmcssGuard;

static void mmcss_enter(MmcssGuard* g) {
    ZeroMemory(g, sizeof(*g));
    g->dll = LoadLibraryW(L"avrt.dll");
    if (!g->dll) return;
    PFN_AvSetMmThreadCharacteristicsW pSet = (PFN_AvSetMmThreadCharacteristicsW)GetProcAddress(g->dll, "AvSetMmThreadCharacteristicsW");
    g->pRevert = (PFN_AvRevertMmThreadCharacteristics)GetProcAddress(g->dll, "AvRevertMmThreadCharacteristics");
    if (!pSet) return;
    DWORD task_idx = 0;
    g->handle = pSet(L"Capture", &task_idx);
    if (!g->handle) {
        task_idx = 0;
        g->handle = pSet(L"Games", &task_idx);
    }
    g->active = g->handle ? 1 : 0;
}

static void mmcss_leave(MmcssGuard* g) {
    if (g->handle && g->pRevert) {
        g->pRevert(g->handle);
        g->handle = NULL;
    }
    if (g->dll) {
        FreeLibrary(g->dll);
        g->dll = NULL;
    }
    g->active = 0;
}

static double qpc_ms(LARGE_INTEGER t0, LARGE_INTEGER t1, LARGE_INTEGER freq) {
    return (double)(t1.QuadPart - t0.QuadPart) * 1000.0 / (double)freq.QuadPart;
}

typedef struct {
    AMF_RESULT (__stdcall *CreateContext)(AmfFactory*, AmfContext**);
    AMF_RESULT (__stdcall *CreateComponent)(AmfFactory*, AmfContext*, const wchar_t*, AmfComponent**);
    void* _rest[5];
} AmfFactoryVtbl;
struct AmfFactory { const AmfFactoryVtbl* vtbl; };

typedef struct {
    ptrdiff_t (__stdcall *Acquire)(AmfContext*);
    ptrdiff_t (__stdcall *Release)(AmfContext*);
    AMF_RESULT (__stdcall *QueryInterface)(AmfContext*, const AmfGuid*, void**);
    void* _props[10]; // 3..12
    AMF_RESULT (__stdcall *Terminate)(AmfContext*); // 13
    void* _dx9[4]; // 14..17
    AMF_RESULT (__stdcall *InitDX11)(AmfContext*, void*, int32_t); // 18
    void* _get_dx11; // 19
    AMF_RESULT (__stdcall *LockDX11)(AmfContext*); // 20
    AMF_RESULT (__stdcall *UnlockDX11)(AmfContext*); // 21
    void* _others[27]; // 22..48
    AMF_RESULT (__stdcall *CreateSurfaceFromDX11Native)(AmfContext*, void*, AmfData**, void*); // 49
    void* _tail[5]; // 50..54
} AmfContextVtbl;
struct AmfContext { const AmfContextVtbl* vtbl; };

typedef struct {
    ptrdiff_t (__stdcall *Acquire)(AmfComponent*); // 0
    ptrdiff_t (__stdcall *Release)(AmfComponent*); // 1
    AMF_RESULT (__stdcall *QueryInterface)(AmfComponent*, const AmfGuid*, void**); // 2
    AMF_RESULT (__stdcall *SetProperty)(AmfComponent*, const wchar_t*, AmfVariant); // 3
    AMF_RESULT (__stdcall *GetProperty)(AmfComponent*, const wchar_t*, AmfVariant*); // 4
    void* _props_rest[8]; // 5..12
    void* _prop_ex[4];    // 13..16
    AMF_RESULT (__stdcall *Init)(AmfComponent*, int32_t, int32_t, int32_t); // 17
    AMF_RESULT (__stdcall *ReInit)(AmfComponent*, int32_t, int32_t); // 18
    AMF_RESULT (__stdcall *Terminate)(AmfComponent*); // 19
    AMF_RESULT (__stdcall *Drain)(AmfComponent*); // 20
    AMF_RESULT (__stdcall *Flush)(AmfComponent*); // 21
    AMF_RESULT (__stdcall *SubmitInput)(AmfComponent*, AmfData*); // 22
    AMF_RESULT (__stdcall *QueryOutput)(AmfComponent*, AmfData**); // 23
    void* _tail[4]; // 24..27
} AmfComponentVtbl;
struct AmfComponent { const AmfComponentVtbl* vtbl; };

typedef struct {
    ptrdiff_t (__stdcall *Acquire)(AmfData*); // 0
    ptrdiff_t (__stdcall *Release)(AmfData*); // 1
    AMF_RESULT (__stdcall *QueryInterface)(AmfData*, const AmfGuid*, void**); // 2
    AMF_RESULT (__stdcall *SetProperty)(AmfData*, const wchar_t*, AmfVariant); // 3
    AMF_RESULT (__stdcall *GetProperty)(AmfData*, const wchar_t*, AmfVariant*); // 4
    void* _props_rest[8]; // 5..12
    void* _data_head[6];  // 13..18
    void (__stdcall *SetPts)(AmfData*, int64_t); // 19
    int64_t (__stdcall *GetPts)(AmfData*); // 20
    void (__stdcall *SetDuration)(AmfData*, int64_t); // 21
    int64_t (__stdcall *GetDuration)(AmfData*); // 22
    AMF_RESULT (__stdcall *SetSize)(AmfData*, size_t); // 23
    size_t (__stdcall *GetSize)(AmfData*); // 24
    void* (__stdcall *GetNative)(AmfData*); // 25
} AmfDataVtbl;
struct AmfData { const AmfDataVtbl* vtbl; };

typedef AMF_RESULT (__cdecl *PFN_AMFQueryVersion)(uint64_t*);
typedef AMF_RESULT (__cdecl *PFN_AMFInit)(uint64_t, AmfFactory**);

typedef struct {
    HMODULE dll;
    AmfFactory* factory;
    AmfContext* context;
    AmfComponent* component;
    int codec; // 0=HEVC, 1=H264
    uint8_t extradata[512];
    size_t extradata_len;
    int64_t frame_dur_hns;
    char desc[96];
} AmfState;

static void amf_set_prop(AmfComponent* c, const wchar_t* name, AmfVariant val) {
    c->vtbl->SetProperty(c, name, val);
}

static void amf_shutdown_objects(AmfState* a) {
    if (a->component) {
        a->component->vtbl->Terminate(a->component);
        a->component->vtbl->Release(a->component);
        a->component = NULL;
    }
    if (a->context) {
        a->context->vtbl->Terminate(a->context);
        a->context->vtbl->Release(a->context);
        a->context = NULL;
    }
    a->factory = NULL;
}

static void amf_unload_dll(AmfState* a) {
    if (a->dll) {
        FreeLibrary(a->dll);
        a->dll = NULL;
    }
}

static int amf_init(AmfState* a, ID3D11Device* dev, const FrRecConfig* cfg, char* err, size_t err_cap) {
    ZeroMemory(a, sizeof(*a));
    a->codec = cfg->codec;
    a->frame_dur_hns = 10000000LL / (cfg->fps > 0 ? cfg->fps : 60);

    a->dll = LoadLibraryW(L"amfrt64.dll");
    if (!a->dll) {
        snprintf(err, err_cap, "amfrt64.dll indisponivel");
        return 0;
    }
    PFN_AMFQueryVersion pQV = (PFN_AMFQueryVersion)GetProcAddress(a->dll, "AMFQueryVersion");
    PFN_AMFInit pInit = (PFN_AMFInit)GetProcAddress(a->dll, "AMFInit");
    if (!pQV || !pInit) {
        snprintf(err, err_cap, "Simbolos AMF ausentes");
        amf_unload_dll(a);
        return 0;
    }
    uint64_t ver = 0;
    if (pQV(&ver) != AMF_OK || pInit(ver, &a->factory) != AMF_OK || !a->factory) {
        snprintf(err, err_cap, "AMFInit falhou");
        amf_unload_dll(a);
        return 0;
    }
    if (a->factory->vtbl->CreateContext(a->factory, &a->context) != AMF_OK || !a->context) {
        snprintf(err, err_cap, "AMF CreateContext falhou");
        amf_unload_dll(a);
        return 0;
    }
    if (a->context->vtbl->InitDX11(a->context, (void*)dev, AMF_DX11_0) != AMF_OK) {
        snprintf(err, err_cap, "AMF InitDX11 falhou");
        amf_shutdown_objects(a);
        amf_unload_dll(a);
        return 0;
    }
    const wchar_t* comp_id = (cfg->codec == 0) ? L"AMFVideoEncoderHW_HEVC" : L"AMFVideoEncoderVCE_AVC";
    if (a->factory->vtbl->CreateComponent(a->factory, a->context, comp_id, &a->component) != AMF_OK || !a->component) {
        snprintf(err, err_cap, "AMF CreateComponent falhou");
        amf_shutdown_objects(a);
        amf_unload_dll(a);
        return 0;
    }

    int high_load = (cfg->fps >= 120 || cfg->width > 1920) ? 1 : 0;
    int rc = cfg->rate_control; // 0 = VBR-Peak, 1 = QVBR, 2 = CQP
    int qp = cfg->cqp_qp > 0 ? cfg->cqp_qp : 27;
    if (qp < 10) qp = 10;
    if (qp > 48) qp = 48;
    int qp_i = qp > 10 ? (qp - 1) : 10;
    int qp_p = qp < 50 ? (qp + 1) : 50;

    if (cfg->codec == 0) {
        // Real-time Polaris/RDNA-safe HEVC: TRANSCODING + BALANCED/SPEED, Pre-Analysis OFF, 1 ref frame
        int64_t qpreset = high_load ? 10 : 5; // 10 = SPEED, 5 = BALANCED
        amf_set_prop(a->component, L"HevcUsage", amf_v_i64(0)); // TRANSCODING (zero lookahead stall)
        amf_set_prop(a->component, L"HevcProfile", amf_v_i64(1)); // Main 8-bit
        amf_set_prop(a->component, L"HevcQualityPreset", amf_v_i64(qpreset));
        amf_set_prop(a->component, L"HevcFrameSize", amf_v_size(cfg->width, cfg->height));
        amf_set_prop(a->component, L"HevcFrameRate", amf_v_rate((uint32_t)cfg->fps, 1));
        amf_set_prop(a->component, L"HevcGOPSize", amf_v_i64((int64_t)cfg->fps * 2));
        amf_set_prop(a->component, L"HevcMaxNumRefFrames", amf_v_i64(1));
        amf_set_prop(a->component, L"HevcHeaderInsertionMode", amf_v_i64(2)); // Every IDR
        amf_set_prop(a->component, L"HevcInputFullRangeColor", amf_v_bool(0));
        amf_set_prop(a->component, L"HevcNominalRange", amf_v_i64(0));
        amf_set_prop(a->component, L"HevcOutColorProfile", amf_v_i64(1));
        amf_set_prop(a->component, L"HevcOutColorTransferChar", amf_v_i64(1));
        amf_set_prop(a->component, L"HevcOutColorPrimaries", amf_v_i64(1));
        amf_set_prop(a->component, L"HevcFillerDataEnable", amf_v_bool(0));
        amf_set_prop(a->component, L"HevcEnforceHRD", amf_v_bool(0));
        amf_set_prop(a->component, L"HevcDeBlockingFilter", amf_v_bool(1));
        amf_set_prop(a->component, L"HevcHighMotionQualityBoostEnable", amf_v_bool(0));
        if (rc == 2) {
            amf_set_prop(a->component, L"HevcRateControlMethod", amf_v_i64(0)); // CONSTANT_QP
            amf_set_prop(a->component, L"HevcQP_I", amf_v_i64(qp_i));
            amf_set_prop(a->component, L"HevcQP_P", amf_v_i64(qp_p));
            amf_set_prop(a->component, L"HevcEnableVBAQ", amf_v_bool(0)); // AMF disables VBAQ in CQP
            snprintf(a->desc, sizeof(a->desc), "AMF HEVC HW (CQP %d)", qp);
        } else if (rc == 1) {
            amf_set_prop(a->component, L"HevcRateControlMethod", amf_v_i64(4)); // QUALITY_VBR (QVBR)
            amf_set_prop(a->component, L"HevcQvbrQualityLevel", amf_v_i64(qp));
            amf_set_prop(a->component, L"HevcTargetBitrate", amf_v_i64(cfg->target_bps));
            amf_set_prop(a->component, L"HevcPeakBitrate", amf_v_i64(cfg->peak_bps));
            amf_set_prop(a->component, L"HevcVBVBufferSize", amf_v_i64((int64_t)cfg->peak_bps));
            amf_set_prop(a->component, L"HevcEnforceHRD", amf_v_bool(1)); // Enforces PeakBitrate cap on Polaris
            amf_set_prop(a->component, L"HevcEnableVBAQ", amf_v_bool(1));
            snprintf(a->desc, sizeof(a->desc), "AMF HEVC HW (QVBR %d)", qp);
        } else {
            amf_set_prop(a->component, L"HevcRateControlMethod", amf_v_i64(2)); // VBR-Peak
            amf_set_prop(a->component, L"HevcTargetBitrate", amf_v_i64(cfg->target_bps));
            amf_set_prop(a->component, L"HevcPeakBitrate", amf_v_i64(cfg->peak_bps));
            amf_set_prop(a->component, L"HevcVBVBufferSize", amf_v_i64((int64_t)cfg->peak_bps * 2));
            amf_set_prop(a->component, L"HevcEnableVBAQ", amf_v_bool(1));
            snprintf(a->desc, sizeof(a->desc), "AMF HEVC HW (VBR %s)", high_load ? "Speed" : "Balanced");
        }
    } else {
        int64_t qpreset = high_load ? 1 : 0; // 1 = SPEED, 0 = BALANCED
        amf_set_prop(a->component, L"Usage", amf_v_i64(0)); // TRANSCODING
        amf_set_prop(a->component, L"Profile", amf_v_i64(100)); // High
        amf_set_prop(a->component, L"QualityPreset", amf_v_i64(qpreset));
        amf_set_prop(a->component, L"FrameSize", amf_v_size(cfg->width, cfg->height));
        amf_set_prop(a->component, L"FrameRate", amf_v_rate((uint32_t)cfg->fps, 1));
        amf_set_prop(a->component, L"IDRPeriod", amf_v_i64((int64_t)cfg->fps * 2));
        amf_set_prop(a->component, L"MaxNumRefFrames", amf_v_i64(1));
        amf_set_prop(a->component, L"BPicturesPattern", amf_v_i64(0));
        amf_set_prop(a->component, L"FullRangeColor", amf_v_bool(0));
        amf_set_prop(a->component, L"OutColorProfile", amf_v_i64(1));
        amf_set_prop(a->component, L"FillerDataEnable", amf_v_bool(0));
        amf_set_prop(a->component, L"EnforceHRD", amf_v_bool(0));
        amf_set_prop(a->component, L"HighMotionQualityBoostEnable", amf_v_bool(0));
        if (rc == 2) {
            amf_set_prop(a->component, L"RateControlMethod", amf_v_i64(0)); // CONSTANT_QP
            amf_set_prop(a->component, L"QPI", amf_v_i64(qp_i));
            amf_set_prop(a->component, L"QPP", amf_v_i64(qp_p));
            amf_set_prop(a->component, L"QPB", amf_v_i64(qp_p < 51 ? qp_p + 1 : 51));
            amf_set_prop(a->component, L"EnableVBAQ", amf_v_bool(0));
            snprintf(a->desc, sizeof(a->desc), "AMF H.264 HW (CQP %d)", qp);
        } else if (rc == 1) {
            amf_set_prop(a->component, L"RateControlMethod", amf_v_i64(4)); // QUALITY_VBR (QVBR)
            amf_set_prop(a->component, L"QvbrQualityLevel", amf_v_i64(qp));
            amf_set_prop(a->component, L"TargetBitrate", amf_v_i64(cfg->target_bps));
            amf_set_prop(a->component, L"PeakBitrate", amf_v_i64(cfg->peak_bps));
            amf_set_prop(a->component, L"VBVBufferSize", amf_v_i64((int64_t)cfg->peak_bps));
            amf_set_prop(a->component, L"EnforceHRD", amf_v_bool(1)); // Enforces PeakBitrate cap on Polaris
            amf_set_prop(a->component, L"EnableVBAQ", amf_v_bool(1));
            snprintf(a->desc, sizeof(a->desc), "AMF H.264 HW (QVBR %d)", qp);
        } else {
            amf_set_prop(a->component, L"RateControlMethod", amf_v_i64(2)); // VBR-Peak
            amf_set_prop(a->component, L"TargetBitrate", amf_v_i64(cfg->target_bps));
            amf_set_prop(a->component, L"PeakBitrate", amf_v_i64(cfg->peak_bps));
            amf_set_prop(a->component, L"VBVBufferSize", amf_v_i64((int64_t)cfg->peak_bps * 2));
            amf_set_prop(a->component, L"EnableVBAQ", amf_v_bool(1));
            snprintf(a->desc, sizeof(a->desc), "AMF H.264 HW (VBR %s)", high_load ? "Speed" : "Balanced");
        }
    }

    AMF_RESULT r = a->component->vtbl->Init(a->component, AMF_SURFACE_NV12, cfg->width, cfg->height);
    if (r != AMF_OK && rc == 1) {
        // Graceful fallback to VBR-Peak if an older driver rejects QVBR
        if (cfg->codec == 0) {
            amf_set_prop(a->component, L"HevcRateControlMethod", amf_v_i64(2));
            amf_set_prop(a->component, L"HevcTargetBitrate", amf_v_i64(cfg->target_bps));
            snprintf(a->desc, sizeof(a->desc), "AMF HEVC HW (VBR fallback)");
        } else {
            amf_set_prop(a->component, L"RateControlMethod", amf_v_i64(2));
            amf_set_prop(a->component, L"TargetBitrate", amf_v_i64(cfg->target_bps));
            snprintf(a->desc, sizeof(a->desc), "AMF H.264 HW (VBR fallback)");
        }
        r = a->component->vtbl->Init(a->component, AMF_SURFACE_NV12, cfg->width, cfg->height);
    }
    if (r != AMF_OK) {
        snprintf(err, err_cap, "AMF Encoder Init falhou (%d)", (int)r);
        amf_shutdown_objects(a);
        amf_unload_dll(a);
        return 0;
    }

    // Read extradata (VPS/SPS/PPS)
    AmfVariant v = amf_v_empty();
    const wchar_t* key = (cfg->codec == 0) ? L"HevcExtraData" : L"ExtraData";
    if (a->component->vtbl->GetProperty(a->component, key, &v) == AMF_OK && v.type == AMF_VARIANT_INTERFACE && v.val.iface_val) {
        AmfData* iface = (AmfData*)v.val.iface_val;
        void* buf_raw = NULL;
        if (iface->vtbl->QueryInterface(iface, &IID_AMF_BUFFER, &buf_raw) == AMF_OK && buf_raw) {
            AmfData* abuf = (AmfData*)buf_raw;
            size_t sz = abuf->vtbl->GetSize(abuf);
            void* ptr = abuf->vtbl->GetNative(abuf);
            if (sz > 0 && ptr) {
                if (sz > sizeof(a->extradata)) sz = sizeof(a->extradata);
                memcpy(a->extradata, ptr, sz);
                a->extradata_len = sz;
            }
            abuf->vtbl->Release(abuf);
        }
        iface->vtbl->Release(iface);
    }

    return 1;
}

// ============================================================================
// WASAPI Loopback + Microphone Capture with Continuous Linear Resampler
// ============================================================================

typedef struct {
    float data[AUDIO_RING_CAP];
    size_t head;
    size_t tail;
    size_t count;
    CRITICAL_SECTION lock;
} AudioRing;

static void ar_init(AudioRing* r) {
    r->head = r->tail = r->count = 0;
    InitializeCriticalSection(&r->lock);
}

static void ar_destroy(AudioRing* r) {
    DeleteCriticalSection(&r->lock);
}

static void ar_clear(AudioRing* r) {
    EnterCriticalSection(&r->lock);
    r->head = r->tail = r->count = 0;
    LeaveCriticalSection(&r->lock);
}

static void ar_push_stereo(AudioRing* r, const float* samples, size_t n_floats) {
    if (n_floats == 0) return;
    EnterCriticalSection(&r->lock);
    size_t max_keep = (AUDIO_SAMPLE_RATE * 2 * 6) / 10; // cap at 600ms
    for (size_t i = 0; i < n_floats; ++i) {
        if (r->count >= AUDIO_RING_CAP) {
            r->head = (r->head + 1) % AUDIO_RING_CAP;
            r->count--;
        }
        r->data[r->tail] = samples[i];
        r->tail = (r->tail + 1) % AUDIO_RING_CAP;
        r->count++;
    }
    if (r->count > max_keep) {
        size_t drop = (r->count - max_keep) & ~(size_t)1;
        r->head = (r->head + drop) % AUDIO_RING_CAP;
        r->count -= drop;
    }
    LeaveCriticalSection(&r->lock);
}

static float ar_pop_one_locked(AudioRing* r) {
    if (r->count == 0) return 0.0f;
    float v = r->data[r->head];
    r->head = (r->head + 1) % AUDIO_RING_CAP;
    r->count--;
    return v;
}

typedef struct {
    int is_loopback;
    wchar_t dev_id[256];
    float gain;
    AudioRing* ring;
    volatile LONG* stop_flag;
} AudioThreadArgs;

static const GUID FR_KSDATAFORMAT_SUBTYPE_IEEE_FLOAT =
    { 0x00000003, 0x0000, 0x0010, { 0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71 } };
static const GUID FR_KSDATAFORMAT_SUBTYPE_PCM =
    { 0x00000001, 0x0000, 0x0010, { 0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71 } };

static float read_sample_f32(const uint8_t* raw, size_t off, int kind) {
    if (kind == 0) { // float32
        float v;
        memcpy(&v, raw + off, 4);
        return v;
    } else if (kind == 1) { // pcm16
        int16_t v;
        memcpy(&v, raw + off, 2);
        return (float)v / 32768.0f;
    } else { // pcm32
        int32_t v;
        memcpy(&v, raw + off, 4);
        return (float)v / 2147483648.0f;
    }
}

static DWORD WINAPI wasapi_capture_thread(LPVOID lp) {
    AudioThreadArgs* args = (AudioThreadArgs*)lp;
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);
    HRESULT com_hr = CoInitializeEx(NULL, COINIT_MULTITHREADED);

    IMMDeviceEnumerator* en = NULL;
    IMMDevice* dev = NULL;
    IAudioClient* client = NULL;
    IAudioCaptureClient* cap = NULL;
    WAVEFORMATEX* wf = NULL;

    if (SUCCEEDED(CoCreateInstance(&CLSID_MMDeviceEnumerator, NULL, CLSCTX_ALL, &IID_IMMDeviceEnumerator, (void**)&en)) && en) {
        if (args->dev_id[0]) {
            IMMDeviceEnumerator_GetDevice(en, args->dev_id, &dev);
        }
        if (!dev) {
            IMMDeviceEnumerator_GetDefaultAudioEndpoint(en, args->is_loopback ? eRender : eCapture, eConsole, &dev);
        }
    }
    if (dev && SUCCEEDED(IMMDevice_Activate(dev, &IID_IAudioClient, CLSCTX_ALL, NULL, (void**)&client)) && client) {
        if (SUCCEEDED(IAudioClient_GetMixFormat(client, &wf)) && wf && wf->nChannels > 0 && wf->nSamplesPerSec > 0) {
            int kind = -1;
            if (wf->wFormatTag == 3) kind = 0;
            else if (wf->wFormatTag == 1) kind = (wf->wBitsPerSample == 16) ? 1 : 2;
            else if (wf->wFormatTag == 0xFFFE) {
                WAVEFORMATEXTENSIBLE* ext = (WAVEFORMATEXTENSIBLE*)wf;
                if (IsEqualGUID(&ext->SubFormat, &FR_KSDATAFORMAT_SUBTYPE_IEEE_FLOAT)) kind = 0;
                else if (IsEqualGUID(&ext->SubFormat, &FR_KSDATAFORMAT_SUBTYPE_PCM)) kind = (wf->wBitsPerSample == 16) ? 1 : 2;
            }
            if (kind >= 0) {
                DWORD flags = args->is_loopback ? AUDCLNT_STREAMFLAGS_LOOPBACK : 0;
                if (SUCCEEDED(IAudioClient_Initialize(client, AUDCLNT_SHAREMODE_SHARED, flags, 2000000, 0, wf, NULL))) {
                    if (SUCCEEDED(IAudioClient_GetService(client, &IID_IAudioCaptureClient, (void**)&cap)) && cap) {
                        if (SUCCEEDED(IAudioClient_Start(client))) {
                            UINT32 src_rate = wf->nSamplesPerSec;
                            UINT32 src_ch = wf->nChannels;
                            size_t bps = (wf->wBitsPerSample / 8);
                            if (bps < 2) bps = 2;
                            double ratio = (double)src_rate / (double)AUDIO_SAMPLE_RATE;
                            double rpos = 0.0;
                            float prev_l = 0.0f, prev_r = 0.0f;
                            float scratch[8192];

                            while (!InterlockedCompareExchange(args->stop_flag, 0, 0)) {
                                int pulled = 0;
                                for (;;) {
                                    UINT32 pkt = 0;
                                    if (FAILED(IAudioCaptureClient_GetNextPacketSize(cap, &pkt)) || pkt == 0) break;
                                    BYTE* data = NULL;
                                    UINT32 frames = 0;
                                    DWORD bflags = 0;
                                    if (FAILED(IAudioCaptureClient_GetBuffer(cap, &data, &frames, &bflags, NULL, NULL))) break;
                                    pulled = 1;
                                    if (frames > 0) {
                                        int silent = ((bflags & AUDCLNT_BUFFERFLAGS_SILENT) != 0) || !data;
                                        size_t sc = 0;
                                        if (silent) {
                                            size_t out_f = (size_t)llround((double)frames / ratio);
                                            if (out_f * 2 > 8192) out_f = 4096;
                                            ZeroMemory(scratch, out_f * 2 * sizeof(float));
                                            sc = out_f * 2;
                                            prev_l = prev_r = 0.0f;
                                        } else if (src_rate == AUDIO_SAMPLE_RATE) {
                                            for (UINT32 f = 0; f < frames; ++f) {
                                                size_t base = (size_t)f * src_ch * bps;
                                                float l = read_sample_f32(data, base, kind) * args->gain;
                                                float r = (src_ch >= 2 ? read_sample_f32(data, base + bps, kind) : l) * args->gain;
                                                if (sc + 2 <= 8192) {
                                                    scratch[sc++] = l;
                                                    scratch[sc++] = r;
                                                } else {
                                                    ar_push_stereo(args->ring, scratch, sc);
                                                    sc = 0;
                                                    scratch[sc++] = l;
                                                    scratch[sc++] = r;
                                                }
                                            }
                                        } else {
                                            // Continuous linear resampler across packet boundaries
                                            while (rpos < (double)frames) {
                                                int idx = (int)floor(rpos);
                                                float frac = (float)(rpos - (double)idx);
                                                float l0, r0, l1, r1;
                                                if (idx < 0) {
                                                    l0 = prev_l; r0 = prev_r;
                                                    l1 = read_sample_f32(data, 0, kind);
                                                    r1 = (src_ch >= 2) ? read_sample_f32(data, bps, kind) : l1;
                                                } else {
                                                    size_t b0 = (size_t)idx * src_ch * bps;
                                                    int idx1 = (idx + 1 < (int)frames) ? (idx + 1) : idx;
                                                    size_t b1 = (size_t)idx1 * src_ch * bps;
                                                    l0 = read_sample_f32(data, b0, kind);
                                                    r0 = (src_ch >= 2) ? read_sample_f32(data, b0 + bps, kind) : l0;
                                                    l1 = read_sample_f32(data, b1, kind);
                                                    r1 = (src_ch >= 2) ? read_sample_f32(data, b1 + bps, kind) : l1;
                                                }
                                                float ol = (l0 + (l1 - l0) * frac) * args->gain;
                                                float or_ = (r0 + (r1 - r0) * frac) * args->gain;
                                                if (sc + 2 <= 8192) {
                                                    scratch[sc++] = ol;
                                                    scratch[sc++] = or_;
                                                } else {
                                                    ar_push_stereo(args->ring, scratch, sc);
                                                    sc = 0;
                                                    scratch[sc++] = ol;
                                                    scratch[sc++] = or_;
                                                }
                                                rpos += ratio;
                                            }
                                            size_t blast = (size_t)(frames - 1) * src_ch * bps;
                                            prev_l = read_sample_f32(data, blast, kind);
                                            prev_r = (src_ch >= 2) ? read_sample_f32(data, blast + bps, kind) : prev_l;
                                            rpos -= (double)frames;
                                        }
                                        if (sc > 0) ar_push_stereo(args->ring, scratch, sc);
                                    }
                                    IAudioCaptureClient_ReleaseBuffer(cap, frames);
                                }
                                if (!pulled) Sleep(4);
                            }
                            IAudioClient_Stop(client);
                        }
                        IAudioCaptureClient_Release(cap);
                    }
                }
            }
            CoTaskMemFree(wf);
        }
        IAudioClient_Release(client);
    }
    if (dev) IMMDevice_Release(dev);
    if (en) IMMDeviceEnumerator_Release(en);
    if (SUCCEEDED(com_hr)) CoUninitialize();
    free(args);
    return 0;
}

static void mix_audio_pcm16(AudioRing* loop_r, int has_loop, AudioRing* mic_r, int has_mic, size_t frames, int16_t* out, float* out_sys_pk, float* out_mic_pk) {
    size_t total = frames * AUDIO_CHANNELS;
    float spk = 0.0f, mpk = 0.0f;
    if (has_loop) EnterCriticalSection(&loop_r->lock);
    if (has_mic) EnterCriticalSection(&mic_r->lock);
    for (size_t i = 0; i < total; ++i) {
        float l = has_loop ? ar_pop_one_locked(loop_r) : 0.0f;
        float m = has_mic ? ar_pop_one_locked(mic_r) : 0.0f;
        float al = l < 0.0f ? -l : l;
        float am = m < 0.0f ? -m : m;
        if (al > spk) spk = al;
        if (am > mpk) mpk = am;
        float v = l + m;
        if (v > 0.98f) v = 0.98f;
        else if (v < -0.98f) v = -0.98f;
        out[i] = (int16_t)llround(v * 32767.0f);
    }
    if (has_mic) LeaveCriticalSection(&mic_r->lock);
    if (has_loop) LeaveCriticalSection(&loop_r->lock);
    if (out_sys_pk) *out_sys_pk = spk > 1.0f ? 1.0f : spk;
    if (out_mic_pk) *out_mic_pk = mpk > 1.0f ? 1.0f : mpk;
}

// ============================================================================
// WGC (Windows.Graphics.Capture) C11 Interop (Zero race, zero deadlock)
// ============================================================================

typedef struct FrIGraphicsCaptureItemInterop FrIGraphicsCaptureItemInterop;
typedef struct {
    HRESULT (__stdcall *QueryInterface)(FrIGraphicsCaptureItemInterop*, REFIID, void**);
    ULONG (__stdcall *AddRef)(FrIGraphicsCaptureItemInterop*);
    ULONG (__stdcall *Release)(FrIGraphicsCaptureItemInterop*);
    HRESULT (__stdcall *CreateForWindow)(FrIGraphicsCaptureItemInterop*, HWND, REFIID, void**);
    HRESULT (__stdcall *CreateForMonitor)(FrIGraphicsCaptureItemInterop*, HMONITOR, REFIID, void**);
} FrIGraphicsCaptureItemInteropVtbl;
struct FrIGraphicsCaptureItemInterop { const FrIGraphicsCaptureItemInteropVtbl* lpVtbl; };

static const GUID FR_IID_IGraphicsCaptureItemInterop =
    { 0x3628E81B, 0x3CAC, 0x4C60, { 0xB7, 0xF4, 0x23, 0xCE, 0x0E, 0x0C, 0x33, 0x56 } };

typedef struct FrIDirect3DDxgiInterfaceAccess FrIDirect3DDxgiInterfaceAccess;
typedef struct {
    HRESULT (__stdcall *QueryInterface)(FrIDirect3DDxgiInterfaceAccess*, REFIID, void**);
    ULONG (__stdcall *AddRef)(FrIDirect3DDxgiInterfaceAccess*);
    ULONG (__stdcall *Release)(FrIDirect3DDxgiInterfaceAccess*);
    HRESULT (__stdcall *GetInterface)(FrIDirect3DDxgiInterfaceAccess*, REFIID, void**);
} FrIDirect3DDxgiInterfaceAccessVtbl;
struct FrIDirect3DDxgiInterfaceAccess { const FrIDirect3DDxgiInterfaceAccessVtbl* lpVtbl; };

static const GUID FR_IID_IDirect3DDxgiInterfaceAccess =
    { 0xA9B3D012, 0x3DF2, 0x4EE3, { 0xB8, 0xD1, 0x86, 0x95, 0xF4, 0x57, 0xD3, 0xC1 } };

// IGraphicsCaptureSession3 (Windows 11 SetIsBorderRequired)
typedef struct FrIGraphicsCaptureSession3 FrIGraphicsCaptureSession3;
typedef struct {
    HRESULT (__stdcall *QueryInterface)(FrIGraphicsCaptureSession3*, REFIID, void**);
    ULONG (__stdcall *AddRef)(FrIGraphicsCaptureSession3*);
    ULONG (__stdcall *Release)(FrIGraphicsCaptureSession3*);
    HRESULT (__stdcall *GetIids)(FrIGraphicsCaptureSession3*, ULONG*, IID**);
    HRESULT (__stdcall *GetRuntimeClassName)(FrIGraphicsCaptureSession3*, HSTRING*);
    HRESULT (__stdcall *GetTrustLevel)(FrIGraphicsCaptureSession3*, TrustLevel*);
    HRESULT (__stdcall *get_IsBorderRequired)(FrIGraphicsCaptureSession3*, boolean*);
    HRESULT (__stdcall *put_IsBorderRequired)(FrIGraphicsCaptureSession3*, boolean);
} FrIGraphicsCaptureSession3Vtbl;
struct FrIGraphicsCaptureSession3 { const FrIGraphicsCaptureSession3Vtbl* lpVtbl; };

static const GUID FR_IID_IGraphicsCaptureSession3 =
    { 0xF2CDD966, 0x22AE, 0x5EA1, { 0x95, 0x96, 0x39, 0x28, 0x94, 0x48, 0xC7, 0x15 } };

typedef HRESULT (__stdcall *PFN_CreateDirect3D11DeviceFromDXGIDevice)(IDXGIDevice*, IInspectable**);

typedef struct {
    HWND target_hwnd;
    __x_ABI_CWindows_CGraphics_CDirectX_CDirect3D11_CIDirect3DDevice* winrt_dev;
    __x_ABI_CWindows_CGraphics_CCapture_CIDirect3D11CaptureFramePool* pool;
    __x_ABI_CWindows_CGraphics_CCapture_CIGraphicsCaptureSession* session;
    __x_ABI_CWindows_CGraphics_CCapture_CIGraphicsCaptureItem* item;
    struct __x_ABI_CWindows_CGraphics_CSizeInt32 last_size;
} WgcState;

static void wgc_release(WgcState* w) {
    if (w->session) {
        __x_ABI_CWindows_CFoundation_CIClosable* cl = NULL;
        if (SUCCEEDED(IUnknown_QueryInterface((IUnknown*)w->session, &IID___x_ABI_CWindows_CFoundation_CIClosable, (void**)&cl)) && cl) {
            __x_ABI_CWindows_CFoundation_CIClosable_Close(cl);
            __x_ABI_CWindows_CFoundation_CIClosable_Release(cl);
        }
        __x_ABI_CWindows_CGraphics_CCapture_CIGraphicsCaptureSession_Release(w->session);
        w->session = NULL;
    }
    if (w->pool) {
        __x_ABI_CWindows_CFoundation_CIClosable* cl = NULL;
        if (SUCCEEDED(IUnknown_QueryInterface((IUnknown*)w->pool, &IID___x_ABI_CWindows_CFoundation_CIClosable, (void**)&cl)) && cl) {
            __x_ABI_CWindows_CFoundation_CIClosable_Close(cl);
            __x_ABI_CWindows_CFoundation_CIClosable_Release(cl);
        }
        __x_ABI_CWindows_CGraphics_CCapture_CIDirect3D11CaptureFramePool_Release(w->pool);
        w->pool = NULL;
    }
    if (w->item) {
        __x_ABI_CWindows_CGraphics_CCapture_CIGraphicsCaptureItem_Release(w->item);
        w->item = NULL;
    }
    if (w->winrt_dev) {
        __x_ABI_CWindows_CGraphics_CDirectX_CDirect3D11_CIDirect3DDevice_Release(w->winrt_dev);
        w->winrt_dev = NULL;
    }
}

static int wgc_init(WgcState* w, HWND hwnd, ID3D11Device* d3d_dev, int capture_cursor, uint32_t* out_w, uint32_t* out_h, char* err, size_t err_cap) {
    ZeroMemory(w, sizeof(*w));
    w->target_hwnd = hwnd;
    if (!IsWindow(hwnd) || !IsWindowVisible(hwnd)) {
        snprintf(err, err_cap, "Janela selecionada nao esta mais aberta.");
        return 0;
    }
    if (IsIconic(hwnd)) {
        snprintf(err, err_cap, "A janela selecionada esta minimizada. Restaure-a antes de gravar.");
        return 0;
    }

    HMODULE hD3d11 = GetModuleHandleW(L"d3d11.dll");
    PFN_CreateDirect3D11DeviceFromDXGIDevice pCreateWinRTDev =
        hD3d11 ? (PFN_CreateDirect3D11DeviceFromDXGIDevice)GetProcAddress(hD3d11, "CreateDirect3D11DeviceFromDXGIDevice") : NULL;
    if (!pCreateWinRTDev) {
        snprintf(err, err_cap, "CreateDirect3D11DeviceFromDXGIDevice indisponivel");
        return 0;
    }

    IDXGIDevice* dxgi_dev = NULL;
    if (FAILED(ID3D11Device_QueryInterface(d3d_dev, &IID_IDXGIDevice, (void**)&dxgi_dev)) || !dxgi_dev) {
        snprintf(err, err_cap, "Falha ao obter IDXGIDevice para WGC");
        return 0;
    }
    IInspectable* insp = NULL;
    HRESULT hr = pCreateWinRTDev(dxgi_dev, &insp);
    IDXGIDevice_Release(dxgi_dev);
    if (FAILED(hr) || !insp) {
        snprintf(err, err_cap, "Falha ao criar dispositivo WinRT Direct3D11");
        return 0;
    }
    hr = IInspectable_QueryInterface(insp, &IID___x_ABI_CWindows_CGraphics_CDirectX_CDirect3D11_CIDirect3DDevice, (void**)&w->winrt_dev);
    IInspectable_Release(insp);
    if (FAILED(hr) || !w->winrt_dev) {
        snprintf(err, err_cap, "Falha ao converter IDirect3DDevice");
        return 0;
    }

    // Create GraphicsCaptureItem for HWND
    HSTRING hItemClass = NULL;
    const wchar_t* item_cn = L"Windows.Graphics.Capture.GraphicsCaptureItem";
    WindowsCreateString(item_cn, (UINT32)wcslen(item_cn), &hItemClass);
    FrIGraphicsCaptureItemInterop* interop = NULL;
    hr = RoGetActivationFactory(hItemClass, &FR_IID_IGraphicsCaptureItemInterop, (void**)&interop);
    WindowsDeleteString(hItemClass);
    if (FAILED(hr) || !interop) {
        snprintf(err, err_cap, "Windows Graphics Capture indisponivel neste sistema");
        wgc_release(w);
        return 0;
    }
    hr = interop->lpVtbl->CreateForWindow(interop, hwnd, &IID___x_ABI_CWindows_CGraphics_CCapture_CIGraphicsCaptureItem, (void**)&w->item);
    interop->lpVtbl->Release(interop);
    if (FAILED(hr) || !w->item) {
        snprintf(err, err_cap, "Nao foi possivel capturar a janela (fechada, minimizada ou protegida)");
        wgc_release(w);
        return 0;
    }

    hr = __x_ABI_CWindows_CGraphics_CCapture_CIGraphicsCaptureItem_get_Size(w->item, &w->last_size);
    if (FAILED(hr) || w->last_size.Width <= 0 || w->last_size.Height <= 0) {
        snprintf(err, err_cap, "Tamanho invalido da janela selecionada");
        wgc_release(w);
        return 0;
    }

    // Create FreeThreaded CaptureFramePool
    HSTRING hPoolClass = NULL;
    const wchar_t* pool_cn = L"Windows.Graphics.Capture.Direct3D11CaptureFramePool";
    WindowsCreateString(pool_cn, (UINT32)wcslen(pool_cn), &hPoolClass);
    __x_ABI_CWindows_CGraphics_CCapture_CIDirect3D11CaptureFramePoolStatics2* pool_stat = NULL;
    hr = RoGetActivationFactory(hPoolClass, &IID___x_ABI_CWindows_CGraphics_CCapture_CIDirect3D11CaptureFramePoolStatics2, (void**)&pool_stat);
    WindowsDeleteString(hPoolClass);
    if (FAILED(hr) || !pool_stat) {
        snprintf(err, err_cap, "CreateFreeThreaded WGC indisponivel");
        wgc_release(w);
        return 0;
    }
    hr = __x_ABI_CWindows_CGraphics_CCapture_CIDirect3D11CaptureFramePoolStatics2_CreateFreeThreaded(
        pool_stat,
        w->winrt_dev,
        DirectXPixelFormat_B8G8R8A8UIntNormalized,
        2,
        w->last_size,
        &w->pool
    );
    __x_ABI_CWindows_CGraphics_CCapture_CIDirect3D11CaptureFramePoolStatics2_Release(pool_stat);
    if (FAILED(hr) || !w->pool) {
        snprintf(err, err_cap, "Falha ao criar frame pool WGC");
        wgc_release(w);
        return 0;
    }

    hr = __x_ABI_CWindows_CGraphics_CCapture_CIDirect3D11CaptureFramePool_CreateCaptureSession(w->pool, w->item, &w->session);
    if (FAILED(hr) || !w->session) {
        snprintf(err, err_cap, "Falha ao criar sessao WGC");
        wgc_release(w);
        return 0;
    }

    // Disable yellow border on Windows 11 & set cursor capture
    FrIGraphicsCaptureSession3* s3 = NULL;
    if (SUCCEEDED(IUnknown_QueryInterface((IUnknown*)w->session, &FR_IID_IGraphicsCaptureSession3, (void**)&s3)) && s3) {
        s3->lpVtbl->put_IsBorderRequired(s3, 0);
        s3->lpVtbl->Release(s3);
    }
    __x_ABI_CWindows_CGraphics_CCapture_CIGraphicsCaptureSession2* s2 = NULL;
    if (SUCCEEDED(IUnknown_QueryInterface((IUnknown*)w->session, &IID___x_ABI_CWindows_CGraphics_CCapture_CIGraphicsCaptureSession2, (void**)&s2)) && s2) {
        __x_ABI_CWindows_CGraphics_CCapture_CIGraphicsCaptureSession2_put_IsCursorCaptureEnabled(s2, capture_cursor ? 1 : 0);
        __x_ABI_CWindows_CGraphics_CCapture_CIGraphicsCaptureSession2_Release(s2);
    }

    hr = __x_ABI_CWindows_CGraphics_CCapture_CIGraphicsCaptureSession_StartCapture(w->session);
    if (FAILED(hr)) {
        snprintf(err, err_cap, "WGC StartCapture falhou (0x%08lX)", (unsigned long)hr);
        wgc_release(w);
        return 0;
    }

    *out_w = (uint32_t)w->last_size.Width;
    *out_h = (uint32_t)w->last_size.Height;
    return 1;
}

// ============================================================================
// D3D11 Video Pipeline (Zero-CPU BGRA -> NV12 + Observer-Tracked 16-Slot Pool)
// ============================================================================

typedef struct {
    ID3D11Device* device;
    ID3D11DeviceContext* ctx;
    ID3D11VideoDevice* vdev;
    ID3D11VideoContext* vctx;
    ID3D11VideoContext1* vctx1;
    ID3D11VideoProcessorEnumerator* vp_enum;
    ID3D11VideoProcessor* vp;
    ID3D11Texture2D* bgra_copy;
    ID3D11VideoProcessorInputView* bgra_in_view;
    ID3D11Texture2D* cursor_bgra; // Lazy GDI-compatible surface used ONLY when OS cursor is visible
    ID3D11VideoProcessorInputView* cursor_in_view;
    ID3D11Texture2D* nv12_pool[NV12_POOL_LEN];
    ID3D11VideoProcessorOutputView* nv12_out_views[NV12_POOL_LEN];
    volatile LONG nv12_in_use[NV12_POOL_LEN];
    FrAmfSurfaceObserver nv12_obs[NV12_POOL_LEN];
    uint32_t src_w, src_h;
    uint32_t dst_w, dst_h;
    uint32_t fps;
    int next_slot;
    int gpu_prio_applied;
    int max_latency_applied;
} D3dPipeline;

static void d3d_release_vp(D3dPipeline* p) {
    if (p->cursor_in_view) { ID3D11VideoProcessorInputView_Release(p->cursor_in_view); p->cursor_in_view = NULL; }
    if (p->cursor_bgra) { ID3D11Texture2D_Release(p->cursor_bgra); p->cursor_bgra = NULL; }
    if (p->bgra_in_view) { ID3D11VideoProcessorInputView_Release(p->bgra_in_view); p->bgra_in_view = NULL; }
    if (p->bgra_copy) { ID3D11Texture2D_Release(p->bgra_copy); p->bgra_copy = NULL; }
    for (int i = 0; i < NV12_POOL_LEN; ++i) {
        if (p->nv12_out_views[i]) { ID3D11VideoProcessorOutputView_Release(p->nv12_out_views[i]); p->nv12_out_views[i] = NULL; }
    }
    if (p->vp) { ID3D11VideoProcessor_Release(p->vp); p->vp = NULL; }
    if (p->vp_enum) { ID3D11VideoProcessorEnumerator_Release(p->vp_enum); p->vp_enum = NULL; }
}

static void d3d_release(D3dPipeline* p) {
    d3d_release_vp(p);
    for (int i = 0; i < NV12_POOL_LEN; ++i) {
        if (p->nv12_pool[i]) { ID3D11Texture2D_Release(p->nv12_pool[i]); p->nv12_pool[i] = NULL; }
    }
    if (p->vctx1) { ID3D11VideoContext1_Release(p->vctx1); p->vctx1 = NULL; }
    if (p->vctx) { ID3D11VideoContext_Release(p->vctx); p->vctx = NULL; }
    if (p->vdev) { ID3D11VideoDevice_Release(p->vdev); p->vdev = NULL; }
    if (p->ctx) { ID3D11DeviceContext_Release(p->ctx); p->ctx = NULL; }
    if (p->device) { ID3D11Device_Release(p->device); p->device = NULL; }
}

static int d3d_ensure_cursor_surface(D3dPipeline* p) {
    if (p->cursor_bgra && p->cursor_in_view) return 1;
    if (!p->device || !p->vdev || !p->vp_enum || p->src_w == 0 || p->src_h == 0) return 0;

    D3D11_TEXTURE2D_DESC cdesc;
    ZeroMemory(&cdesc, sizeof(cdesc));
    cdesc.Width = p->src_w;
    cdesc.Height = p->src_h;
    cdesc.MipLevels = 1;
    cdesc.ArraySize = 1;
    cdesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    cdesc.SampleDesc.Count = 1;
    cdesc.Usage = D3D11_USAGE_DEFAULT;
    cdesc.BindFlags = D3D11_BIND_RENDER_TARGET;
    cdesc.MiscFlags = D3D11_RESOURCE_MISC_GDI_COMPATIBLE;
    if (FAILED(ID3D11Device_CreateTexture2D(p->device, &cdesc, NULL, &p->cursor_bgra)) || !p->cursor_bgra) {
        return 0;
    }

    D3D11_VIDEO_PROCESSOR_INPUT_VIEW_DESC ivd;
    ZeroMemory(&ivd, sizeof(ivd));
    ivd.ViewDimension = D3D11_VPIV_DIMENSION_TEXTURE2D;
    if (FAILED(ID3D11VideoDevice_CreateVideoProcessorInputView(p->vdev, (ID3D11Resource*)p->cursor_bgra, p->vp_enum, &ivd, &p->cursor_in_view)) || !p->cursor_in_view) {
        ID3D11Texture2D_Release(p->cursor_bgra);
        p->cursor_bgra = NULL;
        return 0;
    }
    return 1;
}

static int d3d_setup_source_size(D3dPipeline* p, uint32_t sw, uint32_t sh, char* err, size_t err_cap) {
    if (sw == 0) sw = 1;
    if (sh == 0) sh = 1;
    if (p->bgra_copy && p->src_w == sw && p->src_h == sh) return 1;

    d3d_release_vp(p);

    D3D11_VIDEO_PROCESSOR_CONTENT_DESC cdesc;
    ZeroMemory(&cdesc, sizeof(cdesc));
    cdesc.InputFrameFormat = D3D11_VIDEO_FRAME_FORMAT_PROGRESSIVE;
    cdesc.InputFrameRate.Numerator = p->fps;
    cdesc.InputFrameRate.Denominator = 1;
    cdesc.InputWidth = sw;
    cdesc.InputHeight = sh;
    cdesc.OutputFrameRate.Numerator = p->fps;
    cdesc.OutputFrameRate.Denominator = 1;
    cdesc.OutputWidth = p->dst_w;
    cdesc.OutputHeight = p->dst_h;
    cdesc.Usage = D3D11_VIDEO_USAGE_PLAYBACK_NORMAL;

    if (FAILED(ID3D11VideoDevice_CreateVideoProcessorEnumerator(p->vdev, &cdesc, &p->vp_enum))) {
        snprintf(err, err_cap, "CreateVideoProcessorEnumerator falhou");
        return 0;
    }
    if (FAILED(ID3D11VideoDevice_CreateVideoProcessor(p->vdev, p->vp_enum, 0, &p->vp))) {
        snprintf(err, err_cap, "CreateVideoProcessor falhou");
        return 0;
    }

    // Primary GPU-to-GPU intermediate BGRA texture WITHOUT MISC_GDI_COMPATIBLE (keeps AMD Polaris DCC enabled!)
    D3D11_TEXTURE2D_DESC bdesc;
    ZeroMemory(&bdesc, sizeof(bdesc));
    bdesc.Width = sw;
    bdesc.Height = sh;
    bdesc.MipLevels = 1;
    bdesc.ArraySize = 1;
    bdesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    bdesc.SampleDesc.Count = 1;
    bdesc.Usage = D3D11_USAGE_DEFAULT;
    bdesc.BindFlags = D3D11_BIND_RENDER_TARGET;
    bdesc.MiscFlags = 0;
    if (FAILED(ID3D11Device_CreateTexture2D(p->device, &bdesc, NULL, &p->bgra_copy))) {
        snprintf(err, err_cap, "CreateTexture2D BGRA staging falhou");
        return 0;
    }

    D3D11_VIDEO_PROCESSOR_INPUT_VIEW_DESC ivd;
    ZeroMemory(&ivd, sizeof(ivd));
    ivd.ViewDimension = D3D11_VPIV_DIMENSION_TEXTURE2D;
    if (FAILED(ID3D11VideoDevice_CreateVideoProcessorInputView(p->vdev, (ID3D11Resource*)p->bgra_copy, p->vp_enum, &ivd, &p->bgra_in_view))) {
        snprintf(err, err_cap, "CreateVideoProcessorInputView falhou");
        return 0;
    }

    D3D11_VIDEO_PROCESSOR_OUTPUT_VIEW_DESC ovd;
    ZeroMemory(&ovd, sizeof(ovd));
    ovd.ViewDimension = D3D11_VPOV_DIMENSION_TEXTURE2D;
    for (int i = 0; i < NV12_POOL_LEN; ++i) {
        if (FAILED(ID3D11VideoDevice_CreateVideoProcessorOutputView(p->vdev, (ID3D11Resource*)p->nv12_pool[i], p->vp_enum, &ovd, &p->nv12_out_views[i]))) {
            snprintf(err, err_cap, "CreateVideoProcessorOutputView falhou");
            return 0;
        }
    }

    RECT src_rc = { 0, 0, (LONG)sw, (LONG)sh };
    RECT full_dst_rc = { 0, 0, (LONG)p->dst_w, (LONG)p->dst_h };

    // Preserve aspect ratio with centered letterbox/pillarbox (never stretch non-16:9 windows!)
    double sx = (double)p->dst_w / (double)sw;
    double sy = (double)p->dst_h / (double)sh;
    double sc = sx < sy ? sx : sy;
    LONG fit_w = (LONG)llround((double)sw * sc);
    LONG fit_h = (LONG)llround((double)sh * sc);
    if (fit_w < 2) fit_w = 2;
    if (fit_h < 2) fit_h = 2;
    if (fit_w > (LONG)p->dst_w) fit_w = (LONG)p->dst_w;
    if (fit_h > (LONG)p->dst_h) fit_h = (LONG)p->dst_h;
    LONG ox = ((LONG)p->dst_w - fit_w) / 2;
    LONG oy = ((LONG)p->dst_h - fit_h) / 2;
    RECT fit_dst_rc = { ox, oy, ox + fit_w, oy + fit_h };

    D3D11_VIDEO_COLOR bg_col;
    ZeroMemory(&bg_col, sizeof(bg_col));
    bg_col.RGBA.R = 0.0f; bg_col.RGBA.G = 0.0f; bg_col.RGBA.B = 0.0f; bg_col.RGBA.A = 1.0f;
    ID3D11VideoContext_VideoProcessorSetOutputBackgroundColor(p->vctx, p->vp, FALSE, &bg_col);

    ID3D11VideoContext_VideoProcessorSetStreamSourceRect(p->vctx, p->vp, 0, TRUE, &src_rc);
    ID3D11VideoContext_VideoProcessorSetStreamDestRect(p->vctx, p->vp, 0, TRUE, &fit_dst_rc);
    ID3D11VideoContext_VideoProcessorSetOutputTargetRect(p->vctx, p->vp, TRUE, &full_dst_rc);
    if (p->vctx1) {
        ID3D11VideoContext1_VideoProcessorSetStreamColorSpace1(p->vctx1, p->vp, 0, DXGI_COLOR_SPACE_RGB_FULL_G22_NONE_P709);
        ID3D11VideoContext1_VideoProcessorSetOutputColorSpace1(p->vctx1, p->vp, DXGI_COLOR_SPACE_YCBCR_STUDIO_G22_LEFT_P709);
    }

    p->src_w = sw;
    p->src_h = sh;
    return 1;
}

static int d3d_init(D3dPipeline* p, int monitor_idx, uint32_t dst_w, uint32_t dst_h, uint32_t fps,
                    IDXGIOutput1** out_output1, RECT* out_rect, char* err, size_t err_cap) {
    ZeroMemory(p, sizeof(*p));
    p->dst_w = dst_w;
    p->dst_h = dst_h;
    p->fps = fps;
    *out_output1 = NULL;
    out_rect->left = 0; out_rect->top = 0; out_rect->right = 1920; out_rect->bottom = 1080;

    IDXGIFactory1* factory = NULL;
    if (FAILED(CreateDXGIFactory1(&IID_IDXGIFactory1, (void**)&factory)) || !factory) {
        snprintf(err, err_cap, "CreateDXGIFactory1 falhou");
        return 0;
    }

    IDXGIAdapter1* chosen_adapter = NULL;
    int global_idx = 0;
    for (UINT ai = 0; !chosen_adapter; ++ai) {
        IDXGIAdapter1* ad = NULL;
        if (FAILED(IDXGIFactory1_EnumAdapters1(factory, ai, &ad)) || !ad) break;
        for (UINT oi = 0; ; ++oi) {
            IDXGIOutput* out = NULL;
            if (FAILED(IDXGIAdapter1_EnumOutputs(ad, oi, &out)) || !out) break;
            if (global_idx == monitor_idx) {
                DXGI_OUTPUT_DESC od;
                if (SUCCEEDED(IDXGIOutput_GetDesc(out, &od))) *out_rect = od.DesktopCoordinates;
                IDXGIOutput_QueryInterface(out, &IID_IDXGIOutput1, (void**)out_output1);
                IDXGIOutput_Release(out);
                chosen_adapter = ad;
                break;
            }
            IDXGIOutput_Release(out);
            global_idx++;
        }
        if (!chosen_adapter) IDXGIAdapter1_Release(ad);
    }
    if (!chosen_adapter) {
        IDXGIFactory1_EnumAdapters1(factory, 0, &chosen_adapter);
    }
    IDXGIFactory1_Release(factory);
    if (!chosen_adapter) {
        snprintf(err, err_cap, "Nenhum adaptador DXGI encontrado");
        return 0;
    }

    D3D_FEATURE_LEVEL levels[] = { D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0 };
    UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT | D3D11_CREATE_DEVICE_VIDEO_SUPPORT;
    HRESULT hr = D3D11CreateDevice(
        (IDXGIAdapter*)chosen_adapter, D3D_DRIVER_TYPE_UNKNOWN, NULL,
        flags, levels, 2, D3D11_SDK_VERSION,
        &p->device, NULL, &p->ctx
    );
    IDXGIAdapter1_Release(chosen_adapter);
    if (FAILED(hr) || !p->device || !p->ctx) {
        snprintf(err, err_cap, "D3D11CreateDevice falhou (0x%08lX)", (unsigned long)hr);
        return 0;
    }

    // Mildly elevate WDDM GPU priority (1, never 7) + cap frame latency so capture stays smooth
    // WITHOUT preempting foreground 3D games (e.g. Fortnite Festival @ 160 FPS).
    IDXGIDevice* dxgi_dev = NULL;
    if (SUCCEEDED(ID3D11Device_QueryInterface(p->device, &IID_IDXGIDevice, (void**)&dxgi_dev)) && dxgi_dev) {
        if (SUCCEEDED(IDXGIDevice_SetGPUThreadPriority(dxgi_dev, 1))) {
            p->gpu_prio_applied = 1;
        }
        IDXGIDevice_Release(dxgi_dev);
    }
    IDXGIDevice1* dxgi_dev1 = NULL;
    if (SUCCEEDED(ID3D11Device_QueryInterface(p->device, &IID_IDXGIDevice1, (void**)&dxgi_dev1)) && dxgi_dev1) {
        if (SUCCEEDED(IDXGIDevice1_SetMaximumFrameLatency(dxgi_dev1, 1))) {
            p->max_latency_applied = 1;
        }
        IDXGIDevice1_Release(dxgi_dev1);
    }

    ID3D11Multithread* mt = NULL;
    if (SUCCEEDED(ID3D11Device_QueryInterface(p->device, &IID_ID3D11Multithread, (void**)&mt)) && mt) {
        ID3D11Multithread_SetMultithreadProtected(mt, TRUE);
        ID3D11Multithread_Release(mt);
    }

    if (FAILED(ID3D11Device_QueryInterface(p->device, &IID_ID3D11VideoDevice, (void**)&p->vdev)) ||
        FAILED(ID3D11DeviceContext_QueryInterface(p->ctx, &IID_ID3D11VideoContext, (void**)&p->vctx))) {
        snprintf(err, err_cap, "ID3D11VideoDevice/Context indisponivel");
        d3d_release(p);
        return 0;
    }
    ID3D11VideoContext_QueryInterface(p->vctx, &IID_ID3D11VideoContext1, (void**)&p->vctx1);

    D3D11_TEXTURE2D_DESC ndesc;
    ZeroMemory(&ndesc, sizeof(ndesc));
    ndesc.Width = dst_w;
    ndesc.Height = dst_h;
    ndesc.MipLevels = 1;
    ndesc.ArraySize = 1;
    ndesc.Format = DXGI_FORMAT_NV12;
    ndesc.SampleDesc.Count = 1;
    ndesc.Usage = D3D11_USAGE_DEFAULT;
    ndesc.BindFlags = D3D11_BIND_RENDER_TARGET;
    for (int i = 0; i < NV12_POOL_LEN; ++i) {
        if (FAILED(ID3D11Device_CreateTexture2D(p->device, &ndesc, NULL, &p->nv12_pool[i]))) {
            snprintf(err, err_cap, "CreateTexture2D NV12 falhou");
            d3d_release(p);
            return 0;
        }
        p->nv12_in_use[i] = 0;
        p->nv12_obs[i].vtbl = &g_amf_surf_obs_vtbl;
        p->nv12_obs[i].in_use_flag = &p->nv12_in_use[i];
    }

    uint32_t init_sw = (uint32_t)((out_rect->right - out_rect->left) > 0 ? (out_rect->right - out_rect->left) : 1920);
    uint32_t init_sh = (uint32_t)((out_rect->bottom - out_rect->top) > 0 ? (out_rect->bottom - out_rect->top) : 1080);
    if (!d3d_setup_source_size(p, init_sw, init_sh, err, err_cap)) {
        d3d_release(p);
        return 0;
    }
    return 1;
}

static int is_cursor_visible_in_rect(RECT mon_rect, CURSORINFO* out_ci) {
    ZeroMemory(out_ci, sizeof(*out_ci));
    out_ci->cbSize = sizeof(*out_ci);
    if (!GetCursorInfo(out_ci) || !(out_ci->flags & CURSOR_SHOWING) || !out_ci->hCursor) return 0;
    if (out_ci->ptScreenPos.x < mon_rect.left || out_ci->ptScreenPos.x >= mon_rect.right ||
        out_ci->ptScreenPos.y < mon_rect.top  || out_ci->ptScreenPos.y >= mon_rect.bottom) return 0;
    return 1;
}

static void draw_cursor_on_surface(ID3D11Texture2D* tex, const CURSORINFO* ci, RECT mon_rect) {
    int hx = 0, hy = 0;
    ICONINFO ii;
    if (GetIconInfo(ci->hCursor, &ii)) {
        hx = (int)ii.xHotspot;
        hy = (int)ii.yHotspot;
        if (ii.hbmMask) DeleteObject(ii.hbmMask);
        if (ii.hbmColor) DeleteObject(ii.hbmColor);
    }

    IDXGISurface1* surf = NULL;
    if (SUCCEEDED(ID3D11Texture2D_QueryInterface(tex, &IID_IDXGISurface1, (void**)&surf)) && surf) {
        HDC hdc = NULL;
        if (SUCCEEDED(IDXGISurface1_GetDC(surf, FALSE, &hdc)) && hdc) {
            int x = ci->ptScreenPos.x - mon_rect.left - hx;
            int y = ci->ptScreenPos.y - mon_rect.top - hy;
            DrawIconEx(hdc, x, y, ci->hCursor, 0, 0, 0, NULL, DI_NORMAL);
            IDXGISurface1_ReleaseDC(surf, NULL);
        }
        IDXGISurface1_Release(surf);
    }
}

static int d3d_convert_bgra_to_nv12_slot(D3dPipeline* p, AmfState* amf_opt, int slot, int draw_cursor, RECT mon_rect) {
    CURSORINFO ci;
    int need_cursor = (draw_cursor && is_cursor_visible_in_rect(mon_rect, &ci)) ? 1 : 0;

    if (amf_opt && amf_opt->context) amf_opt->context->vtbl->LockDX11(amf_opt->context);

    ID3D11VideoProcessorInputView* in_view = p->bgra_in_view;
    if (need_cursor && d3d_ensure_cursor_surface(p)) {
        ID3D11DeviceContext_CopyResource(p->ctx, (ID3D11Resource*)p->cursor_bgra, (ID3D11Resource*)p->bgra_copy);
        draw_cursor_on_surface(p->cursor_bgra, &ci, mon_rect);
        in_view = p->cursor_in_view;
    }

    D3D11_VIDEO_PROCESSOR_STREAM st;
    ZeroMemory(&st, sizeof(st));
    st.Enable = TRUE;
    st.pInputSurface = in_view;

    HRESULT hr = ID3D11VideoContext_VideoProcessorBlt(p->vctx, p->vp, p->nv12_out_views[slot], 0, 1, &st);
    ID3D11DeviceContext_Flush(p->ctx);
    if (amf_opt && amf_opt->context) amf_opt->context->vtbl->UnlockDX11(amf_opt->context);

    return SUCCEEDED(hr) ? 1 : 0;
}

// ============================================================================
// Media Foundation Muxer + Optional MF Fallback Encoder
// ============================================================================

static UINT64 pack_u32_pair(UINT32 hi, UINT32 lo) {
    return ((UINT64)hi << 32) | (UINT64)lo;
}

static IMFMediaType* build_video_encoded_type(int codec, uint32_t w, uint32_t h, uint32_t fps, uint32_t bps, const uint8_t* extra, size_t extra_len) {
    IMFMediaType* mt = NULL;
    if (FAILED(MFCreateMediaType(&mt)) || !mt) return NULL;
    IMFMediaType_SetGUID(mt, &MF_MT_MAJOR_TYPE, &MFMediaType_Video);
    IMFMediaType_SetGUID(mt, &MF_MT_SUBTYPE, codec == 0 ? &MFVideoFormat_HEVC : &MFVideoFormat_H264);
    IMFMediaType_SetUINT32(mt, &MF_MT_AVG_BITRATE, bps);
    IMFMediaType_SetUINT32(mt, &MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
    IMFMediaType_SetUINT64(mt, &MF_MT_FRAME_SIZE, pack_u32_pair(w, h));
    IMFMediaType_SetUINT64(mt, &MF_MT_FRAME_RATE, pack_u32_pair(fps, 1));
    IMFMediaType_SetUINT64(mt, &MF_MT_PIXEL_ASPECT_RATIO, pack_u32_pair(1, 1));
    IMFMediaType_SetUINT32(mt, &MF_MT_MPEG2_PROFILE, codec == 0 ? eAVEncH265VProfile_Main_420_8 : eAVEncH264VProfile_High);
    IMFMediaType_SetUINT32(mt, &MF_MT_MAX_KEYFRAME_SPACING, fps * 2);
    IMFMediaType_SetUINT32(mt, &MF_MT_VIDEO_PRIMARIES, MFVideoPrimaries_BT709);
    IMFMediaType_SetUINT32(mt, &MF_MT_TRANSFER_FUNCTION, MFVideoTransFunc_709);
    IMFMediaType_SetUINT32(mt, &MF_MT_YUV_MATRIX, MFVideoTransferMatrix_BT709);
    IMFMediaType_SetUINT32(mt, &MF_MT_VIDEO_NOMINAL_RANGE, MFNominalRange_16_235);
    if (extra && extra_len > 0) {
        IMFMediaType_SetBlob(mt, &MF_MT_MPEG_SEQUENCE_HEADER, extra, (UINT32)extra_len);
    }
    return mt;
}

static IMFMediaType* build_video_nv12_type(uint32_t w, uint32_t h, uint32_t fps) {
    IMFMediaType* mt = NULL;
    if (FAILED(MFCreateMediaType(&mt)) || !mt) return NULL;
    IMFMediaType_SetGUID(mt, &MF_MT_MAJOR_TYPE, &MFMediaType_Video);
    IMFMediaType_SetGUID(mt, &MF_MT_SUBTYPE, &MFVideoFormat_NV12);
    IMFMediaType_SetUINT32(mt, &MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
    IMFMediaType_SetUINT64(mt, &MF_MT_FRAME_SIZE, pack_u32_pair(w, h));
    IMFMediaType_SetUINT64(mt, &MF_MT_FRAME_RATE, pack_u32_pair(fps, 1));
    IMFMediaType_SetUINT64(mt, &MF_MT_PIXEL_ASPECT_RATIO, pack_u32_pair(1, 1));
    IMFMediaType_SetUINT32(mt, &MF_MT_VIDEO_PRIMARIES, MFVideoPrimaries_BT709);
    IMFMediaType_SetUINT32(mt, &MF_MT_TRANSFER_FUNCTION, MFVideoTransFunc_709);
    IMFMediaType_SetUINT32(mt, &MF_MT_YUV_MATRIX, MFVideoTransferMatrix_BT709);
    IMFMediaType_SetUINT32(mt, &MF_MT_VIDEO_NOMINAL_RANGE, MFNominalRange_16_235);
    return mt;
}

static IMFMediaType* build_audio_aac_type(uint32_t kbps) {
    IMFMediaType* mt = NULL;
    if (FAILED(MFCreateMediaType(&mt)) || !mt) return NULL;
    IMFMediaType_SetGUID(mt, &MF_MT_MAJOR_TYPE, &MFMediaType_Audio);
    IMFMediaType_SetGUID(mt, &MF_MT_SUBTYPE, &MFAudioFormat_AAC);
    IMFMediaType_SetUINT32(mt, &MF_MT_AUDIO_BITS_PER_SAMPLE, AUDIO_BITS);
    IMFMediaType_SetUINT32(mt, &MF_MT_AUDIO_SAMPLES_PER_SECOND, AUDIO_SAMPLE_RATE);
    IMFMediaType_SetUINT32(mt, &MF_MT_AUDIO_NUM_CHANNELS, AUDIO_CHANNELS);
    IMFMediaType_SetUINT32(mt, &MF_MT_AUDIO_AVG_BYTES_PER_SECOND, (kbps * 1000) / 8);
    return mt;
}

static IMFMediaType* build_audio_pcm_type(void) {
    IMFMediaType* mt = NULL;
    if (FAILED(MFCreateMediaType(&mt)) || !mt) return NULL;
    UINT32 align = AUDIO_CHANNELS * (AUDIO_BITS / 8);
    IMFMediaType_SetGUID(mt, &MF_MT_MAJOR_TYPE, &MFMediaType_Audio);
    IMFMediaType_SetGUID(mt, &MF_MT_SUBTYPE, &MFAudioFormat_PCM);
    IMFMediaType_SetUINT32(mt, &MF_MT_AUDIO_BITS_PER_SAMPLE, AUDIO_BITS);
    IMFMediaType_SetUINT32(mt, &MF_MT_AUDIO_SAMPLES_PER_SECOND, AUDIO_SAMPLE_RATE);
    IMFMediaType_SetUINT32(mt, &MF_MT_AUDIO_NUM_CHANNELS, AUDIO_CHANNELS);
    IMFMediaType_SetUINT32(mt, &MF_MT_AUDIO_BLOCK_ALIGNMENT, align);
    IMFMediaType_SetUINT32(mt, &MF_MT_AUDIO_AVG_BYTES_PER_SECOND, AUDIO_SAMPLE_RATE * align);
    return mt;
}

typedef struct {
    int is_audio;
    int is_keyframe;
    int64_t pts_hns;
    int64_t dur_hns;
    uint8_t* data;
    size_t len;
} MuxPacket;

#define MUX_QUEUE_CAP 512

typedef struct {
    MuxPacket items[MUX_QUEUE_CAP];
    int head;
    int tail;
    int count;
    int max_depth;
    int eof;
    int write_error;
    uint64_t dropped_packets;
    uint64_t approx_bytes;
    CRITICAL_SECTION lock;
    CONDITION_VARIABLE cv_not_empty;
    HANDLE thread;
    int active;
} MuxAsyncQueue;

typedef struct {
    IMFSinkWriter* writer;
    IMFMediaSink* fmp4_sink;
    IMFDXGIDeviceManager* dxgi_mgr;
    DWORD video_stream;
    DWORD audio_stream;
    int has_audio;
    int use_amf;
    int used_fmp4;
    AmfState amf;
    int64_t frame_dur_hns;
    char desc[96];
    MuxAsyncQueue mq;
} MuxEncoder;

static int write_encoded_packet_sync(MuxEncoder* enc, const uint8_t* bytes, size_t len, int64_t pts_hns, int64_t dur_hns, int is_keyframe) {
    if (len == 0) return 1;
    IMFMediaBuffer* buf = NULL;
    if (FAILED(MFCreateMemoryBuffer((DWORD)len, &buf)) || !buf) return 0;
    BYTE* dst = NULL;
    if (FAILED(IMFMediaBuffer_Lock(buf, &dst, NULL, NULL))) { IMFMediaBuffer_Release(buf); return 0; }
    memcpy(dst, bytes, len);
    IMFMediaBuffer_Unlock(buf);
    IMFMediaBuffer_SetCurrentLength(buf, (DWORD)len);

    IMFSample* sample = NULL;
    if (FAILED(MFCreateSample(&sample)) || !sample) { IMFMediaBuffer_Release(buf); return 0; }
    IMFSample_AddBuffer(sample, buf);
    IMFSample_SetSampleTime(sample, pts_hns);
    IMFSample_SetSampleDuration(sample, dur_hns);
    if (is_keyframe) IMFSample_SetUINT32(sample, &MFSampleExtension_CleanPoint, 1);

    HRESULT hr = IMFSinkWriter_WriteSample(enc->writer, enc->video_stream, sample);
    IMFSample_Release(sample);
    IMFMediaBuffer_Release(buf);
    return SUCCEEDED(hr);
}

static int write_audio_packet_sync(MuxEncoder* enc, const uint8_t* pcm, size_t n_bytes, int64_t pts_hns, int64_t dur_hns) {
    if (!enc->has_audio || n_bytes == 0) return 1;
    IMFMediaBuffer* buf = NULL;
    if (FAILED(MFCreateMemoryBuffer((DWORD)n_bytes, &buf)) || !buf) return 0;
    BYTE* dst = NULL;
    if (FAILED(IMFMediaBuffer_Lock(buf, &dst, NULL, NULL))) { IMFMediaBuffer_Release(buf); return 0; }
    memcpy(dst, pcm, n_bytes);
    IMFMediaBuffer_Unlock(buf);
    IMFMediaBuffer_SetCurrentLength(buf, (DWORD)n_bytes);

    IMFSample* sample = NULL;
    if (FAILED(MFCreateSample(&sample)) || !sample) { IMFMediaBuffer_Release(buf); return 0; }
    IMFSample_AddBuffer(sample, buf);
    IMFSample_SetSampleTime(sample, pts_hns);
    IMFSample_SetSampleDuration(sample, dur_hns);
    HRESULT hr = IMFSinkWriter_WriteSample(enc->writer, enc->audio_stream, sample);
    IMFSample_Release(sample);
    IMFMediaBuffer_Release(buf);
    return SUCCEEDED(hr);
}

static DWORD WINAPI mux_writer_thread(LPVOID lp) {
    MuxEncoder* enc = (MuxEncoder*)lp;
    HRESULT com_hr = CoInitializeEx(NULL, COINIT_MULTITHREADED);
    HRESULT mf_hr = MFStartup(MF_VERSION, 0);

    for (;;) {
        MuxPacket pkt;
        ZeroMemory(&pkt, sizeof(pkt));
        EnterCriticalSection(&enc->mq.lock);
        while (enc->mq.count == 0 && !enc->mq.eof) {
            SleepConditionVariableCS(&enc->mq.cv_not_empty, &enc->mq.lock, 50);
        }
        if (enc->mq.count == 0 && enc->mq.eof) {
            LeaveCriticalSection(&enc->mq.lock);
            break;
        }
        pkt = enc->mq.items[enc->mq.head];
        enc->mq.head = (enc->mq.head + 1) % MUX_QUEUE_CAP;
        enc->mq.count--;
        LeaveCriticalSection(&enc->mq.lock);

        int ok = 1;
        if (!enc->mq.write_error) {
            if (pkt.is_audio) {
                ok = write_audio_packet_sync(enc, pkt.data, pkt.len, pkt.pts_hns, pkt.dur_hns);
            } else {
                ok = write_encoded_packet_sync(enc, pkt.data, pkt.len, pkt.pts_hns, pkt.dur_hns, pkt.is_keyframe);
            }
            if (!ok) {
                EnterCriticalSection(&enc->mq.lock);
                enc->mq.write_error = 1;
                LeaveCriticalSection(&enc->mq.lock);
            }
        }
        if (pkt.data) free(pkt.data);
    }

    if (SUCCEEDED(mf_hr)) MFShutdown();
    if (SUCCEEDED(com_hr)) CoUninitialize();
    return 0;
}

static int mux_queue_start(MuxEncoder* enc) {
    ZeroMemory(&enc->mq, sizeof(enc->mq));
    InitializeCriticalSection(&enc->mq.lock);
    InitializeConditionVariable(&enc->mq.cv_not_empty);
    enc->mq.thread = CreateThread(NULL, 0, mux_writer_thread, enc, 0, NULL);
    if (!enc->mq.thread) {
        DeleteCriticalSection(&enc->mq.lock);
        return 0;
    }
    enc->mq.active = 1;
    return 1;
}

static int mux_queue_push(MuxEncoder* enc, int is_audio, int is_keyframe, int64_t pts_hns, int64_t dur_hns, const uint8_t* bytes, size_t len) {
    if (len == 0) return 1;
    if (!enc->mq.active) {
        return is_audio
            ? write_audio_packet_sync(enc, bytes, len, pts_hns, dur_hns)
            : write_encoded_packet_sync(enc, bytes, len, pts_hns, dur_hns, is_keyframe);
    }
    uint8_t* copy = (uint8_t*)malloc(len);
    if (!copy) return 0;
    memcpy(copy, bytes, len);

    EnterCriticalSection(&enc->mq.lock);
    if (enc->mq.write_error) {
        LeaveCriticalSection(&enc->mq.lock);
        free(copy);
        return 0;
    }
    if (enc->mq.count >= MUX_QUEUE_CAP) {
        enc->mq.dropped_packets++;
        LeaveCriticalSection(&enc->mq.lock);
        free(copy);
        return 1;
    }
    MuxPacket* slot = &enc->mq.items[enc->mq.tail];
    slot->is_audio = is_audio;
    slot->is_keyframe = is_keyframe;
    slot->pts_hns = pts_hns;
    slot->dur_hns = dur_hns;
    slot->data = copy;
    slot->len = len;
    enc->mq.tail = (enc->mq.tail + 1) % MUX_QUEUE_CAP;
    enc->mq.count++;
    if (enc->mq.count > enc->mq.max_depth) enc->mq.max_depth = enc->mq.count;
    if (!is_audio) enc->mq.approx_bytes += (uint64_t)len;
    else enc->mq.approx_bytes += (uint64_t)(len / 12); // ~128kbps AAC estimate
    WakeConditionVariable(&enc->mq.cv_not_empty);
    LeaveCriticalSection(&enc->mq.lock);
    return 1;
}

static void mux_queue_stop_and_drain(MuxEncoder* enc) {
    if (!enc->mq.active) return;
    EnterCriticalSection(&enc->mq.lock);
    enc->mq.eof = 1;
    WakeConditionVariable(&enc->mq.cv_not_empty);
    LeaveCriticalSection(&enc->mq.lock);
    if (enc->mq.thread) {
        WaitForSingleObject(enc->mq.thread, 15000);
        CloseHandle(enc->mq.thread);
        enc->mq.thread = NULL;
    }
    // Free any remaining packets if thread timed out
    EnterCriticalSection(&enc->mq.lock);
    while (enc->mq.count > 0) {
        if (enc->mq.items[enc->mq.head].data) free(enc->mq.items[enc->mq.head].data);
        enc->mq.head = (enc->mq.head + 1) % MUX_QUEUE_CAP;
        enc->mq.count--;
    }
    LeaveCriticalSection(&enc->mq.lock);
    DeleteCriticalSection(&enc->mq.lock);
    enc->mq.active = 0;
}

static uint64_t mux_approx_bytes(MuxEncoder* enc) {
    if (!enc->mq.active) return 0;
    EnterCriticalSection(&enc->mq.lock);
    uint64_t b = enc->mq.approx_bytes;
    LeaveCriticalSection(&enc->mq.lock);
    return b;
}

static int write_encoded_packet(MuxEncoder* enc, const uint8_t* bytes, size_t len, int64_t pts_hns, int is_keyframe) {
    return mux_queue_push(enc, 0, is_keyframe, pts_hns, enc->frame_dur_hns, bytes, len);
}

static AMF_RESULT amf_poll_one(MuxEncoder* enc, int* write_ok) {
    AmfData* data = NULL;
    AMF_RESULT r = enc->amf.component->vtbl->QueryOutput(enc->amf.component, &data);
    if (r != AMF_OK || !data) return r;

    void* buf_raw = NULL;
    if (data->vtbl->QueryInterface(data, &IID_AMF_BUFFER, &buf_raw) == AMF_OK && buf_raw) {
        AmfData* abuf = (AmfData*)buf_raw;
        size_t sz = abuf->vtbl->GetSize(abuf);
        const uint8_t* ptr = (const uint8_t*)abuf->vtbl->GetNative(abuf);
        int64_t pts = data->vtbl->GetPts(data);
        AmfVariant tv = amf_v_empty();
        const wchar_t* prop = (enc->amf.codec == 0) ? L"HevcOutputDataType" : L"OutputDataType";
        int is_kf = 0;
        if (data->vtbl->GetProperty(data, prop, &tv) == AMF_OK && tv.type == AMF_VARIANT_INT64) {
            is_kf = (tv.val.int64_val == 0);
        }
        if (sz > 0 && ptr) {
            if (!write_encoded_packet(enc, ptr, sz, pts, is_kf)) *write_ok = 0;
        }
        abuf->vtbl->Release(abuf);
    }
    data->vtbl->Release(data);
    return AMF_OK;
}

static void amf_drain_available(MuxEncoder* enc, int* write_ok) {
    if (!enc->use_amf || !enc->amf.component) return;
    while (amf_poll_one(enc, write_ok) == AMF_OK) {}
}

// Acquire an NV12 slot that AMF is NOT currently reading (observer-tracked 16-slot pool)
static int d3d_acquire_free_nv12_slot(D3dPipeline* p, MuxEncoder* enc, int* out_waited, int* out_reclaimed, int* write_ok) {
    for (int pass = 0; pass < NV12_POOL_LEN; ++pass) {
        int idx = (p->next_slot + pass) % NV12_POOL_LEN;
        if (InterlockedCompareExchange(&p->nv12_in_use[idx], 0, 0) == 0) {
            p->next_slot = (idx + 1) % NV12_POOL_LEN;
            return idx;
        }
    }
    if (out_waited) *out_waited = 1;
    // Wait briefly while draining AMF outputs so completed surfaces release their slots
    for (int wait_iter = 0; wait_iter < 60; ++wait_iter) {
        amf_drain_available(enc, write_ok);
        for (int pass = 0; pass < NV12_POOL_LEN; ++pass) {
            int idx = (p->next_slot + pass) % NV12_POOL_LEN;
            if (InterlockedCompareExchange(&p->nv12_in_use[idx], 0, 0) == 0) {
                p->next_slot = (idx + 1) % NV12_POOL_LEN;
                return idx;
            }
        }
        Sleep(1);
    }
    // Defensive fallback: never deadlock if a driver fails to invoke observer
    int fallback = p->next_slot;
    p->next_slot = (fallback + 1) % NV12_POOL_LEN;
    InterlockedExchange(&p->nv12_in_use[fallback], 0);
    if (out_reclaimed) *out_reclaimed = 1;
    return fallback;
}

// Returns: 1 = OK, 2 = dropped frame (AMF_INPUT_FULL timeout, non-fatal), 0 = fatal error
static int encoder_write_video_slot(
    MuxEncoder* enc, D3dPipeline* pipe, int slot, int64_t pts_hns,
    int* out_full_retries, char* err, size_t err_cap
) {
    ID3D11Texture2D* nv12_tex = pipe->nv12_pool[slot];
    if (enc->use_amf) {
        AmfData* surf = NULL;
        InterlockedExchange(&pipe->nv12_in_use[slot], 1);
        enc->amf.context->vtbl->LockDX11(enc->amf.context);
        AMF_RESULT r = enc->amf.context->vtbl->CreateSurfaceFromDX11Native(
            enc->amf.context, (void*)nv12_tex, &surf, (void*)&pipe->nv12_obs[slot]
        );
        enc->amf.context->vtbl->UnlockDX11(enc->amf.context);
        if (r != AMF_OK || !surf) {
            InterlockedExchange(&pipe->nv12_in_use[slot], 0);
            snprintf(err, err_cap, "AMF CreateSurfaceFromDX11Native falhou (%d)", (int)r);
            return 0;
        }
        surf->vtbl->SetPts(surf, pts_hns);
        surf->vtbl->SetDuration(surf, enc->frame_dur_hns);

        int write_ok = 1;
        int retries = 0;
        // Eagerly drain any finished packets before submitting
        amf_drain_available(enc, &write_ok);
        for (;;) {
            AMF_RESULT sr = enc->amf.component->vtbl->SubmitInput(enc->amf.component, surf);
            if (sr == AMF_INPUT_FULL) {
                amf_drain_available(enc, &write_ok);
                if (++retries > 45) {
                    // Drop this single frame gracefully rather than stalling 200ms+ or aborting recording
                    surf->vtbl->Release(surf);
                    if (out_full_retries) *out_full_retries = retries;
                    return 2;
                }
                Sleep(1);
                continue;
            }
            if (sr != AMF_OK) {
                surf->vtbl->Release(surf);
                snprintf(err, err_cap, "AMF SubmitInput falhou (%d)", (int)sr);
                return 0;
            }
            break;
        }
        if (out_full_retries) *out_full_retries = retries;
        surf->vtbl->Release(surf);
        amf_drain_available(enc, &write_ok);
        if (!write_ok) {
            snprintf(err, err_cap, "WriteSample video AMF falhou");
            return 0;
        }
        return 1;
    } else {
        IMFMediaBuffer* buf = NULL;
        if (FAILED(MFCreateDXGISurfaceBuffer(&IID_ID3D11Texture2D, (IUnknown*)nv12_tex, 0, FALSE, &buf)) || !buf) {
            snprintf(err, err_cap, "MFCreateDXGISurfaceBuffer falhou");
            return 0;
        }
        DWORD len = 0;
        IMF2DBuffer* b2d = NULL;
        if (SUCCEEDED(IMFMediaBuffer_QueryInterface(buf, &IID_IMF2DBuffer, (void**)&b2d)) && b2d) {
            IMF2DBuffer_GetContiguousLength(b2d, &len);
            IMF2DBuffer_Release(b2d);
        }
        if (len == 0) IMFMediaBuffer_GetMaxLength(buf, &len);
        if (len > 0) IMFMediaBuffer_SetCurrentLength(buf, len);

        IMFSample* sample = NULL;
        if (FAILED(MFCreateSample(&sample)) || !sample) { IMFMediaBuffer_Release(buf); return 0; }
        IMFSample_AddBuffer(sample, buf);
        IMFSample_SetSampleTime(sample, pts_hns);
        IMFSample_SetSampleDuration(sample, enc->frame_dur_hns);
        HRESULT hr = IMFSinkWriter_WriteSample(enc->writer, enc->video_stream, sample);
        IMFSample_Release(sample);
        IMFMediaBuffer_Release(buf);
        if (FAILED(hr)) {
            snprintf(err, err_cap, "WriteSample video MF falhou (0x%08lX)", (unsigned long)hr);
            return 0;
        }
        return 1;
    }
}

static int encoder_write_audio(MuxEncoder* enc, const int16_t* pcm, size_t n_bytes, int64_t pts_hns, int64_t dur_hns) {
    if (!enc->has_audio || n_bytes == 0) return 1;
    return mux_queue_push(enc, 1, 0, pts_hns, dur_hns, (const uint8_t*)pcm, n_bytes);
}

static int encoder_init(MuxEncoder* enc, const wchar_t* out_path, ID3D11Device* dev, const FrRecConfig* cfg, int has_audio, char* err, size_t err_cap) {
    ZeroMemory(enc, sizeof(*enc));
    enc->has_audio = has_audio;
    enc->frame_dur_hns = 10000000LL / (cfg->fps > 0 ? cfg->fps : 60);

    char amf_err[128] = "";
    if (amf_init(&enc->amf, dev, cfg, amf_err, sizeof(amf_err))) {
        enc->use_amf = 1;
        strncpy(enc->desc, enc->amf.desc, sizeof(enc->desc) - 1);

        IMFAttributes* attrs = NULL;
        MFCreateAttributes(&attrs, 4);
        if (attrs) {
            IMFAttributes_SetUINT32(attrs, &MF_SINK_WRITER_DISABLE_THROTTLING, 1);
            IMFAttributes_SetUINT32(attrs, &MF_LOW_LATENCY, 0);
        }

        IMFMediaType* vtype = build_video_encoded_type(cfg->codec, (uint32_t)cfg->width, (uint32_t)cfg->height,
            (uint32_t)cfg->fps, (uint32_t)cfg->target_bps, enc->amf.extradata, enc->amf.extradata_len);
        IMFMediaType* atype = has_audio ? build_audio_aac_type((uint32_t)cfg->audio_bitrate_kbps) : NULL;

        // Only use Windows fMP4 media sink for H.264 (Windows FMPEG4MediaSink rejects HEVC with 0xC00D36B4)
        if (cfg->crash_safe_fmp4 && cfg->codec == 1) {
            IMFByteStream* bs = NULL;
            if (SUCCEEDED(MFCreateFile(MF_ACCESSMODE_READWRITE, MF_OPENMODE_DELETE_IF_EXIST, MF_FILEFLAGS_NONE, out_path, &bs)) && bs) {
                if (SUCCEEDED(MFCreateFMPEG4MediaSink(bs, vtype, atype, &enc->fmp4_sink)) && enc->fmp4_sink) {
                    if (SUCCEEDED(MFCreateSinkWriterFromMediaSink(enc->fmp4_sink, attrs, &enc->writer)) && enc->writer) {
                        enc->used_fmp4 = 1;
                        enc->video_stream = 0;
                        enc->audio_stream = 1;
                    } else {
                        IMFMediaSink_Release(enc->fmp4_sink);
                        enc->fmp4_sink = NULL;
                    }
                }
                IMFByteStream_Release(bs);
            }
        }

        if (!enc->writer) {
            HRESULT hr = MFCreateSinkWriterFromURL(out_path, NULL, attrs, &enc->writer);
            if (FAILED(hr) || !enc->writer) {
                snprintf(err, err_cap, "MFCreateSinkWriterFromURL falhou (0x%08lX)", (unsigned long)hr);
                if (vtype) IMFMediaType_Release(vtype);
                if (atype) IMFMediaType_Release(atype);
                if (attrs) IMFAttributes_Release(attrs);
                amf_shutdown_objects(&enc->amf);
                amf_unload_dll(&enc->amf);
                return 0;
            }
            if (FAILED(IMFSinkWriter_AddStream(enc->writer, vtype, &enc->video_stream))) {
                snprintf(err, err_cap, "AddStream video passthrough falhou");
                IMFMediaType_Release(vtype);
                if (atype) IMFMediaType_Release(atype);
                if (attrs) IMFAttributes_Release(attrs);
                IMFSinkWriter_Release(enc->writer); enc->writer = NULL;
                amf_shutdown_objects(&enc->amf);
                amf_unload_dll(&enc->amf);
                return 0;
            }
            if (has_audio && atype) {
                if (FAILED(IMFSinkWriter_AddStream(enc->writer, atype, &enc->audio_stream))) {
                    enc->has_audio = 0;
                }
            }
        }

        HRESULT hr = IMFSinkWriter_SetInputMediaType(enc->writer, enc->video_stream, vtype, NULL);
        IMFMediaType_Release(vtype);
        if (atype) IMFMediaType_Release(atype);
        if (attrs) IMFAttributes_Release(attrs);

        if (FAILED(hr)) {
            snprintf(err, err_cap, "SetInputMediaType video falhou (0x%08lX)", (unsigned long)hr);
            IMFSinkWriter_Release(enc->writer); enc->writer = NULL;
            if (enc->fmp4_sink) { IMFMediaSink_Release(enc->fmp4_sink); enc->fmp4_sink = NULL; }
            amf_shutdown_objects(&enc->amf);
            amf_unload_dll(&enc->amf);
            return 0;
        }
        if (enc->has_audio) {
            IMFMediaType* pcm = build_audio_pcm_type();
            if (!pcm || FAILED(IMFSinkWriter_SetInputMediaType(enc->writer, enc->audio_stream, pcm, NULL))) {
                enc->has_audio = 0;
            }
            if (pcm) IMFMediaType_Release(pcm);
        }
        if (FAILED(IMFSinkWriter_BeginWriting(enc->writer))) {
            snprintf(err, err_cap, "BeginWriting MP4 falhou");
            IMFSinkWriter_Release(enc->writer); enc->writer = NULL;
            if (enc->fmp4_sink) { IMFMediaSink_Release(enc->fmp4_sink); enc->fmp4_sink = NULL; }
            amf_shutdown_objects(&enc->amf);
            amf_unload_dll(&enc->amf);
            return 0;
        }
        // Decouple IMFSinkWriter disk/AAC/fMP4 I/O onto dedicated writer thread (zero capture thread stalls!)
        mux_queue_start(enc);
        return 1;
    }

    // Fallback: Media Foundation H.264 SinkWriter
    UINT reset_token = 0;
    if (SUCCEEDED(MFCreateDXGIDeviceManager(&reset_token, &enc->dxgi_mgr)) && enc->dxgi_mgr) {
        IMFDXGIDeviceManager_ResetDevice(enc->dxgi_mgr, (IUnknown*)dev, reset_token);
    }
    IMFAttributes* attrs = NULL;
    MFCreateAttributes(&attrs, 6);
    if (attrs) {
        if (enc->dxgi_mgr) IMFAttributes_SetUnknown(attrs, &MF_SINK_WRITER_D3D_MANAGER, (IUnknown*)enc->dxgi_mgr);
        IMFAttributes_SetUINT32(attrs, &MF_READWRITE_ENABLE_HARDWARE_TRANSFORMS, 1);
        IMFAttributes_SetUINT32(attrs, &MF_SINK_WRITER_DISABLE_THROTTLING, 1);
        IMFAttributes_SetUINT32(attrs, &MF_LOW_LATENCY, 0);
    }
    HRESULT hr = MFCreateSinkWriterFromURL(out_path, NULL, attrs, &enc->writer);
    if (attrs) IMFAttributes_Release(attrs);
    if (FAILED(hr) || !enc->writer) {
        snprintf(err, err_cap, "MF Fallback SinkWriter falhou (0x%08lX)", (unsigned long)hr);
        if (enc->dxgi_mgr) { IMFDXGIDeviceManager_Release(enc->dxgi_mgr); enc->dxgi_mgr = NULL; }
        return 0;
    }

    IMFMediaType* vout = build_video_encoded_type(1, (uint32_t)cfg->width, (uint32_t)cfg->height,
        (uint32_t)cfg->fps, (uint32_t)cfg->target_bps, NULL, 0);
    IMFMediaType* vin = build_video_nv12_type((uint32_t)cfg->width, (uint32_t)cfg->height, (uint32_t)cfg->fps);
    IMFSinkWriter_AddStream(enc->writer, vout, &enc->video_stream);
    if (has_audio) {
        IMFMediaType* aout = build_audio_aac_type((uint32_t)cfg->audio_bitrate_kbps);
        if (FAILED(IMFSinkWriter_AddStream(enc->writer, aout, &enc->audio_stream))) enc->has_audio = 0;
        if (aout) IMFMediaType_Release(aout);
    }
    hr = IMFSinkWriter_SetInputMediaType(enc->writer, enc->video_stream, vin, NULL);
    if (vout) IMFMediaType_Release(vout);
    if (vin) IMFMediaType_Release(vin);
    if (FAILED(hr)) {
        snprintf(err, err_cap, "MF Fallback SetInputMediaType NV12 falhou");
        IMFSinkWriter_Release(enc->writer); enc->writer = NULL;
        if (enc->dxgi_mgr) { IMFDXGIDeviceManager_Release(enc->dxgi_mgr); enc->dxgi_mgr = NULL; }
        return 0;
    }
    if (enc->has_audio) {
        IMFMediaType* pcm = build_audio_pcm_type();
        if (!pcm || FAILED(IMFSinkWriter_SetInputMediaType(enc->writer, enc->audio_stream, pcm, NULL))) enc->has_audio = 0;
        if (pcm) IMFMediaType_Release(pcm);
    }
    if (FAILED(IMFSinkWriter_BeginWriting(enc->writer))) {
        snprintf(err, err_cap, "MF Fallback BeginWriting falhou");
        IMFSinkWriter_Release(enc->writer); enc->writer = NULL;
        if (enc->dxgi_mgr) { IMFDXGIDeviceManager_Release(enc->dxgi_mgr); enc->dxgi_mgr = NULL; }
        return 0;
    }
    snprintf(enc->desc, sizeof(enc->desc), "MF H.264 (fallback)");
    return 1;
}

static void encoder_finalize_and_close(MuxEncoder* enc) {
    if (enc->use_amf && enc->amf.component) {
        enc->amf.component->vtbl->Drain(enc->amf.component);
        int ok = 1;
        for (int i = 0; i < 150; ++i) {
            AMF_RESULT r = amf_poll_one(enc, &ok);
            if (r == AMF_EOF) break;
            if (r == AMF_REPEAT) Sleep(2);
            else if (r != AMF_OK) break;
        }
        // Release AMF objects BEFORE releasing D3D11 device!
        amf_shutdown_objects(&enc->amf);
    }
    // Wait for async muxer writer thread to finish writing all queued packets BEFORE Finalize!
    mux_queue_stop_and_drain(enc);
    if (enc->writer) {
        IMFSinkWriter_Finalize(enc->writer);
        IMFSinkWriter_Release(enc->writer);
        enc->writer = NULL;
    }
    if (enc->fmp4_sink) {
        IMFMediaSink_Release(enc->fmp4_sink);
        enc->fmp4_sink = NULL;
    }
    if (enc->dxgi_mgr) {
        IMFDXGIDeviceManager_Release(enc->dxgi_mgr);
        enc->dxgi_mgr = NULL;
    }
}

// ============================================================================
// Async Recorder Session Controller (Zero UI Freeze!)
// ============================================================================

typedef struct {
    FrRecConfig cfg;
    wchar_t out_path_w[MAX_PATH * 2];
    char out_path_u8[MAX_PATH * 3];
    wchar_t win_hint_w[256];
    wchar_t sys_dev_w[256];
    wchar_t mic_dev_w[256];
} RecJob;

static CRITICAL_SECTION g_rec_lock;
static int g_rec_lock_init = 0;
static volatile LONG g_rec_state = FR_STATE_IDLE;
static volatile LONG g_stop_flag = 0;
static volatile LONG g_pause_flag = 0;
static HANDLE g_worker_thread = NULL;

static FrRecStats g_stats;
static char g_err_msg[512];
static char g_enc_desc[128];
static char g_out_path[MAX_PATH * 3];

static void ensure_rec_lock(void) {
    if (!g_rec_lock_init) {
        InitializeCriticalSection(&g_rec_lock);
        g_rec_lock_init = 1;
    }
}

static void notify_ui(void) {
    if (g_notify_hwnd && IsWindow(g_notify_hwnd)) {
        PostMessageW(g_notify_hwnd, WM_APP_REC_UPDATE, 0, 0);
    }
}

static void rec_set_error(const char* msg) {
    EnterCriticalSection(&g_rec_lock);
    strncpy(g_err_msg, msg ? msg : "", sizeof(g_err_msg) - 1);
    g_err_msg[sizeof(g_err_msg) - 1] = 0;
    g_stats.has_error = g_err_msg[0] ? 1 : 0;
    LeaveCriticalSection(&g_rec_lock);
}

static uint64_t get_file_size_w(const wchar_t* path) {
    WIN32_FILE_ATTRIBUTE_DATA fad;
    if (GetFileAttributesExW(path, GetFileExInfoStandard, &fad)) {
        return ((uint64_t)fad.nFileSizeHigh << 32) | fad.nFileSizeLow;
    }
    return 0;
}

static HWND find_window_strict(const wchar_t* hint) {
    if (!hint || !hint[0]) return NULL;
    WinList wl;
    collect_windows(&wl);
    // 1. Exact case-insensitive match first
    for (int i = 0; i < wl.count; ++i) {
        if (_wcsicmp(wl.items[i].title, hint) == 0) return wl.items[i].hwnd;
    }
    // 2. Substring match
    for (int i = 0; i < wl.count; ++i) {
        if (wstr_contains_ci(wl.items[i].title, hint)) return wl.items[i].hwnd;
    }
    // NEVER fallback silently to a random window!
    return NULL;
}

void* fr_find_window_by_hint_internal(const uint8_t* hint, size_t hint_len) {
    wchar_t wh[256];
    utf8_to_wide(hint, hint_len, wh, 256);
    return (void*)find_window_strict(wh);
}

static DWORD WINAPI recording_worker_thread(LPVOID lp) {
    RecJob* job = (RecJob*)lp;
    char err[512] = "";

    SessionLog slog;
    slog_init(&slog);
    uint8_t ts_buf[32] = {0};
    fr_local_timestamp(ts_buf, sizeof(ts_buf));
    slog_line(&slog, "=== BloodRec Session Log [%s] ===", (const char*)ts_buf);
    slog_line(&slog, "output=%s", job->out_path_u8);
    const char* rc_name = (job->cfg.rate_control == 2) ? "CQP" : ((job->cfg.rate_control == 1) ? "QVBR" : "VBR");
    slog_line(&slog, "config: codec=%s rc=%s qp=%d res_req=%dx%d fps=%d target_kbps=%d peak_kbps=%d source=%s mon=%d cursor=%d sys_audio=%d mic=%d fmp4=%d",
        job->cfg.codec == 0 ? "HEVC" : "H264", rc_name, job->cfg.cqp_qp,
        job->cfg.width, job->cfg.height, job->cfg.fps,
        job->cfg.target_bps / 1000, job->cfg.peak_bps / 1000,
        job->cfg.source_kind == 1 ? "Window" : "Monitor",
        job->cfg.monitor_index, job->cfg.capture_cursor,
        job->cfg.capture_sys_audio, job->cfg.capture_mic, job->cfg.crash_safe_fmp4);

    // Keep capture thread responsive without preempting foreground game's GameThread
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);
    MmcssGuard mmcss;
    ZeroMemory(&mmcss, sizeof(mmcss));

    HRESULT ro_hr = RoInitialize(RO_INIT_MULTITHREADED);
    HRESULT mf_hr = MFStartup(MF_VERSION, 0);
    if (FAILED(mf_hr)) {
        rec_set_error("MFStartup falhou");
        slog_line(&slog, "ERROR: MFStartup failed (0x%08lX)", (unsigned long)mf_hr);
        slog_flush_to_appdata(&slog); slog_free(&slog);
        mmcss_leave(&mmcss);
        InterlockedExchange(&g_rec_state, FR_STATE_IDLE);
        notify_ui();
        if (SUCCEEDED(ro_hr)) RoUninitialize();
        free(job);
        return 0;
    }

    // Ensure parent directory exists
    wchar_t parent[MAX_PATH * 2];
    wcsncpy(parent, job->out_path_w, MAX_PATH * 2 - 1);
    parent[MAX_PATH * 2 - 1] = 0;
    wchar_t* slash = wcsrchr(parent, L'\\');
    if (!slash) slash = wcsrchr(parent, L'/');
    if (slash) { *slash = 0; ensure_dir_recursive_w(parent); }

    // Resolve Native resolution (width == 0 || height == 0) before creating D3D pipeline
    int is_window_mode = (job->cfg.source_kind == 1);
    HWND pre_win_hwnd = NULL;
    if (is_window_mode) {
        pre_win_hwnd = find_window_strict(job->win_hint_w);
        if (!pre_win_hwnd) {
            uint8_t hint_u8[256];
            wide_to_utf8(job->win_hint_w, hint_u8, sizeof(hint_u8));
            snprintf(err, sizeof(err), "Janela '%s' nao encontrada. Abra o jogo ou mude para Tela inteira.",
                hint_u8[0] ? (char*)hint_u8 : "(vazia)");
            rec_set_error(err);
            slog_line(&slog, "ERROR: %s", err);
            slog_flush_to_appdata(&slog); slog_free(&slog);
            mmcss_leave(&mmcss);
            InterlockedExchange(&g_rec_state, FR_STATE_IDLE);
            notify_ui();
            MFShutdown();
            if (SUCCEEDED(ro_hr)) RoUninitialize();
            free(job);
            return 0;
        }
    }
    if (job->cfg.width <= 0 || job->cfg.height <= 0) {
        RECT r = { 0, 0, 1920, 1080 };
        if (is_window_mode && pre_win_hwnd) {
            GetClientRect(pre_win_hwnd, &r);
            if (r.right - r.left < 64 || r.bottom - r.top < 64) GetWindowRect(pre_win_hwnd, &r);
        } else {
            fr_get_monitor_rect_internal(job->cfg.monitor_index, &r);
        }
        int nw = (r.right - r.left) & ~1;
        int nh = (r.bottom - r.top) & ~1;
        if (nw < 320) nw = 320;
        if (nh < 240) nh = 240;
        if (nw > 3840) nw = 3840;
        if (nh > 2160) nh = 2160;
        job->cfg.width = nw;
        job->cfg.height = nh;
    }

    D3dPipeline pipe;
    IDXGIOutput1* output1 = NULL;
    RECT mon_rect = {0, 0, 1920, 1080};
    if (!d3d_init(&pipe, job->cfg.monitor_index, (uint32_t)job->cfg.width, (uint32_t)job->cfg.height,
                  (uint32_t)job->cfg.fps, &output1, &mon_rect, err, sizeof(err))) {
        rec_set_error(err);
        slog_line(&slog, "ERROR: d3d_init: %s", err);
        slog_flush_to_appdata(&slog); slog_free(&slog);
        mmcss_leave(&mmcss);
        InterlockedExchange(&g_rec_state, FR_STATE_IDLE);
        notify_ui();
        MFShutdown();
        if (SUCCEEDED(ro_hr)) RoUninitialize();
        free(job);
        return 0;
    }

    IDXGIOutputDuplication* dupl = NULL;
    WgcState wgc;
    ZeroMemory(&wgc, sizeof(wgc));

    if (!is_window_mode) {
        if (!output1) {
            rec_set_error("Monitor DXGI selecionado nao encontrado.");
            slog_line(&slog, "ERROR: Monitor DXGI selecionado nao encontrado.");
            slog_flush_to_appdata(&slog); slog_free(&slog);
            mmcss_leave(&mmcss);
            d3d_release(&pipe);
            InterlockedExchange(&g_rec_state, FR_STATE_IDLE);
            notify_ui();
            MFShutdown();
            if (SUCCEEDED(ro_hr)) RoUninitialize();
            free(job);
            return 0;
        }
        HRESULT dhr = IDXGIOutput1_DuplicateOutput(output1, (IUnknown*)pipe.device, &dupl);
        if (FAILED(dhr) || !dupl) {
            snprintf(err, sizeof(err), "DXGI DuplicateOutput falhou (0x%08lX)", (unsigned long)dhr);
            rec_set_error(err);
            slog_line(&slog, "ERROR: %s", err);
            slog_flush_to_appdata(&slog); slog_free(&slog);
            mmcss_leave(&mmcss);
            IDXGIOutput1_Release(output1);
            d3d_release(&pipe);
            InterlockedExchange(&g_rec_state, FR_STATE_IDLE);
            notify_ui();
            MFShutdown();
            if (SUCCEEDED(ro_hr)) RoUninitialize();
            free(job);
            return 0;
        }
    } else {
        if (output1) { IDXGIOutput1_Release(output1); output1 = NULL; }
        uint32_t sw = 0, sh = 0;
        if (!wgc_init(&wgc, pre_win_hwnd, pipe.device, job->cfg.capture_cursor, &sw, &sh, err, sizeof(err)) ||
            !d3d_setup_source_size(&pipe, sw, sh, err, sizeof(err))) {
            rec_set_error(err);
            slog_line(&slog, "ERROR: wgc_init: %s", err);
            slog_flush_to_appdata(&slog); slog_free(&slog);
            mmcss_leave(&mmcss);
            wgc_release(&wgc);
            d3d_release(&pipe);
            InterlockedExchange(&g_rec_state, FR_STATE_IDLE);
            notify_ui();
            MFShutdown();
            if (SUCCEEDED(ro_hr)) RoUninitialize();
            free(job);
            return 0;
        }
    }

    int has_audio = (job->cfg.capture_sys_audio || job->cfg.capture_mic) ? 1 : 0;
    MuxEncoder enc;
    if (!encoder_init(&enc, job->out_path_w, pipe.device, &job->cfg, has_audio, err, sizeof(err))) {
        rec_set_error(err);
        slog_line(&slog, "ERROR: encoder_init: %s", err);
        slog_flush_to_appdata(&slog); slog_free(&slog);
        mmcss_leave(&mmcss);
        if (dupl) IDXGIOutputDuplication_Release(dupl);
        if (output1) IDXGIOutput1_Release(output1);
        wgc_release(&wgc);
        d3d_release(&pipe);
        InterlockedExchange(&g_rec_state, FR_STATE_IDLE);
        notify_ui();
        MFShutdown();
        if (SUCCEEDED(ro_hr)) RoUninitialize();
        free(job);
        return 0;
    }

    slog_line(&slog, "runtime: encoder=%s used_fmp4=%d res_actual=%dx%d gpu_prio=%d max_latency=%d mmcss=%d nv12_pool=%d",
        enc.desc, enc.used_fmp4, job->cfg.width, job->cfg.height,
        pipe.gpu_prio_applied, pipe.max_latency_applied, mmcss.active, NV12_POOL_LEN);

    // Start WASAPI capture threads
    AudioRing loop_ring, mic_ring;
    ar_init(&loop_ring);
    ar_init(&mic_ring);
    volatile LONG audio_stop = 0;
    HANDLE h_loop_th = NULL, h_mic_th = NULL;

    if (job->cfg.capture_sys_audio) {
        AudioThreadArgs* a = (AudioThreadArgs*)calloc(1, sizeof(AudioThreadArgs));
        if (a) {
            a->is_loopback = 1;
            wcsncpy(a->dev_id, job->sys_dev_w, 255);
            float sg = (float)(job->cfg.sys_gain_percent > 0 ? job->cfg.sys_gain_percent : 100) / 100.0f;
            if (sg < 0.0f) sg = 0.0f;
            if (sg > 1.5f) sg = 1.5f;
            a->gain = sg;
            a->ring = &loop_ring;
            a->stop_flag = &audio_stop;
            h_loop_th = CreateThread(NULL, 0, wasapi_capture_thread, a, 0, NULL);
        }
    }
    if (job->cfg.capture_mic) {
        AudioThreadArgs* a = (AudioThreadArgs*)calloc(1, sizeof(AudioThreadArgs));
        if (a) {
            a->is_loopback = 0;
            wcsncpy(a->dev_id, job->mic_dev_w, 255);
            float g = (float)job->cfg.mic_gain_percent / 100.0f;
            if (g < 0.1f) g = 0.1f;
            if (g > 2.5f) g = 2.5f;
            a->gain = g;
            a->ring = &mic_ring;
            a->stop_flag = &audio_stop;
            h_mic_th = CreateThread(NULL, 0, wasapi_capture_thread, a, 0, NULL);
        }
    }

    // Publish live recording metadata
    EnterCriticalSection(&g_rec_lock);
    strncpy(g_enc_desc, enc.desc, sizeof(g_enc_desc) - 1);
    g_stats.used_fmp4 = enc.used_fmp4;
    LeaveCriticalSection(&g_rec_lock);

    InterlockedExchange(&g_rec_state, FR_STATE_RECORDING);
    notify_ui();

    timeBeginPeriod(1);
    LARGE_INTEGER qpf, qps;
    QueryPerformanceFrequency(&qpf);
    QueryPerformanceCounter(&qps);
    double start_cpu = process_cpu_time_secs();
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    double num_cpus = (double)(si.dwNumberOfProcessors > 0 ? si.dwNumberOfProcessors : 1);

    int64_t frame_iv_hns = 10000000LL / (job->cfg.fps > 0 ? job->cfg.fps : 60);
    double frame_iv_ms = (double)frame_iv_hns / 10000.0;
    const size_t audio_chunk_frames = AUDIO_SAMPLE_RATE / 100; // 10ms = 480 frames
    const int64_t audio_chunk_hns = 100000LL;
    int16_t pcm_buf[480 * AUDIO_CHANNELS];

    int64_t pause_accum_hns = 0;
    int64_t pause_start_hns = -1;
    int64_t next_v_pts = 0;
    int64_t next_a_pts = 0;
    int64_t last_emitted_v_pts = -1;
    int64_t next_dupl_retry_hns = 0;
    uint64_t frames_enc = 0;
    uint64_t frames_drop = 0;
    int64_t last_stat_hns = 0;
    int has_bgra_frame = 0;
    float smooth_sys_lvl = 0.0f;
    float smooth_mic_lvl = 0.0f;

    // Session telemetry counters
    uint64_t access_lost_count = 0;
    uint64_t amf_full_retries_total = 0;
    uint64_t amf_full_drops = 0;
    uint64_t pool_wait_count = 0;
    uint64_t pool_reclaim_count = 0;
    uint64_t stall_count = 0;
    uint64_t game_freeze_count = 0;
    int active_src_streak = 0;
    int dup_src_streak = 0;
    double dup_freeze_start_s = 0.0;
    double max_gap_ms = 0.0;
    double max_acq_ms = 0.0;
    double max_vp_ms = 0.0;
    double max_amf_ms = 0.0;
    double max_frame_total_ms = 0.0;

    // High-resolution waitable timer (Windows 10 1803+/11): sub-ms wakeups with 0% CPU busy-spin!
#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x00000002
#endif
    HANDLE h_wait_timer = CreateWaitableTimerExW(NULL, NULL, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);

    // Grab an initial frame up-front so static screens immediately have valid pixels
    if (!is_window_mode && dupl) {
        DXGI_OUTDUPL_FRAME_INFO finfo;
        IDXGIResource* res = NULL;
        if (SUCCEEDED(IDXGIOutputDuplication_AcquireNextFrame(dupl, 120, &finfo, &res))) {
            if (res) {
                ID3D11Texture2D* tex = NULL;
                if (SUCCEEDED(IDXGIResource_QueryInterface(res, &IID_ID3D11Texture2D, (void**)&tex)) && tex) {
                    D3D11_TEXTURE2D_DESC td;
                    ID3D11Texture2D_GetDesc(tex, &td);
                    if (d3d_setup_source_size(&pipe, td.Width, td.Height, err, sizeof(err))) {
                        if (enc.use_amf && enc.amf.context) enc.amf.context->vtbl->LockDX11(enc.amf.context);
                        ID3D11DeviceContext_CopyResource(pipe.ctx, (ID3D11Resource*)pipe.bgra_copy, (ID3D11Resource*)tex);
                        if (enc.use_amf && enc.amf.context) enc.amf.context->vtbl->UnlockDX11(enc.amf.context);
                        has_bgra_frame = 1;
                    }
                    ID3D11Texture2D_Release(tex);
                }
                IDXGIResource_Release(res);
            }
            IDXGIOutputDuplication_ReleaseFrame(dupl);
        }
    } else if (is_window_mode) {
        for (int tries = 0; tries < 20; ++tries) {
            __x_ABI_CWindows_CGraphics_CCapture_CIDirect3D11CaptureFrame* frame = NULL;
            if (SUCCEEDED(__x_ABI_CWindows_CGraphics_CCapture_CIDirect3D11CaptureFramePool_TryGetNextFrame(wgc.pool, &frame)) && frame) {
                __x_ABI_CWindows_CGraphics_CDirectX_CDirect3D11_CIDirect3DSurface* surf = NULL;
                if (SUCCEEDED(__x_ABI_CWindows_CGraphics_CCapture_CIDirect3D11CaptureFrame_get_Surface(frame, &surf)) && surf) {
                    FrIDirect3DDxgiInterfaceAccess* acc = NULL;
                    if (SUCCEEDED(IUnknown_QueryInterface((IUnknown*)surf, &FR_IID_IDirect3DDxgiInterfaceAccess, (void**)&acc)) && acc) {
                        ID3D11Texture2D* tex = NULL;
                        if (SUCCEEDED(acc->lpVtbl->GetInterface(acc, &IID_ID3D11Texture2D, (void**)&tex)) && tex) {
                            D3D11_TEXTURE2D_DESC td;
                            ID3D11Texture2D_GetDesc(tex, &td);
                            if (d3d_setup_source_size(&pipe, td.Width, td.Height, err, sizeof(err))) {
                                if (enc.use_amf && enc.amf.context) enc.amf.context->vtbl->LockDX11(enc.amf.context);
                                ID3D11DeviceContext_CopyResource(pipe.ctx, (ID3D11Resource*)pipe.bgra_copy, (ID3D11Resource*)tex);
                                if (enc.use_amf && enc.amf.context) enc.amf.context->vtbl->UnlockDX11(enc.amf.context);
                                has_bgra_frame = 1;
                            }
                            ID3D11Texture2D_Release(tex);
                        }
                        acc->lpVtbl->Release(acc);
                    }
                    __x_ABI_CWindows_CGraphics_CDirectX_CDirect3D11_CIDirect3DSurface_Release(surf);
                }
                __x_ABI_CWindows_CFoundation_CIClosable* cl = NULL;
                if (SUCCEEDED(IUnknown_QueryInterface((IUnknown*)frame, &IID___x_ABI_CWindows_CFoundation_CIClosable, (void**)&cl)) && cl) {
                    __x_ABI_CWindows_CFoundation_CIClosable_Close(cl);
                    __x_ABI_CWindows_CFoundation_CIClosable_Release(cl);
                }
                __x_ABI_CWindows_CGraphics_CCapture_CIDirect3D11CaptureFrame_Release(frame);
                if (has_bgra_frame) break;
            }
            Sleep(12);
        }
    }

    // Main recording loop
    while (!InterlockedCompareExchange(&g_stop_flag, 0, 0)) {
        LARGE_INTEGER now;
        QueryPerformanceCounter(&now);
        double elapsed_wall = (double)(now.QuadPart - qps.QuadPart) / (double)qpf.QuadPart;
        int64_t raw_now_hns = (int64_t)llround(elapsed_wall * 10000000.0);

        // Keep AMF output ring continuously drained every loop iteration
        int drain_ok = 1;
        amf_drain_available(&enc, &drain_ok);
        if (!drain_ok) {
            rec_set_error("WriteSample video AMF falhou durante drenagem");
            slog_line(&slog, "ERROR: t=%.3fs amf_drain WriteSample failed", elapsed_wall);
            break;
        }

        LONG paused = InterlockedCompareExchange(&g_pause_flag, 0, 0);
        if (paused) {
            if (pause_start_hns < 0) {
                pause_start_hns = raw_now_hns;
                InterlockedExchange(&g_rec_state, FR_STATE_PAUSED);
                notify_ui();
            }
            ar_clear(&loop_ring);
            ar_clear(&mic_ring);
            Sleep(20);
            continue;
        } else if (pause_start_hns >= 0) {
            int64_t pd = raw_now_hns - pause_start_hns;
            if (pd > 0) pause_accum_hns += pd;
            pause_start_hns = -1;
            ar_clear(&loop_ring);
            ar_clear(&mic_ring);
            int64_t resumed_hns = raw_now_hns - pause_accum_hns;
            if (resumed_hns > next_v_pts) next_v_pts = resumed_hns;
            if (resumed_hns > next_a_pts) next_a_pts = resumed_hns;
            last_emitted_v_pts = -1; // Don't count resume transition as a PTS stall
            InterlockedExchange(&g_rec_state, FR_STATE_RECORDING);
            notify_ui();
        }

        int64_t active_hns = raw_now_hns - pause_accum_hns;
        if (active_hns < 0) active_hns = 0;

        // Drain audio strictly aligned to active clock + track live VU levels
        if (enc.has_audio) {
            while (next_a_pts + audio_chunk_hns <= active_hns) {
                float spk = 0.0f, mpk = 0.0f;
                mix_audio_pcm16(&loop_ring, job->cfg.capture_sys_audio, &mic_ring, job->cfg.capture_mic, audio_chunk_frames, pcm_buf, &spk, &mpk);
                smooth_sys_lvl = spk > smooth_sys_lvl ? (smooth_sys_lvl * 0.4f + spk * 0.6f) : (smooth_sys_lvl * 0.85f + spk * 0.15f);
                smooth_mic_lvl = mpk > smooth_mic_lvl ? (smooth_mic_lvl * 0.4f + mpk * 0.6f) : (smooth_mic_lvl * 0.85f + mpk * 0.15f);
                if (!encoder_write_audio(&enc, pcm_buf, sizeof(pcm_buf), next_a_pts, audio_chunk_hns)) {
                    rec_set_error("Falha ao gravar amostra de audio AAC");
                    slog_line(&slog, "ERROR: t=%.3fs audio WriteSample failed", (double)active_hns / 10000000.0);
                    break;
                }
                next_a_pts += audio_chunk_hns;
            }
        }

        // Video frame cadence
        if (active_hns >= next_v_pts) {
            LARGE_INTEGER t_frame0, t_acq1, t_pool1, t_vp1, t_amf1;
            QueryPerformanceCounter(&t_frame0);
            int got_new_src = 0;

            int64_t behind = (active_hns - next_v_pts) / frame_iv_hns;
            if (behind >= 2) {
                frames_drop += (uint64_t)(behind - 1);
                next_v_pts += (behind - 1) * frame_iv_hns;
            }

            if (!is_window_mode) {
                if (!dupl && output1 && active_hns >= next_dupl_retry_hns) {
                    HRESULT rhr = IDXGIOutput1_DuplicateOutput(output1, (IUnknown*)pipe.device, &dupl);
                    if (FAILED(rhr)) {
                        next_dupl_retry_hns = active_hns + 1000000LL; // retry every 100ms without blocking!
                    }
                }
                if (dupl) {
                    DXGI_OUTDUPL_FRAME_INFO finfo;
                    IDXGIResource* res = NULL;
                    // Non-blocking acquire once we have a frame: never stall waiting on desktop VSync!
                    UINT wait_ms = has_bgra_frame ? 0 : 16;
                    HRESULT ahr = IDXGIOutputDuplication_AcquireNextFrame(dupl, wait_ms, &finfo, &res);
                    if (SUCCEEDED(ahr)) {
                        int has_pixels = (finfo.LastPresentTime.QuadPart != 0 || finfo.AccumulatedFrames > 0 || !has_bgra_frame) ? 1 : 0;
                        if (has_pixels && res) {
                            ID3D11Texture2D* tex = NULL;
                            if (SUCCEEDED(IDXGIResource_QueryInterface(res, &IID_ID3D11Texture2D, (void**)&tex)) && tex) {
                                D3D11_TEXTURE2D_DESC td;
                                ID3D11Texture2D_GetDesc(tex, &td);
                                if (d3d_setup_source_size(&pipe, td.Width, td.Height, err, sizeof(err))) {
                                    if (enc.use_amf && enc.amf.context) enc.amf.context->vtbl->LockDX11(enc.amf.context);
                                    ID3D11DeviceContext_CopyResource(pipe.ctx, (ID3D11Resource*)pipe.bgra_copy, (ID3D11Resource*)tex);
                                    if (enc.use_amf && enc.amf.context) enc.amf.context->vtbl->UnlockDX11(enc.amf.context);
                                    has_bgra_frame = 1;
                                    got_new_src = 1;
                                }
                                ID3D11Texture2D_Release(tex);
                            }
                        }
                        if (res) IDXGIResource_Release(res);
                        // Release DXGI desktop duplication frame IMMEDIATELY!
                        IDXGIOutputDuplication_ReleaseFrame(dupl);
                    } else if (ahr == DXGI_ERROR_ACCESS_LOST) {
                        IDXGIOutputDuplication_Release(dupl);
                        dupl = NULL;
                        access_lost_count++;
                        next_dupl_retry_hns = active_hns + 1000000LL; // 100ms non-blocking backoff
                        slog_line(&slog, "WARN: t=%.3fs DXGI_ERROR_ACCESS_LOST (#%llu) - reacquiring non-blocking",
                            (double)active_hns / 10000000.0, (unsigned long long)access_lost_count);
                    }
                }
            } else {
                if (!IsWindow(wgc.target_hwnd)) {
                    rec_set_error("A janela capturada foi fechada. Gravacao finalizada com seguranca.");
                    slog_line(&slog, "INFO: t=%.3fs target window closed", (double)active_hns / 10000000.0);
                    break;
                }
                for (int drain = 0; drain < 6; ++drain) {
                    __x_ABI_CWindows_CGraphics_CCapture_CIDirect3D11CaptureFrame* frame = NULL;
                    if (FAILED(__x_ABI_CWindows_CGraphics_CCapture_CIDirect3D11CaptureFramePool_TryGetNextFrame(wgc.pool, &frame)) || !frame) break;
                    struct __x_ABI_CWindows_CGraphics_CSizeInt32 csz = wgc.last_size;
                    __x_ABI_CWindows_CGraphics_CCapture_CIDirect3D11CaptureFrame_get_ContentSize(frame, &csz);
                    __x_ABI_CWindows_CGraphics_CDirectX_CDirect3D11_CIDirect3DSurface* surf = NULL;
                    if (SUCCEEDED(__x_ABI_CWindows_CGraphics_CCapture_CIDirect3D11CaptureFrame_get_Surface(frame, &surf)) && surf) {
                        FrIDirect3DDxgiInterfaceAccess* acc = NULL;
                        if (SUCCEEDED(IUnknown_QueryInterface((IUnknown*)surf, &FR_IID_IDirect3DDxgiInterfaceAccess, (void**)&acc)) && acc) {
                            ID3D11Texture2D* tex = NULL;
                            if (SUCCEEDED(acc->lpVtbl->GetInterface(acc, &IID_ID3D11Texture2D, (void**)&tex)) && tex) {
                                D3D11_TEXTURE2D_DESC td;
                                ID3D11Texture2D_GetDesc(tex, &td);
                                if (td.Width > 0 && td.Height > 0 && d3d_setup_source_size(&pipe, td.Width, td.Height, err, sizeof(err))) {
                                    if (enc.use_amf && enc.amf.context) enc.amf.context->vtbl->LockDX11(enc.amf.context);
                                    ID3D11DeviceContext_CopyResource(pipe.ctx, (ID3D11Resource*)pipe.bgra_copy, (ID3D11Resource*)tex);
                                    if (enc.use_amf && enc.amf.context) enc.amf.context->vtbl->UnlockDX11(enc.amf.context);
                                    has_bgra_frame = 1;
                                    got_new_src = 1;
                                }
                                ID3D11Texture2D_Release(tex);
                            }
                            acc->lpVtbl->Release(acc);
                        }
                        __x_ABI_CWindows_CGraphics_CDirectX_CDirect3D11_CIDirect3DSurface_Release(surf);
                    }
                    __x_ABI_CWindows_CFoundation_CIClosable* cl = NULL;
                    if (SUCCEEDED(IUnknown_QueryInterface((IUnknown*)frame, &IID___x_ABI_CWindows_CFoundation_CIClosable, (void**)&cl)) && cl) {
                        __x_ABI_CWindows_CFoundation_CIClosable_Close(cl);
                        __x_ABI_CWindows_CFoundation_CIClosable_Release(cl);
                    }
                    __x_ABI_CWindows_CGraphics_CCapture_CIDirect3D11CaptureFrame_Release(frame);

                    if (csz.Width > 0 && csz.Height > 0 && (csz.Width != wgc.last_size.Width || csz.Height != wgc.last_size.Height)) {
                        wgc.last_size = csz;
                        slog_line(&slog, "INFO: t=%.3fs WGC resize -> %dx%d",
                            (double)active_hns / 10000000.0, csz.Width, csz.Height);
                        __x_ABI_CWindows_CGraphics_CCapture_CIDirect3D11CaptureFramePool_Recreate(
                            wgc.pool, wgc.winrt_dev, DirectXPixelFormat_B8G8R8A8UIntNormalized, 2, csz);
                    }
                }
            }
            QueryPerformanceCounter(&t_acq1);

            // Detect external game/source freezes (when source stops presenting >= 100ms during active motion)
            if (got_new_src) {
                if (dup_src_streak >= 6 && active_src_streak >= 15) {
                    game_freeze_count++;
                    if (slog.stall_logged < slog.max_stalls) {
                        slog.stall_logged++;
                        slog_line(&slog, "SOURCE_FREEZE: t=%.3fs duration=%.1fms (source/game did not present %d frames; BloodRec kept pacing)",
                            dup_freeze_start_s, (double)dup_src_streak * frame_iv_ms, dup_src_streak);
                    }
                }
                dup_src_streak = 0;
                if (active_src_streak < 1000) active_src_streak++;
            } else if (has_bgra_frame) {
                if (dup_src_streak == 0) dup_freeze_start_s = (double)active_hns / 10000000.0;
                dup_src_streak++;
                if (dup_src_streak > 30) active_src_streak = 0; // static desktop, not an active game freeze
            }

            if (has_bgra_frame) {
                int waited_pool = 0, reclaimed_pool = 0, pool_write_ok = 1;
                int slot = d3d_acquire_free_nv12_slot(&pipe, &enc, &waited_pool, &reclaimed_pool, &pool_write_ok);
                if (waited_pool) pool_wait_count++;
                if (reclaimed_pool) pool_reclaim_count++;
                QueryPerformanceCounter(&t_pool1);

                if (!pool_write_ok) {
                    rec_set_error("WriteSample video AMF falhou durante espera de pool");
                    slog_line(&slog, "ERROR: t=%.3fs pool wait WriteSample failed", (double)active_hns / 10000000.0);
                    break;
                }

                // Always convert into a guaranteed-free NV12 slot (never re-submit an in-flight AMF texture!)
                int vp_ok = d3d_convert_bgra_to_nv12_slot(
                    &pipe, enc.use_amf ? &enc.amf : NULL, slot,
                    (!is_window_mode && job->cfg.capture_cursor) ? 1 : 0, mon_rect
                );
                QueryPerformanceCounter(&t_vp1);

                int full_retries = 0;
                int wr_res = 0;
                if (vp_ok) {
                    wr_res = encoder_write_video_slot(&enc, &pipe, slot, next_v_pts, &full_retries, err, sizeof(err));
                } else {
                    snprintf(err, sizeof(err), "VideoProcessorBlt falhou no slot %d", slot);
                }
                QueryPerformanceCounter(&t_amf1);

                if (full_retries > 0) amf_full_retries_total += (uint64_t)full_retries;

                if (wr_res == 0) {
                    rec_set_error(err);
                    slog_line(&slog, "ERROR: t=%.3fs video encode failed: %s", (double)active_hns / 10000000.0, err);
                    break;
                } else if (wr_res == 2) {
                    frames_drop++;
                    amf_full_drops++;
                    slog_line(&slog, "WARN: t=%.3fs AMF_INPUT_FULL dropped 1 frame (retries=%d)",
                        (double)active_hns / 10000000.0, full_retries);
                } else {
                    double gap_ms = (last_emitted_v_pts >= 0) ? ((double)(next_v_pts - last_emitted_v_pts) / 10000.0) : frame_iv_ms;
                    if (gap_ms > max_gap_ms) max_gap_ms = gap_ms;
                    last_emitted_v_pts = next_v_pts;
                    frames_enc++;

                    double acq_ms = qpc_ms(t_frame0, t_acq1, qpf);
                    double pool_ms = qpc_ms(t_acq1, t_pool1, qpf);
                    double vp_ms = qpc_ms(t_pool1, t_vp1, qpf);
                    double amf_ms = qpc_ms(t_vp1, t_amf1, qpf);
                    double tot_ms = qpc_ms(t_frame0, t_amf1, qpf);
                    if (acq_ms > max_acq_ms) max_acq_ms = acq_ms;
                    if (vp_ms > max_vp_ms) max_vp_ms = vp_ms;
                    if (amf_ms > max_amf_ms) max_amf_ms = amf_ms;
                    if (tot_ms > max_frame_total_ms) max_frame_total_ms = tot_ms;

                    if (gap_ms > frame_iv_ms * 1.75 || tot_ms > 18.0 || full_retries > 0 || waited_pool) {
                        stall_count++;
                        if (slog.stall_logged < slog.max_stalls) {
                            slog.stall_logged++;
                            slog_line(&slog, "STALL: t=%.3fs gap=%.1fms total=%.1fms (acq=%.1f pool=%.1f vp=%.1f amf=%.1f full_retries=%d behind=%lld)",
                                (double)active_hns / 10000000.0, gap_ms, tot_ms, acq_ms, pool_ms, vp_ms, amf_ms, full_retries, (long long)behind);
                        }
                    }
                }
            }
            next_v_pts += frame_iv_hns;
        } else {
            int64_t rem_hns = next_v_pts - active_hns;
            if (h_wait_timer && rem_hns > 5000LL) {
                // Sleep cleanly via high-resolution kernel timer (0.0% CPU busy-spin!)
                int64_t wait_hns = rem_hns - 3000LL;
                if (wait_hns > 40000LL) wait_hns = 40000LL; // cap at 4ms so audio & AMF drain stay responsive
                LARGE_INTEGER due;
                due.QuadPart = -wait_hns;
                SetWaitableTimer(h_wait_timer, &due, 0, NULL, NULL, FALSE);
                WaitForSingleObject(h_wait_timer, 5);
            } else if (rem_hns >= 15000LL) {
                Sleep(1);
            } else {
                Sleep(0);
            }
        }

        // Refresh live stats ~10x/sec using lock-free/RAM approximate file size (zero disk syscalls on capture thread!)
        if (active_hns - last_stat_hns >= 1000000LL) {
            last_stat_hns = active_hns;
            uint64_t fbytes = enc.mq.active ? mux_approx_bytes(&enc) : get_file_size_w(job->out_path_w);
            double secs = (double)active_hns / 10000000.0;
            double cpu_delta = process_cpu_time_secs() - start_cpu;
            if (cpu_delta < 0.0) cpu_delta = 0.0;
            EnterCriticalSection(&g_rec_lock);
            g_stats.elapsed_ms = (uint64_t)(active_hns / 10000);
            g_stats.frames_encoded = frames_enc;
            g_stats.frames_dropped = frames_drop;
            g_stats.file_bytes = fbytes;
            g_stats.actual_fps = secs > 0.2 ? ((double)frames_enc / secs) : 0.0;
            g_stats.avg_bitrate_kbps = secs > 0.2 ? (((double)fbytes * 8.0) / (secs * 1000.0)) : 0.0;
            g_stats.ram_mb = fr_process_memory_mb();
            g_stats.cpu_percent = elapsed_wall > 0.2 ? ((cpu_delta / (elapsed_wall * num_cpus)) * 100.0) : 0.0;
            g_stats.sys_audio_level = smooth_sys_lvl;
            g_stats.mic_audio_level = smooth_mic_lvl;
            LeaveCriticalSection(&g_rec_lock);
        }
    }

    // Flush trailing audio
    LARGE_INTEGER end_q;
    QueryPerformanceCounter(&end_q);
    double end_wall = (double)(end_q.QuadPart - qps.QuadPart) / (double)qpf.QuadPart;
    int64_t end_raw_hns = (int64_t)llround(end_wall * 10000000.0);
    if (pause_start_hns >= 0) pause_accum_hns += (end_raw_hns - pause_start_hns);
    int64_t final_hns = end_raw_hns - pause_accum_hns;
    if (final_hns < 0) final_hns = 0;

    if (enc.has_audio) {
        while (next_a_pts + audio_chunk_hns <= final_hns) {
            mix_audio_pcm16(&loop_ring, job->cfg.capture_sys_audio, &mic_ring, job->cfg.capture_mic, audio_chunk_frames, pcm_buf, NULL, NULL);
            encoder_write_audio(&enc, pcm_buf, sizeof(pcm_buf), next_a_pts, audio_chunk_hns);
            next_a_pts += audio_chunk_hns;
        }
    }

    InterlockedExchange(&audio_stop, 1);
    if (h_loop_th) { WaitForSingleObject(h_loop_th, 1500); CloseHandle(h_loop_th); }
    if (h_mic_th)  { WaitForSingleObject(h_mic_th, 1500);  CloseHandle(h_mic_th); }
    ar_destroy(&loop_ring);
    ar_destroy(&mic_ring);

    int mux_max_depth = enc.mq.max_depth;
    uint64_t mux_dropped = enc.mq.dropped_packets;

    // STRICT TEARDOWN ORDER: Drain AMF -> Terminate/Release AMF -> Drain Async Muxer -> Finalize MF -> Release Capture -> Release D3D11 -> FreeLibrary(amfrt64)
    encoder_finalize_and_close(&enc);
    if (dupl) IDXGIOutputDuplication_Release(dupl);
    if (output1) IDXGIOutput1_Release(output1);
    wgc_release(&wgc);
    d3d_release(&pipe);
    amf_unload_dll(&enc.amf);
    if (h_wait_timer) CloseHandle(h_wait_timer);
    timeEndPeriod(1);
    mmcss_leave(&mmcss);

    uint64_t final_bytes = get_file_size_w(job->out_path_w);
    double final_secs = (double)final_hns / 10000000.0;
    double cpu_delta = process_cpu_time_secs() - start_cpu;
    if (cpu_delta < 0.0) cpu_delta = 0.0;
    double final_fps = final_secs > 0.1 ? ((double)frames_enc / final_secs) : 0.0;
    double final_kbps = final_secs > 0.1 ? (((double)final_bytes * 8.0) / (final_secs * 1000.0)) : 0.0;
    double final_ram = fr_process_memory_mb();
    double final_cpu = end_wall > 0.1 ? ((cpu_delta / (end_wall * num_cpus)) * 100.0) : 0.0;

    slog_line(&slog, "summary: duration=%.2fs frames=%llu dropped=%llu avg_fps=%.2f max_gap=%.1fms stalls=%llu",
        final_secs, (unsigned long long)frames_enc, (unsigned long long)frames_drop,
        final_fps, max_gap_ms, (unsigned long long)stall_count);
    slog_line(&slog, "stages_max_ms: acq=%.2f vp=%.2f amf=%.2f total=%.2f",
        max_acq_ms, max_vp_ms, max_amf_ms, max_frame_total_ms);
    slog_line(&slog, "events: access_lost=%llu amf_full_retries=%llu amf_full_drops=%llu pool_waits=%llu pool_reclaims=%llu mux_max_q=%d mux_drops=%llu source_freezes=%llu",
        (unsigned long long)access_lost_count, (unsigned long long)amf_full_retries_total,
        (unsigned long long)amf_full_drops, (unsigned long long)pool_wait_count,
        (unsigned long long)pool_reclaim_count, mux_max_depth, (unsigned long long)mux_dropped,
        (unsigned long long)game_freeze_count);
    slog_line(&slog, "output_stats: size_bytes=%llu avg_kbps=%.1f cpu=%.2f%% ram=%.1fMB",
        (unsigned long long)final_bytes, final_kbps, final_cpu, final_ram);
    slog_flush_to_appdata(&slog);
    slog_free(&slog);

    EnterCriticalSection(&g_rec_lock);
    g_stats.elapsed_ms = (uint64_t)(final_hns / 10000);
    g_stats.frames_encoded = frames_enc;
    g_stats.frames_dropped = frames_drop;
    g_stats.file_bytes = final_bytes;
    g_stats.actual_fps = final_fps;
    g_stats.avg_bitrate_kbps = final_kbps;
    g_stats.ram_mb = final_ram;
    g_stats.cpu_percent = final_cpu;
    LeaveCriticalSection(&g_rec_lock);

    InterlockedExchange(&g_rec_state, FR_STATE_IDLE);
    notify_ui();

    MFShutdown();
    if (SUCCEEDED(ro_hr)) RoUninitialize();
    free(job);
    return 0;
}

int32_t fr_rec_start(
    const FrRecConfig* cfg,
    const uint8_t* out_path, size_t out_path_len,
    const uint8_t* win_hint, size_t win_hint_len,
    const uint8_t* sys_dev, size_t sys_dev_len,
    const uint8_t* mic_dev, size_t mic_dev_len
) {
    ensure_rec_lock();
    if (InterlockedCompareExchange(&g_rec_state, FR_STATE_STARTING, FR_STATE_IDLE) != FR_STATE_IDLE) {
        return 0;
    }

    // Reap previous thread handle if any
    if (g_worker_thread) {
        WaitForSingleObject(g_worker_thread, 2000);
        CloseHandle(g_worker_thread);
        g_worker_thread = NULL;
    }

    RecJob* job = (RecJob*)calloc(1, sizeof(RecJob));
    if (!job) {
        InterlockedExchange(&g_rec_state, FR_STATE_IDLE);
        return 0;
    }
    job->cfg = *cfg;
    utf8_to_wide(out_path, out_path_len, job->out_path_w, MAX_PATH * 2);
    size_t clen = out_path_len < sizeof(job->out_path_u8) - 1 ? out_path_len : sizeof(job->out_path_u8) - 1;
    if (out_path && clen > 0) memcpy(job->out_path_u8, out_path, clen);
    utf8_to_wide(win_hint, win_hint_len, job->win_hint_w, 256);
    utf8_to_wide(sys_dev, sys_dev_len, job->sys_dev_w, 256);
    utf8_to_wide(mic_dev, mic_dev_len, job->mic_dev_w, 256);

    InterlockedExchange(&g_stop_flag, 0);
    InterlockedExchange(&g_pause_flag, 0);

    EnterCriticalSection(&g_rec_lock);
    ZeroMemory(&g_stats, sizeof(g_stats));
    g_stats.state = FR_STATE_STARTING;
    g_err_msg[0] = 0;
    g_enc_desc[0] = 0;
    strncpy(g_out_path, job->out_path_u8, sizeof(g_out_path) - 1);
    g_out_path[sizeof(g_out_path) - 1] = 0;
    LeaveCriticalSection(&g_rec_lock);

    g_worker_thread = CreateThread(NULL, 0, recording_worker_thread, job, 0, NULL);
    if (!g_worker_thread) {
        free(job);
        rec_set_error("Falha ao criar thread de gravacao");
        InterlockedExchange(&g_rec_state, FR_STATE_IDLE);
        return 0;
    }
    return 1;
}

int32_t fr_rec_stop_async(void) {
    LONG cur = InterlockedCompareExchange(&g_rec_state, 0, 0);
    if (cur == FR_STATE_IDLE) return 0;
    InterlockedExchange(&g_stop_flag, 1);
    if (cur == FR_STATE_RECORDING || cur == FR_STATE_PAUSED || cur == FR_STATE_STARTING) {
        InterlockedExchange(&g_rec_state, FR_STATE_STOPPING);
    }
    return 1;
}

int32_t fr_rec_wait_idle(uint32_t timeout_ms) {
    if (g_worker_thread) {
        DWORD r = WaitForSingleObject(g_worker_thread, timeout_ms);
        if (r == WAIT_OBJECT_0) {
            CloseHandle(g_worker_thread);
            g_worker_thread = NULL;
            return 1;
        }
        return 0;
    }
    return (InterlockedCompareExchange(&g_rec_state, 0, 0) == FR_STATE_IDLE) ? 1 : 0;
}

void fr_rec_set_paused(int32_t paused) {
    InterlockedExchange(&g_pause_flag, paused ? 1 : 0);
}

int32_t fr_rec_get_state(void) {
    return (int32_t)InterlockedCompareExchange(&g_rec_state, 0, 0);
}

int32_t fr_rec_get_stats(
    FrRecStats* out_stats,
    uint8_t* err_buf, size_t err_cap, size_t* err_len,
    uint8_t* enc_buf, size_t enc_cap, size_t* enc_len,
    uint8_t* path_buf, size_t path_cap, size_t* path_len
) {
    ensure_rec_lock();
    EnterCriticalSection(&g_rec_lock);
    if (out_stats) {
        *out_stats = g_stats;
        out_stats->state = (int32_t)InterlockedCompareExchange(&g_rec_state, 0, 0);
    }
    if (err_buf && err_cap > 0) {
        size_t n = strlen(g_err_msg);
        if (n >= err_cap) n = err_cap - 1;
        memcpy(err_buf, g_err_msg, n);
        err_buf[n] = 0;
        if (err_len) *err_len = n;
    }
    if (enc_buf && enc_cap > 0) {
        size_t n = strlen(g_enc_desc);
        if (n >= enc_cap) n = enc_cap - 1;
        memcpy(enc_buf, g_enc_desc, n);
        enc_buf[n] = 0;
        if (enc_len) *enc_len = n;
    }
    if (path_buf && path_cap > 0) {
        size_t n = strlen(g_out_path);
        if (n >= path_cap) n = path_cap - 1;
        memcpy(path_buf, g_out_path, n);
        path_buf[n] = 0;
        if (path_len) *path_len = n;
    }
    LeaveCriticalSection(&g_rec_lock);
    return 1;
}

static size_t copy_str_field(const char* src, uint8_t* buf, size_t cap) {
    ensure_rec_lock();
    EnterCriticalSection(&g_rec_lock);
    size_t n = strlen(src);
    if (buf && cap > 0) {
        if (n >= cap) n = cap - 1;
        memcpy(buf, src, n);
        buf[n] = 0;
    } else {
        n = 0;
    }
    LeaveCriticalSection(&g_rec_lock);
    return n;
}

size_t fr_rec_get_error(uint8_t* buf, size_t cap) { return copy_str_field(g_err_msg, buf, cap); }
size_t fr_rec_get_encoder(uint8_t* buf, size_t cap) { return copy_str_field(g_enc_desc, buf, cap); }
size_t fr_rec_get_output_path(uint8_t* buf, size_t cap) { return copy_str_field(g_out_path, buf, cap); }

// ============================================================================
// Video File Picker & Async AV1 Post-Compression Engine (SVT-AV1 10-bit)
// ============================================================================

size_t fr_pick_video_file(const uint8_t* initial_dir, size_t dir_len, uint8_t* out_buf, size_t out_cap) {
    if (!out_buf || out_cap == 0) return 0;
    IFileOpenDialog* dlg = NULL;
    HRESULT hr = CoCreateInstance(&CLSID_FileOpenDialog, NULL, CLSCTX_ALL, &IID_IFileOpenDialog, (void**)&dlg);
    if (FAILED(hr) || !dlg) return 0;
    DWORD opts = 0;
    IFileOpenDialog_GetOptions(dlg, &opts);
    IFileOpenDialog_SetOptions(dlg, opts | FOS_FILEMUSTEXIST | FOS_FORCEFILESYSTEM);
    IFileOpenDialog_SetTitle(dlg, g_rec_lang_en
        ? L"Select video to compress to AV1"
        : L"Selecionar v\x00ED" L"deo para compactar em AV1");

    static const COMDLG_FILTERSPEC filters_pt[2] = {
        { L"V\x00ED" L"deos (*.mp4;*.mkv;*.mov)", L"*.mp4;*.mkv;*.mov" },
        { L"Todos os arquivos (*.*)", L"*.*" }
    };
    static const COMDLG_FILTERSPEC filters_en[2] = {
        { L"Videos (*.mp4;*.mkv;*.mov)", L"*.mp4;*.mkv;*.mov" },
        { L"All files (*.*)", L"*.*" }
    };
    IFileOpenDialog_SetFileTypes(dlg, 2, g_rec_lang_en ? filters_en : filters_pt);
    IFileOpenDialog_SetFileTypeIndex(dlg, 1);

    if (initial_dir && dir_len > 0) {
        wchar_t wdir[MAX_PATH * 2];
        utf8_to_wide(initial_dir, dir_len, wdir, MAX_PATH * 2);
        if (wdir[0]) {
            IShellItem* folder_item = NULL;
            if (SUCCEEDED(SHCreateItemFromParsingName(wdir, NULL, &IID_IShellItem, (void**)&folder_item)) && folder_item) {
                IFileOpenDialog_SetFolder(dlg, folder_item);
                IShellItem_Release(folder_item);
            }
        }
    }

    size_t written = 0;
    if (SUCCEEDED(IFileOpenDialog_Show(dlg, g_notify_hwnd))) {
        IShellItem* item = NULL;
        if (SUCCEEDED(IFileOpenDialog_GetResult(dlg, &item)) && item) {
            PWSTR pwsz = NULL;
            if (SUCCEEDED(IShellItem_GetDisplayName(item, SIGDN_FILESYSPATH, &pwsz)) && pwsz) {
                written = wide_to_utf8(pwsz, out_buf, out_cap);
                CoTaskMemFree(pwsz);
            }
            IShellItem_Release(item);
        }
    }
    IFileOpenDialog_Release(dlg);
    return written;
}

typedef struct {
    wchar_t in_path_w[MAX_PATH * 2];
    wchar_t out_path_w[MAX_PATH * 2];
    wchar_t tmp_path_w[MAX_PATH * 2];
    char out_path_u8[MAX_PATH * 3];
    int32_t crf;
    int32_t preset;
} CompressJob;

static CRITICAL_SECTION g_cmp_lock;
static int g_cmp_lock_init = 0;
static volatile LONG g_cmp_cancel = 0;
static HANDLE g_cmp_thread = NULL;
static HANDLE g_cmp_proc = NULL;
static FrCompressStatus g_cmp_st;
static char g_cmp_out_path[MAX_PATH * 3];
static char g_cmp_err[512];

static void ensure_cmp_lock(void) {
    if (!g_cmp_lock_init) {
        InitializeCriticalSection(&g_cmp_lock);
        g_cmp_lock_init = 1;
    }
}

static double probe_video_duration_secs_w(const wchar_t* path_w) {
    SECURITY_ATTRIBUTES sa;
    ZeroMemory(&sa, sizeof(sa));
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;

    HANDLE hRead = NULL, hWrite = NULL;
    if (!CreatePipe(&hRead, &hWrite, &sa, 0)) return 0.0;
    SetHandleInformation(hRead, HANDLE_FLAG_INHERIT, 0);

    wchar_t cmd[MAX_PATH * 3];
    swprintf(cmd, MAX_PATH * 3,
        L"ffprobe -v error -show_entries format=duration -of csv=p=0 \"%s\"", path_w);

    STARTUPINFOW si;
    ZeroMemory(&si, sizeof(si));
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    si.hStdOutput = hWrite;
    si.hStdError = hWrite;

    PROCESS_INFORMATION pi;
    ZeroMemory(&pi, sizeof(pi));
    double dur = 0.0;
    if (CreateProcessW(NULL, cmd, NULL, NULL, TRUE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) {
        CloseHandle(hWrite);
        hWrite = NULL;
        char buf[128];
        DWORD tot = 0, rd = 0;
        while (tot < sizeof(buf) - 1 && ReadFile(hRead, buf + tot, (DWORD)(sizeof(buf) - 1 - tot), &rd, NULL) && rd > 0) {
            tot += rd;
        }
        buf[tot] = 0;
        WaitForSingleObject(pi.hProcess, 4000);
        CloseHandle(pi.hProcess);
        CloseHandle(pi.hThread);
        double v = atof(buf);
        if (v > 0.05 && v < 86400.0) dur = v;
    }
    if (hWrite) CloseHandle(hWrite);
    CloseHandle(hRead);
    return dur;
}

static void build_av1_paths_w(const wchar_t* in_w, wchar_t* out_w, size_t out_cap, wchar_t* tmp_w, size_t tmp_cap) {
    wchar_t base[MAX_PATH * 2];
    wcsncpy(base, in_w, MAX_PATH * 2 - 1);
    base[MAX_PATH * 2 - 1] = 0;
    wchar_t* dot = wcsrchr(base, L'.');
    wchar_t* slash = wcsrchr(base, L'\\');
    if (dot && (!slash || dot > slash)) *dot = 0;
    swprintf(out_w, out_cap, L"%s_av1.mp4", base);
    swprintf(tmp_w, tmp_cap, L"%s_av1.tmp.mp4", base);
}

static DWORD WINAPI compress_worker_thread(LPVOID lp) {
    CompressJob* job = (CompressJob*)lp;
    uint64_t in_bytes = get_file_size_w(job->in_path_w);
    if (in_bytes == 0) {
        EnterCriticalSection(&g_cmp_lock);
        g_cmp_st.state = FR_CMP_ERROR;
        strncpy(g_cmp_err, "Arquivo de video nao encontrado ou vazio.", sizeof(g_cmp_err) - 1);
        LeaveCriticalSection(&g_cmp_lock);
        notify_ui();
        free(job);
        return 0;
    }

    double dur_s = probe_video_duration_secs_w(job->in_path_w);
    double dur_us = dur_s > 0.05 ? (dur_s * 1000000.0) : 0.0;

    EnterCriticalSection(&g_cmp_lock);
    g_cmp_st.in_bytes = in_bytes;
    g_cmp_st.out_bytes = 0;
    g_cmp_st.progress = 0.0f;
    LeaveCriticalSection(&g_cmp_lock);

    SECURITY_ATTRIBUTES sa;
    ZeroMemory(&sa, sizeof(sa));
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;
    HANDLE hRead = NULL, hWrite = NULL;
    if (!CreatePipe(&hRead, &hWrite, &sa, 0)) {
        EnterCriticalSection(&g_cmp_lock);
        g_cmp_st.state = FR_CMP_ERROR;
        strncpy(g_cmp_err, "Falha ao criar pipe para FFmpeg.", sizeof(g_cmp_err) - 1);
        LeaveCriticalSection(&g_cmp_lock);
        notify_ui();
        free(job);
        return 0;
    }
    SetHandleInformation(hRead, HANDLE_FLAG_INHERIT, 0);

    wchar_t cmd[MAX_PATH * 5];
    swprintf(cmd, MAX_PATH * 5,
        L"ffmpeg -y -hide_banner -loglevel error -i \"%s\" "
        L"-c:v libsvtav1 -pix_fmt yuv420p10le -crf %d -preset %d "
        L"-svtav1-params tune=0:film-grain=0 -g 120 "
        L"-c:a copy -movflags +faststart -progress pipe:1 -nostats \"%s\"",
        job->in_path_w, (int)job->crf, (int)job->preset, job->tmp_path_w);

    STARTUPINFOW si;
    ZeroMemory(&si, sizeof(si));
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    si.hStdOutput = hWrite;
    si.hStdError = hWrite;

    PROCESS_INFORMATION pi;
    ZeroMemory(&pi, sizeof(pi));
    BOOL ok = CreateProcessW(
        NULL, cmd, NULL, NULL, TRUE,
        CREATE_NO_WINDOW | BELOW_NORMAL_PRIORITY_CLASS,
        NULL, NULL, &si, &pi
    );
    CloseHandle(hWrite);

    if (!ok) {
        CloseHandle(hRead);
        EnterCriticalSection(&g_cmp_lock);
        g_cmp_st.state = FR_CMP_ERROR;
        strncpy(g_cmp_err, "FFmpeg nao encontrado no PATH para compactacao AV1.", sizeof(g_cmp_err) - 1);
        LeaveCriticalSection(&g_cmp_lock);
        notify_ui();
        free(job);
        return 0;
    }

    EnterCriticalSection(&g_cmp_lock);
    g_cmp_proc = pi.hProcess;
    LeaveCriticalSection(&g_cmp_lock);

    char chunk[512];
    char line[256];
    size_t line_len = 0;
    char last_err_line[256] = "";
    DWORD rd = 0;
    while (ReadFile(hRead, chunk, sizeof(chunk), &rd, NULL) && rd > 0) {
        for (DWORD i = 0; i < rd; ++i) {
            char c = chunk[i];
            if (c == '\r') continue;
            if (c == '\n') {
                line[line_len] = 0;
                if (strncmp(line, "out_time_us=", 12) == 0 || strncmp(line, "out_time_ms=", 12) == 0) {
                    int64_t tus = _atoi64(line + 12);
                    if (dur_us > 0.0 && tus >= 0) {
                        float pct = (float)((double)tus / dur_us);
                        if (pct < 0.0f) pct = 0.0f;
                        if (pct > 0.99f) pct = 0.99f;
                        EnterCriticalSection(&g_cmp_lock);
                        g_cmp_st.progress = pct;
                        LeaveCriticalSection(&g_cmp_lock);
                    }
                } else if (strncmp(line, "progress=end", 12) == 0) {
                    EnterCriticalSection(&g_cmp_lock);
                    g_cmp_st.progress = 1.0f;
                    LeaveCriticalSection(&g_cmp_lock);
                } else if (line_len > 0 && strchr(line, '=') == NULL) {
                    strncpy(last_err_line, line, sizeof(last_err_line) - 1);
                    last_err_line[sizeof(last_err_line) - 1] = 0;
                }
                line_len = 0;
            } else if (line_len + 1 < sizeof(line)) {
                line[line_len++] = c;
            }
        }
    }
    CloseHandle(hRead);

    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD exit_code = 1;
    GetExitCodeProcess(pi.hProcess, &exit_code);

    EnterCriticalSection(&g_cmp_lock);
    g_cmp_proc = NULL;
    LeaveCriticalSection(&g_cmp_lock);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);

    if (InterlockedCompareExchange(&g_cmp_cancel, 0, 0)) {
        DeleteFileW(job->tmp_path_w);
        EnterCriticalSection(&g_cmp_lock);
        g_cmp_st.state = FR_CMP_IDLE;
        g_cmp_st.progress = 0.0f;
        g_cmp_err[0] = 0;
        LeaveCriticalSection(&g_cmp_lock);
    } else if (exit_code == 0 && get_file_size_w(job->tmp_path_w) > 0) {
        if (MoveFileExW(job->tmp_path_w, job->out_path_w, MOVEFILE_REPLACE_EXISTING | MOVEFILE_COPY_ALLOWED)) {
            uint64_t out_b = get_file_size_w(job->out_path_w);
            EnterCriticalSection(&g_cmp_lock);
            g_cmp_st.state = FR_CMP_DONE;
            g_cmp_st.progress = 1.0f;
            g_cmp_st.out_bytes = out_b;
            strncpy(g_cmp_out_path, job->out_path_u8, sizeof(g_cmp_out_path) - 1);
            g_cmp_out_path[sizeof(g_cmp_out_path) - 1] = 0;
            g_cmp_err[0] = 0;
            LeaveCriticalSection(&g_cmp_lock);
        } else {
            DeleteFileW(job->tmp_path_w);
            EnterCriticalSection(&g_cmp_lock);
            g_cmp_st.state = FR_CMP_ERROR;
            strncpy(g_cmp_err, "Falha ao mover arquivo AV1 final.", sizeof(g_cmp_err) - 1);
            LeaveCriticalSection(&g_cmp_lock);
        }
    } else {
        DeleteFileW(job->tmp_path_w);
        EnterCriticalSection(&g_cmp_lock);
        g_cmp_st.state = FR_CMP_ERROR;
        if (last_err_line[0]) {
            snprintf(g_cmp_err, sizeof(g_cmp_err), "AV1 falhou: %s", last_err_line);
        } else {
            snprintf(g_cmp_err, sizeof(g_cmp_err), "FFmpeg AV1 terminou com erro (%lu).", (unsigned long)exit_code);
        }
        LeaveCriticalSection(&g_cmp_lock);
    }

    notify_ui();
    free(job);
    return 0;
}

int32_t fr_compress_start(const uint8_t* in_path, size_t in_len, int32_t crf, int32_t preset) {
    ensure_cmp_lock();
    if (!in_path || in_len == 0) return 0;

    EnterCriticalSection(&g_cmp_lock);
    if (g_cmp_st.state == FR_CMP_RUNNING) {
        LeaveCriticalSection(&g_cmp_lock);
        return 0;
    }
    HANDLE prev_th = g_cmp_thread;
    g_cmp_thread = NULL;
    LeaveCriticalSection(&g_cmp_lock);

    if (prev_th) {
        WaitForSingleObject(prev_th, 1500);
        CloseHandle(prev_th);
    }

    CompressJob* job = (CompressJob*)calloc(1, sizeof(CompressJob));
    if (!job) return 0;
    utf8_to_wide(in_path, in_len, job->in_path_w, MAX_PATH * 2);
    build_av1_paths_w(job->in_path_w, job->out_path_w, MAX_PATH * 2, job->tmp_path_w, MAX_PATH * 2);
    wide_to_utf8(job->out_path_w, (uint8_t*)job->out_path_u8, sizeof(job->out_path_u8));
    job->crf = (crf >= 18 && crf <= 50) ? crf : 38;
    job->preset = (preset >= 4 && preset <= 10) ? preset : 7;

    InterlockedExchange(&g_cmp_cancel, 0);
    EnterCriticalSection(&g_cmp_lock);
    ZeroMemory(&g_cmp_st, sizeof(g_cmp_st));
    g_cmp_st.state = FR_CMP_RUNNING;
    g_cmp_st.in_bytes = get_file_size_w(job->in_path_w);
    strncpy(g_cmp_out_path, job->out_path_u8, sizeof(g_cmp_out_path) - 1);
    g_cmp_out_path[sizeof(g_cmp_out_path) - 1] = 0;
    g_cmp_err[0] = 0;
    LeaveCriticalSection(&g_cmp_lock);

    HANDLE th = CreateThread(NULL, 0, compress_worker_thread, job, 0, NULL);
    if (!th) {
        free(job);
        EnterCriticalSection(&g_cmp_lock);
        g_cmp_st.state = FR_CMP_ERROR;
        strncpy(g_cmp_err, "Falha ao iniciar thread de compactacao AV1.", sizeof(g_cmp_err) - 1);
        LeaveCriticalSection(&g_cmp_lock);
        return 0;
    }
    EnterCriticalSection(&g_cmp_lock);
    g_cmp_thread = th;
    LeaveCriticalSection(&g_cmp_lock);
    return 1;
}

int32_t fr_compress_cancel(void) {
    ensure_cmp_lock();
    InterlockedExchange(&g_cmp_cancel, 1);
    EnterCriticalSection(&g_cmp_lock);
    HANDLE proc = g_cmp_proc;
    LeaveCriticalSection(&g_cmp_lock);
    if (proc) {
        TerminateProcess(proc, 1);
    }
    return 1;
}

int32_t fr_compress_get_status(
    FrCompressStatus* out_st,
    uint8_t* out_path_buf, size_t out_path_cap, size_t* out_path_len,
    uint8_t* err_buf, size_t err_cap, size_t* err_len
) {
    ensure_cmp_lock();
    EnterCriticalSection(&g_cmp_lock);
    if (out_st) *out_st = g_cmp_st;
    if (out_path_buf && out_path_cap > 0) {
        size_t n = strlen(g_cmp_out_path);
        if (n >= out_path_cap) n = out_path_cap - 1;
        memcpy(out_path_buf, g_cmp_out_path, n);
        out_path_buf[n] = 0;
        if (out_path_len) *out_path_len = n;
    }
    if (err_buf && err_cap > 0) {
        size_t n = strlen(g_cmp_err);
        if (n >= err_cap) n = err_cap - 1;
        memcpy(err_buf, g_cmp_err, n);
        err_buf[n] = 0;
        if (err_len) *err_len = n;
    }
    LeaveCriticalSection(&g_cmp_lock);
    return 1;
}
