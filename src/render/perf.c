#include <string.h>

#include "perf.h"

#include "../game.h"
#include "../gamepad.h"

#include "lib/vga_8bit.h"
#include "lib/vga_image_8bit.h"
#include "lib/vga_font_8bit.h"
#include "lib/sysinfo.h"
#include "lib/compilation_timestamp.h"

#define PERF_IMAGE_W 128
#define PERF_IMAGE_H 70  // 16666 >> 8 = 65 plus a few extra pixels
#define PERF_COLOR_UPDATE   0b00111111
#define PERF_COLOR_ROOM_BG  0b11111000
#define PERF_COLOR_PLAYER   0b11000000
#define PERF_COLOR_ROOM_FG  0b00000111
#define PERF_COLOR_RENDER   0b11011111
#define PERF_COLOR_VSYNC    0b00111000
#define PERF_COLOR_EMPTY    0b01011011

static struct PERF_HISTORY {
    uint8_t image[PERF_IMAGE_W*PERF_IMAGE_H];
    uint32_t pos;
} perf_history;

static uint32_t update_perf_history_counter(uint32_t x, uint32_t start, uint32_t counter, uint8_t color)
{
    uint32_t end = counter >> 8;
    if (end < start) return start;
    if (end > PERF_IMAGE_H-1) end = PERF_IMAGE_H-1;

    for (uint32_t y = start; y <= end; y++) {
        perf_history.image[x + (PERF_IMAGE_H-y-1)*PERF_IMAGE_W] = color;
    }
    return end;
}

void perf_update_history(void)
{
    struct DEBUG_STATE_PERF *perf = &debug_state.perf;
    uint32_t x = perf_history.pos;
    uint32_t y = 0;
    y = update_perf_history_counter(x, y, perf->update_us,   PERF_COLOR_UPDATE);
    y = update_perf_history_counter(x, y, perf->room_bg_us,  PERF_COLOR_ROOM_BG);
    y = update_perf_history_counter(x, y, perf->player_us,   PERF_COLOR_PLAYER);
    y = update_perf_history_counter(x, y, perf->room_fg_us,  PERF_COLOR_ROOM_FG);
    y = update_perf_history_counter(x, y, perf->render_us,   PERF_COLOR_RENDER);
    y = update_perf_history_counter(x, y, perf->vsync_us,    PERF_COLOR_VSYNC);
    for (; y < PERF_IMAGE_H; y++) {
        perf_history.image[x + (PERF_IMAGE_H-y-1)*PERF_IMAGE_W] = PERF_COLOR_EMPTY;
    }
    perf_history.pos = (perf_history.pos + 1) % PERF_IMAGE_W;
}

static void draw_perf_history(uint32_t x, uint32_t y)
{
    uint32_t cur_x = perf_history.pos;
    for (uint32_t i = 0; i < PERF_IMAGE_H; i++) {
        memcpy(vga_screen.lines8[y+i] + x, &perf_history.image[i*PERF_IMAGE_W + cur_x], PERF_IMAGE_W - cur_x);
        memcpy(vga_screen.lines8[y+i] + x + PERF_IMAGE_W - cur_x, &perf_history.image[i*PERF_IMAGE_W], cur_x);
    }
}

static void draw_joy_buttons(int y)
{
    font_align(FONT_ALIGN_LEFT);
    if (PAD_HELD(GAMEPAD_UP))    { font_move(10+0*10, y); font_printf("^"); }
    if (PAD_HELD(GAMEPAD_DOWN))  { font_move(10+1*10, y); font_printf("V"); }
    if (PAD_HELD(GAMEPAD_LEFT))  { font_move(10+2*10, y); font_printf("<-"); }
    if (PAD_HELD(GAMEPAD_RIGHT)) { font_move(10+3*10, y); font_printf("->"); }

    if (PAD_HELD(GAMEPAD_B)) { font_move(10+0*12, y+10); font_printf("B"); }
    if (PAD_HELD(GAMEPAD_Y)) { font_move(10+1*12, y+10); font_printf("Y"); }
    if (PAD_HELD(GAMEPAD_A)) { font_move(10+2*12, y+10); font_printf("A"); }
    if (PAD_HELD(GAMEPAD_X)) { font_move(10+3*12, y+10); font_printf("X"); }

    if (PAD_HELD(GAMEPAD_L1)) { font_move(10+0*18, y+20); font_printf("L1"); }
    if (PAD_HELD(GAMEPAD_R1)) { font_move(10+1*18, y+20); font_printf("R1"); }
    if (PAD_HELD(GAMEPAD_L2)) { font_move(10+2*18, y+20); font_printf("L2"); }
    if (PAD_HELD(GAMEPAD_R2)) { font_move(10+3*18, y+20); font_printf("R2"); }

    if (PAD_HELD(GAMEPAD_SELECT)) { font_move(10+0*42, y+30); font_printf("SELECT"); }
    if (PAD_HELD(GAMEPAD_START)) { font_move(10+1*42, y+30); font_printf("START"); }
}

static void draw_player_collision(void)
{
    if ((game_state.run_state != GAME_RUN_STATE_GAME_RUN && game_state.run_state != GAME_RUN_STATE_PAUSE) ||
        (game_state.darkness.enabled && game_state.darkness.enemy_index != 0xffff)) {
        // don't draw collision if game not running or player is not the focus
        return;
    }

    int sx = game_state.player.x - game_state.screen_x;
    int sy = game_state.player.y - game_state.screen_y;
    int w = game_state.player.char_anim.anim->collision.w;
    int h = game_state.player.char_anim.anim->collision.h;
    for (int x = 0; x < w; x++) {
        vga_screen.lines8[GAME_HUD_HEIGHT+sy][sx+x] = 0x38;
        vga_screen.lines8[GAME_HUD_HEIGHT+sy+h-1][sx+x] = 0x38;
    }
    for (int y = 0; y < h; y++) {
        vga_screen.lines8[GAME_HUD_HEIGHT+sy+y][sx] = 0x38;
        vga_screen.lines8[GAME_HUD_HEIGHT+sy+y][sx+w-1] = 0x38;
    }
}

