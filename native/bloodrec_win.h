#ifndef BLOODREC_WIN_H
#define BLOODREC_WIN_H

#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

// Recording state constants
#define FR_STATE_IDLE      0
#define FR_STATE_STARTING  1
#define FR_STATE_RECORDING 2
#define FR_STATE_PAUSED    3
#define FR_STATE_STOPPING  4

// UI event kinds returned by fr_ui_poll_event
#define FR_EV_NONE         0
#define FR_EV_PAINT        1
#define FR_EV_MOUSE_MOVE   2
#define FR_EV_LBUTTON_DOWN 3
#define FR_EV_HOTKEY       4
#define FR_EV_TIMER        5
#define FR_EV_TRAY_CMD     6
#define FR_EV_POPUP_PAINT  7
#define FR_EV_POPUP_MOVE   8
#define FR_EV_POPUP_CLICK  9
#define FR_EV_POPUP_CLOSE  10
#define FR_EV_REC_UPDATE   11
#define FR_EV_CLOSE        12
#define FR_EV_QUIT         13
#define FR_EV_RESIZE       14
#define FR_EV_MOUSE_LEAVE  15
#define FR_EV_KEY_DOWN     16

// Hotkey IDs (global)
#define FR_HK_RECORD       1
#define FR_HK_PAUSE        2
#define FR_HK_SCREENSHOT   3

// Tray menu commands
#define FR_TRAY_RECORD     1
#define FR_TRAY_PAUSE      2
#define FR_TRAY_SHOW       3
#define FR_TRAY_FOLDER     4
#define FR_TRAY_EXIT       5
#define FR_TRAY_SCREENSHOT 6

// Text format IDs
#define FR_TF_BRAND        0
#define FR_TF_TIMER        1
#define FR_TF_SECTION      2
#define FR_TF_BODY         3
#define FR_TF_BODY_MED     4
#define FR_TF_BODY_RIGHT   5
#define FR_TF_SMALL        6
#define FR_TF_SMALL_MED    7
#define FR_TF_SMALL_RIGHT  8
#define FR_TF_SMALL_CENTER 9
#define FR_TF_BTN_PRIMARY  10
#define FR_TF_POPUP_ITEM   11
#define FR_TF_PILL_TEXT    12
#define FR_TF_COUNTDOWN    13
#define FR_TF_ICON         14

// Render target selectors
#define FR_RT_MAIN         0
#define FR_RT_POPUP        1

typedef struct {
    int32_t codec;               // 0 = HEVC, 1 = H264
    int32_t width;               // 0 = Native source width (aligned to even)
    int32_t height;              // 0 = Native source height (aligned to even)
    int32_t fps;                 // 30, 60, or 120
    int32_t target_bps;
    int32_t peak_bps;
    int32_t cqp_qp;
    int32_t rate_control;        // 0 = VBR-Peak, 1 = QVBR, 2 = CQP
    int32_t source_kind;         // 0 = Monitor, 1 = Window
    int32_t monitor_index;
    int32_t capture_cursor;
    int32_t capture_sys_audio;
    int32_t sys_gain_percent;    // 0..150
    int32_t capture_mic;
    int32_t mic_gain_percent;    // 25..250
    int32_t audio_bitrate_kbps;  // 96, 128, 192
    int32_t crash_safe_fmp4;
} FrRecConfig;

// AV1 post-compression states
#define FR_CMP_IDLE        0
#define FR_CMP_RUNNING     1
#define FR_CMP_DONE        2
#define FR_CMP_ERROR       3

typedef struct {
    int32_t state;               // FR_CMP_*
    int32_t _pad;
    float progress;              // 0.0 .. 1.0
    float _pad2;
    uint64_t in_bytes;
    uint64_t out_bytes;
} FrCompressStatus;

typedef struct {
    int32_t state;               // FR_STATE_*
    int32_t used_fmp4;
    int32_t has_error;
    int32_t _pad;
    uint64_t elapsed_ms;
    uint64_t frames_encoded;
    uint64_t frames_dropped;
    uint64_t file_bytes;
    double actual_fps;
    double avg_bitrate_kbps;
    double ram_mb;
    double cpu_percent;
    float sys_audio_level;       // 0.0 .. 1.0 peak meter
    float mic_audio_level;       // 0.0 .. 1.0 peak meter
} FrRecStats;

typedef struct {
    int32_t kind;
    int32_t param1;
    int32_t param2;
    int32_t _pad;
    float x_dip;
    float y_dip;
} FrUiEvent;

// ---- System / CLI / Utilities ----
int32_t fr_attach_console(void);
void fr_write_stdout(const uint8_t* ptr, size_t len);
void fr_write_stderr(const uint8_t* ptr, size_t len);
void fr_sleep_ms(uint32_t ms);
size_t fr_local_timestamp(uint8_t* buf, size_t cap);
double fr_free_space_gb(const uint8_t* path_ptr, size_t path_len);
double fr_process_memory_mb(void);
size_t fr_probe_json(uint8_t* buf, size_t cap);
size_t fr_list_windows_json(uint8_t* buf, size_t cap);
int32_t fr_open_folder(const uint8_t* path_ptr, size_t path_len);
int32_t fr_open_file(const uint8_t* path_ptr, size_t path_len);
size_t fr_pick_folder(uint8_t* out_buf, size_t out_cap);
size_t fr_pick_video_file(const uint8_t* initial_dir, size_t dir_len, uint8_t* out_buf, size_t out_cap);
int32_t fr_take_screenshot_png(int32_t monitor_idx, const uint8_t* out_path, size_t out_len);

