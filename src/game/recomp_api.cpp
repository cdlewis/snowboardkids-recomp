#include <cmath>

#include "recomp.h"
#include "recomp_api.h"
#include "librecomp/overlays.hpp"
#include "zelda_config.h"
#include "zelda_support.h"
#include "recompinput/input_state.h"
#include "recompinput/players.h"
#include "recompui/renderer.h"
#include "recompui/recompui.h"
#include "zelda_sound.h"
#include "librecomp/helpers.hpp"
#include "ultramodern/ultramodern.hpp"
#include "ultramodern/config.hpp"

extern "C" void recomp_update_inputs(uint8_t* rdram, recomp_context* ctx) {
    recompinput::poll_inputs();
}

extern "C" void sqrtf_recomp(uint8_t* rdram, recomp_context* ctx) {
    ctx->f0.fl = sqrtf(ctx->f12.fl);
}

extern "C" void __ll_rshift_recomp(uint8_t * rdram, recomp_context * ctx) {
    int64_t a = (ctx->r4 << 32) | ((ctx->r5 << 0) & 0xFFFFFFFFu);
    int64_t b = (ctx->r6 << 32) | ((ctx->r7 << 0) & 0xFFFFFFFFu);
    int64_t ret = a >> b;

    ctx->r2 = (int32_t)(ret >> 32);
    ctx->r3 = (int32_t)(ret >> 0);
}

extern "C" void recomp_puts(uint8_t* rdram, recomp_context* ctx) {
    PTR(char) cur_str = _arg<0, PTR(char)>(rdram, ctx);
    u32 length = _arg<1, u32>(rdram, ctx);

    for (u32 i = 0; i < length; i++) {
        fputc(MEM_B(i, (gpr)cur_str), stdout);
    }
}

extern "C" void recomp_exit(uint8_t* rdram, recomp_context* ctx) {
    ultramodern::quit();
    // Unlike the UI quit paths, this one runs on a game thread rather than inside
    // handle_events, so update_gfx may not get another turn before recomp::start starts
    // tearing down. Leave from here instead of racing it.
    zelda64::quit_process_now();
}

extern "C" void recomp_get_gyro_deltas(uint8_t* rdram, recomp_context* ctx) {
    float* x_out = _arg<0, float*>(rdram, ctx);
    float* y_out = _arg<1, float*>(rdram, ctx);

    recompinput::get_gyro_deltas(0, x_out, y_out);
}

extern "C" void recomp_get_mouse_deltas(uint8_t* rdram, recomp_context* ctx) {
    float* x_out = _arg<0, float*>(rdram, ctx);
    float* y_out = _arg<1, float*>(rdram, ctx);

    recompinput::get_mouse_deltas(x_out, y_out);
}

extern "C" void recomp_powf(uint8_t* rdram, recomp_context* ctx) {
    float a = _arg<0, float>(rdram, ctx);
    float b = ctx->f14.fl; //_arg<1, float>(rdram, ctx);

    _return(ctx, std::pow(a, b));
}

extern "C" void recomp_get_target_framerate(uint8_t* rdram, recomp_context* ctx) {
    int frame_divisor = _arg<0, u32>(rdram, ctx);

    _return(ctx, ultramodern::get_target_framerate(ultramodern::get_vi_refresh_rate() / frame_divisor));
}

extern "C" void recomp_get_window_resolution(uint8_t* rdram, recomp_context* ctx) {
    int width, height;
    recompui::get_window_size(width, height);

    gpr width_out = _arg<0, PTR(u32)>(rdram, ctx);
    gpr height_out = _arg<1, PTR(u32)>(rdram, ctx);

    MEM_W(0, width_out) = (u32)width;
    MEM_W(0, height_out) = (u32)height;
}

static float get_target_aspect_ratio(float original) {
    const ultramodern::renderer::GraphicsConfig graphics_config = ultramodern::renderer::get_graphics_config();
    int width, height;
    recompui::get_window_size(width, height);

    switch (graphics_config.ar_option) {
        case ultramodern::renderer::AspectRatio::Original:
        default:
            return original;
        case ultramodern::renderer::AspectRatio::Expand:
            if (height <= 0) {
                return original;
            }
            return std::max(static_cast<float>(width) / height, original);
    }
}

extern "C" void recomp_get_target_aspect_ratio(uint8_t* rdram, recomp_context* ctx) {
    _return(ctx, get_target_aspect_ratio(_arg<0, float>(rdram, ctx)));
}

extern "C" void recomp_get_target_hud_aspect_ratio(uint8_t* rdram, recomp_context* ctx) {
    const ultramodern::renderer::GraphicsConfig graphics_config = ultramodern::renderer::get_graphics_config();
    const float original = _arg<0, float>(rdram, ctx);
    const float expanded = get_target_aspect_ratio(original);

    switch (graphics_config.hr_option) {
        case ultramodern::renderer::HUDRatioMode::Original:
        default:
            _return(ctx, original);
            return;
        case ultramodern::renderer::HUDRatioMode::Clamp16x9:
            _return(ctx, std::min(expanded, 16.0f / 9.0f));
            return;
        case ultramodern::renderer::HUDRatioMode::Full:
            _return(ctx, expanded);
            return;
    }
}

extern "C" void recomp_get_bgm_volume(uint8_t* rdram, recomp_context* ctx) {
    _return(ctx, zelda64::get_bgm_volume() / 100.0f);
}