void perf_render(void)
{
    if (debug_state.display.show_perf == 0) return;

    font_align(FONT_ALIGN_LEFT);
    font_move(10, 10);
    font_printf("%d fps", game_state.fps_count);

    draw_perf_history(vga_screen.width-PERF_IMAGE_W-10, 10);

    if (debug_state.display.show_perf >= 2) {
        struct GAME_PLAYER *pl = &game_state.player;
        struct GAME_PLAYER_CONTROL *plc = &game_state.player_control;
        font_move(10, 20); font_printf("pos  %4ld,%-4ld\n", pl->x, pl->y);
        font_move(10, 30); font_printf("spr  %4d,%-4d\n", pl->char_anim.sprite_x, pl->char_anim.sprite_y);
        font_move(10, 40); font_printf("vel %5ld,%-5ld\n", plc->dx, plc->dy);
        font_move(10, 50); font_printf("state %d\n", pl->state);
        font_move(10, 60); font_printf("frame %d\n", pl->char_anim.frame >> 8);

        font_move(10, 226); font_printf("v%llx", get_compilation_timestamp());
    }

    if (debug_state.display.show_perf == 2) {
        if (game_state.cutscene.enabled) {
            font_move(10,  80); font_printf("cutscene %d\n", game_state.cutscene.cutscene_index);
            font_move(10,  90); font_printf("- action %d\n", game_state.cutscene.action_index);
            font_move(10, 100); font_printf("- frame  %d\n", game_state.cutscene.action_frame);
        }
        if (game_state.darkness.enabled) {
            font_move(10, 120); font_printf("darkness %ld\n", game_state.darkness.radius>>8);
            font_move(10, 130); font_printf("- offset %4d,%-4d\n",
                                            game_state.darkness.offset_x>>8,
                                            game_state.darkness.offset_y>>8);
            font_move(10, 140); font_printf("- follow %d\n", game_state.darkness.enemy_index);
        }

        draw_joy_buttons(160);
        draw_player_collision();

        font_move(160, 180);
        font_printf("vol=%03x mod=%03x sfx=%03x",
                    game_settings.master_volume,
                    game_settings.mod_volume,
                    game_settings.sfx_volume);

        font_move(160, 206);
        font_printf("mod %d v=%03x p=%d s=%d",
                    game_state.mod.mod_index,
                    game_state.mod.volume,
                    game_state.mod.paused,
                    game_state.mod.suspend_on_pause);
        if (debug_state.display.msg_mod_event_frames_left) {
            font_move(160, 190);
            font_printf("mod event: %d", game_state.mod.event_data);
        }
    }

    if (debug_state.display.show_perf == 3) {
        for (int y = 85; y < 152; y++) memset(vga_screen.lines8[y] + 212, 0, PERF_IMAGE_W - 30);
        font_set_color(PERF_COLOR_VSYNC);   font_move(218,  90); font_printf("vsync   %6lu", debug_state.last_perf.vsync_us);
        font_set_color(PERF_COLOR_RENDER);  font_move(218, 100); font_printf("render  %6lu", debug_state.last_perf.render_us);
        font_set_color(PERF_COLOR_ROOM_FG); font_move(218, 110); font_printf("room_fg %6lu", debug_state.last_perf.room_fg_us);
        font_set_color(PERF_COLOR_PLAYER);  font_move(218, 120); font_printf("player  %6lu", debug_state.last_perf.player_us);
        font_set_color(PERF_COLOR_ROOM_BG); font_move(218, 130); font_printf("room_bg %6lu", debug_state.last_perf.room_bg_us);
        font_set_color(PERF_COLOR_UPDATE);  font_move(218, 140); font_printf("logic   %6lu", debug_state.last_perf.update_us);
        font_set_color(0xff);

        font_align(FONT_ALIGN_LEFT);
        font_move(10, 80);
        font_print("joy updates:");
        font_move(10 + vga_font->w * (12 + gamepad_state.num_updates), 80);
        font_printf("%d", gamepad_state.num_updates);

        font_move(160, 226); font_printf("free mem %ld/%ld", sysinfo_heap_free(), sysinfo_heap_total());
    }

    if (debug_state.display.show_perf == 4) {
        font_move(10, 80); font_print("eff_bits");
        for (int i = 0; i < (int) (sizeof(game_state.effect_bits)/sizeof(game_state.effect_bits[0])); i++) {
            if (i % 5 == 0) {
                font_move(10, 90 + 10*(i/5));
            }
            font_printf("%08lx ", game_state.effect_bits[i]);
        }

        font_move(10, 170); font_print("col_bits");
        for (int i = 0; i < (int) (sizeof(game_state.collectable_bits)/sizeof(game_state.collectable_bits[0])); i++) {
            if (i % 4 == 0) {
                font_move(10 + 6*9, 170 + 10*(i/4));
            }
            font_printf("%08lx ", game_state.collectable_bits[i]);
        }

        font_move(10, 200); font_print("upg_bits");
        for (int i = 0; i < (int) (sizeof(game_state.upgrade_bits)/sizeof(game_state.upgrade_bits[0])); i++) {
            if (i % 4 == 0) {
                font_move(10 + 6*9, 200 + 10*(i/4));
            }
            font_printf("%08lx ", game_state.upgrade_bits[i]);
        }
    }
}