// ---- Async AV1 Post-Compression Engine (SVT-AV1 10-bit via FFmpeg) ----
int32_t fr_compress_start(const uint8_t* in_path, size_t in_len, int32_t crf, int32_t preset);
int32_t fr_compress_cancel(void);
int32_t fr_compress_get_status(
    FrCompressStatus* out_st,
    uint8_t* out_path_buf, size_t out_path_cap, size_t* out_path_len,
    uint8_t* err_buf, size_t err_cap, size_t* err_len
);

// Internal helper shared between capture and gui
int fr_get_monitor_rect_internal(int monitor_idx, void* out_rect_ptr);
void* fr_find_window_by_hint_internal(const uint8_t* hint, size_t hint_len);

// ---- Async Recorder Engine ----
void fr_rec_set_notify_hwnd(void* hwnd);
void fr_rec_set_language(int32_t is_en);
int32_t fr_rec_start(
    const FrRecConfig* cfg,
    const uint8_t* out_path, size_t out_path_len,
    const uint8_t* win_hint, size_t win_hint_len,
    const uint8_t* sys_dev, size_t sys_dev_len,
    const uint8_t* mic_dev, size_t mic_dev_len
);
int32_t fr_rec_stop_async(void);
int32_t fr_rec_wait_idle(uint32_t timeout_ms);
void fr_rec_set_paused(int32_t paused);
int32_t fr_rec_get_state(void);
int32_t fr_rec_get_stats(
    FrRecStats* out_stats,
    uint8_t* err_buf, size_t err_cap, size_t* err_len,
    uint8_t* enc_buf, size_t enc_cap, size_t* enc_len,
    uint8_t* path_buf, size_t path_cap, size_t* path_len
);
size_t fr_rec_get_error(uint8_t* buf, size_t cap);
size_t fr_rec_get_encoder(uint8_t* buf, size_t cap);
size_t fr_rec_get_output_path(uint8_t* buf, size_t cap);

// ---- Native Win32 + Direct2D/DirectWrite GUI ----
int32_t fr_ui_init(float width_dip, float height_dip);
void fr_ui_shutdown(void);
int32_t fr_ui_poll_event(FrUiEvent* out_ev);
void fr_ui_invalidate(int32_t target);
void fr_ui_set_cursor(int32_t hand);
void fr_ui_show_main(int32_t show_mode);
void fr_ui_destroy_main(void);
void fr_ui_toggle_fullscreen(void);
int32_t fr_ui_is_fullscreen(void);
void fr_ui_set_exclude_from_capture(int32_t exclude);
void fr_ui_get_client_size(float* out_w, float* out_h);
void fr_ui_set_client_size(float width_dip, float height_dip);
void fr_ui_popup_open(float anchor_left, float anchor_top, float anchor_bottom, float w_dip, float h_dip);
void fr_ui_popup_close(void);
void fr_ui_update_tray(int32_t mode, const uint8_t* tip, size_t tip_len);
void fr_ui_update_overlay(int32_t visible, int32_t paused, int32_t blink_on, const uint8_t* label, size_t label_len);
void fr_ui_set_language(int32_t is_en);

// Direct2D drawing commands
int32_t fr_d2d_begin(int32_t target);
void fr_d2d_end(int32_t target);
void fr_d2d_clear(int32_t target, uint32_t hex_rgb, float alpha);
void fr_d2d_fill_rect(int32_t target, float x, float y, float w, float h, uint32_t hex_rgb, float alpha);
void fr_d2d_fill_rr(int32_t target, float x, float y, float w, float h, float rad, uint32_t hex_rgb, float alpha);
void fr_d2d_stroke_rr(int32_t target, float x, float y, float w, float h, float rad, uint32_t hex_rgb, float alpha, float stroke_w);
void fr_d2d_line(int32_t target, float x0, float y0, float x1, float y1, uint32_t hex_rgb, float alpha, float stroke_w);
void fr_d2d_circle(int32_t target, float cx, float cy, float rad, uint32_t hex_rgb, float alpha);
void fr_d2d_circle_stroke(int32_t target, float cx, float cy, float rad, uint32_t hex_rgb, float alpha, float stroke_w);
void fr_d2d_text(int32_t target, int32_t tf_id, float x, float y, float w, float h, uint32_t hex_rgb, float alpha, const uint8_t* utf8, size_t len);
float fr_d2d_measure_text(int32_t tf_id, float max_w, float max_h, const uint8_t* utf8, size_t len);
int32_t fr_d2d_draw_preview(int32_t target, float x, float y, float w, float h, int32_t monitor_idx, int32_t source_kind, const uint8_t* win_hint, size_t win_hint_len, int32_t force_refresh);

#ifdef __cplusplus
}
#endif

#endif // BLOODREC_WIN_H