extern "C" void recomp_get_sfx_volume(uint8_t* rdram, recomp_context* ctx) {
    _return(ctx, zelda64::get_sfx_volume() / 100.0f);
}

extern "C" void recomp_get_voice_volume(uint8_t* rdram, recomp_context* ctx) {
    _return(ctx, zelda64::get_voice_volume() / 100.0f);
}

extern "C" void recomp_time_us(uint8_t* rdram, recomp_context* ctx) {
    _return(ctx, static_cast<u32>(std::chrono::duration_cast<std::chrono::microseconds>(ultramodern::time_since_start()).count()));
}

extern "C" void recomp_get_vertical_2p_split_screen_enabled(uint8_t* rdram, recomp_context* ctx) {
    _return(ctx, static_cast<s32>(zelda64::get_vertical_2p_split_screen_enabled()));
}

extern "C" void recomp_load_overlays(uint8_t * rdram, recomp_context * ctx) {
    u32 rom = _arg<0, u32>(rdram, ctx);
    PTR(void) ram = _arg<1, PTR(void)>(rdram, ctx);
    u32 size = _arg<2, u32>(rdram, ctx);

    load_overlays(rom, ram, size);
}

extern "C" void recomp_high_precision_fb_enabled(uint8_t * rdram, recomp_context * ctx) {
    _return(ctx, static_cast<s32>(recompui::renderer::RT64HighPrecisionFBEnabled()));
}

extern "C" void recomp_get_resolution_scale(uint8_t* rdram, recomp_context* ctx) {
    _return(ctx, ultramodern::get_resolution_scale());
}

extern "C" void recomp_get_inverted_axes(uint8_t* rdram, recomp_context* ctx) {
    s32* x_out = _arg<0, s32*>(rdram, ctx);
    s32* y_out = _arg<1, s32*>(rdram, ctx);

    // No per-axis inversion option is exposed for this game yet.
    *x_out = 0;
    *y_out = 0;
}

extern "C" void recomp_get_analog_inverted_axes(uint8_t* rdram, recomp_context* ctx) {
    s32* x_out = _arg<0, s32*>(rdram, ctx);
    s32* y_out = _arg<1, s32*>(rdram, ctx);

    // No per-axis inversion option is exposed for this game yet.
    *x_out = 0;
    *y_out = 0;
}

extern "C" void recomp_get_invert_y_axis_mode(uint8_t* rdram, recomp_context* ctx) {
    _return<s32>(ctx, zelda64::get_invert_y_axis_mode() == zelda64::AimInvertMode::On);
}

extern "C" void recomp_get_camera_inputs(uint8_t* rdram, recomp_context* ctx) {
    float* x_out = _arg<0, float*>(rdram, ctx);
    float* y_out = _arg<1, float*>(rdram, ctx);

    // TODO expose this in the menu
    constexpr float radial_deadzone = 0.05f;

    float x, y;

    recompinput::get_right_analog(0, &x, &y);

    float magnitude = sqrtf(x * x + y * y);

    if (magnitude < radial_deadzone) {
        *x_out = 0.0f;
        *y_out = 0.0f;
    }
    else {
        float x_normalized = x / magnitude;
        float y_normalized = y / magnitude;

        *x_out = x_normalized * ((magnitude - radial_deadzone) / (1 - radial_deadzone));
        *y_out = y_normalized * ((magnitude - radial_deadzone) / (1 - radial_deadzone));
    }
}

extern "C" void recomp_set_right_analog_suppressed(uint8_t* rdram, recomp_context* ctx) {
    s32 suppressed = _arg<0, s32>(rdram, ctx);

    recompinput::set_right_analog_suppressed(suppressed);
}

extern "C" void recomp_set_game_player_count(uint8_t* rdram, recomp_context* ctx) {
    u32 player_count = _arg<0, u32>(rdram, ctx);
    if (player_count >= 1 && player_count <= 4) {
        recompinput::players::request_game_player_count(player_count);
    }
}

// librecomp's save-buffer functions are not exposed in a header.
void save_write(RDRAM_ARG PTR(void) rdram_address, uint32_t offset, uint32_t count);
void save_read(RDRAM_ARG PTR(void) rdram_address, uint32_t offset, uint32_t count);

static constexpr uint32_t sk1_save_buffer_size = 0x8000;

static bool sk1_save_range_valid(uint32_t offset, uint32_t size) {
    return size != 0 && offset <= sk1_save_buffer_size && size <= sk1_save_buffer_size - offset;
}

// s32 recomp_save_read(u32 offset, void *dst, u32 size); returns 1 on success, 0 otherwise.
extern "C" void recomp_save_read(uint8_t* rdram, recomp_context* ctx) {
    uint32_t offset = ctx->r4;
    gpr dst = ctx->r5;
    uint32_t size = ctx->r6;

    if (!sk1_save_range_valid(offset, size)) {
        _return<s32>(ctx, 0);
        return;
    }

    save_read(rdram, dst, offset, size);
    _return<s32>(ctx, 1);
}

// s32 recomp_save_write(u32 offset, const void *src, u32 size); returns 1 on success, 0 otherwise.
extern "C" void recomp_save_write(uint8_t* rdram, recomp_context* ctx) {
    uint32_t offset = ctx->r4;
    gpr src = ctx->r5;
    uint32_t size = ctx->r6;

    if (!sk1_save_range_valid(offset, size)) {
        _return<s32>(ctx, 0);
        return;
    }

    save_write(rdram, src, offset, size);
    _return<s32>(ctx, 1);
}
