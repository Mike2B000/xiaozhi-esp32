#include <cmath>
#include <cmath>
#include <cmath>
#include "boards/waveshare/amoled_2_06_touch.h"

#include "wifi_board.h"
#include "display/lcd_display.h"
#include "esp_lcd_sh8601.h"

#include "codecs/box_audio_codec.h"
#include "application.h"
#include "button.h"
#include "led/single_led.h"
#include "mcp_server.h"
#include "config.h"
#include "power_save_timer.h"
#include "axp2101.h"
#include "i2c_device.h"

#include <esp_log.h>
#include <esp_lcd_panel_vendor.h>
#include <driver/i2c_master.h>
#include <driver/spi_master.h>
#include "settings.h"

#include <esp_lvgl_port.h>
#include <lvgl.h>

#define TAG "WaveshareEsp32s3TouchAMOLED2inch06"

class Pmic : public Axp2101 {
public:
    Pmic(i2c_master_bus_handle_t i2c_bus, uint8_t addr) : Axp2101(i2c_bus, addr) {
        WriteReg(0x22, 0b110); // PWRON > OFFLEVEL as POWEROFF Source enable
        WriteReg(0x27, 0x10);  // hold 4s to power off

        // Disable All DCs but DC1
        WriteReg(0x80, 0x01);
        // Disable All LDOs
        WriteReg(0x90, 0x00);
        WriteReg(0x91, 0x00);

        // Set DC1 to 3.3V
        WriteReg(0x82, (3300 - 1500) / 100);

        // Set ALDO1 to 3.3V
        WriteReg(0x92, (3300 - 500) / 100);
        WriteReg(0x93, (3300 - 500) / 100);

        // Enable ALDO1(MIC)
        WriteReg(0x90, 0x03);

        WriteReg(0x64, 0x02); // CV charger voltage setting to 4.1V

        WriteReg(0x61, 0x02); // set Main battery precharge current to 50mA
        WriteReg(0x62, 0x0A); // set Main battery charger current to 400mA ( 0x08-200mA, 0x09-300mA, 0x0A-400mA )
        WriteReg(0x63, 0x01); // set Main battery term charge current to 25mA
    }
};

#define LCD_OPCODE_WRITE_CMD (0x02ULL)
#define LCD_OPCODE_READ_CMD (0x03ULL)
#define LCD_OPCODE_WRITE_COLOR (0x32ULL)

static const sh8601_lcd_init_cmd_t vendor_specific_init[] = {
    // set display to qspi mode
    {0x11, (uint8_t []){0x00}, 0, 120},
    {0xC4, (uint8_t []){0x80}, 1, 0},
    {0x44, (uint8_t []){0x01, 0xD1}, 2, 0},
    {0x35, (uint8_t []){0x00}, 1, 0},
    {0x53, (uint8_t []){0x20}, 1, 10},
    {0x63, (uint8_t []){0xFF}, 1, 10},
    {0x51, (uint8_t []){0x00}, 1, 10},
    {0x2A, (uint8_t []){0x00,0x16,0x01,0xAF}, 4, 0},
    {0x2B, (uint8_t []){0x00,0x00,0x01,0xF5}, 4, 0},
    {0x29, (uint8_t []){0x00}, 0, 10},
    {0x51, (uint8_t []){0xFF}, 1, 0},
};

// 在waveshare_amoled_2_06类之前添加新的显示类
class CustomLcdDisplay : public SpiLcdDisplay {
public:
    static void rounder_event_cb(lv_event_t* e) {
        lv_area_t* area = (lv_area_t* )lv_event_get_param(e);
        uint16_t x1 = area->x1;
        uint16_t x2 = area->x2;

        uint16_t y1 = area->y1;
        uint16_t y2 = area->y2;

        // round the start of coordinate down to the nearest 2M number
        area->x1 = (x1 >> 1) << 1;
        area->y1 = (y1 >> 1) << 1;
        // round the end of coordinate up to the nearest 2N+1 number
        area->x2 = ((x2 >> 1) << 1) + 1;
        area->y2 = ((y2 >> 1) << 1) + 1;
    }

    CustomLcdDisplay(esp_lcd_panel_io_handle_t io_handle,
                     esp_lcd_panel_handle_t panel_handle,
                     int width,
                     int height,
                     int offset_x,
                     int offset_y,
                     bool mirror_x,
                     bool mirror_y,
                     bool swap_xy)
        : SpiLcdDisplay(io_handle, panel_handle,
                        width, height, offset_x, offset_y, mirror_x, mirror_y, swap_xy) {
        // Note: UI customization should be done in SetupUI(), not in constructor
        // to ensure lvgl objects are created before accessing them
    }

    virtual void SetupUI() override {
        // Call parent SetupUI() first to create all lvgl objects
        SpiLcdDisplay::SetupUI();

        DisplayLockGuard lock(this);
        lv_obj_set_style_pad_left(status_bar_, LV_HOR_RES*  0.1, 0);
        lv_obj_set_style_pad_right(status_bar_, LV_HOR_RES*  0.1, 0);
        lv_display_add_event_cb(display_, rounder_event_cb, LV_EVENT_INVALIDATE_AREA, NULL);

        // === GREAT SAGE (TENSURA) ASTRAL HUD & ROTATING HEXAGRAM ===
        lv_color_t sage_bg   = lv_color_hex(0x020814);
        lv_color_t sage_pan  = lv_color_hex(0x041E2E);
        lv_color_t sage_cyan = lv_color_hex(0x00F0FF);
        lv_color_t sage_gold = lv_color_hex(0xFFD54F);

        if (container_) {
            lv_obj_set_style_bg_color(container_, sage_bg, 0);
            lv_obj_set_style_text_color(container_, sage_cyan, 0);
        }
        if (status_bar_) {
            lv_obj_set_style_bg_color(status_bar_, sage_pan, 0);
            lv_obj_set_style_border_color(status_bar_, sage_cyan, 0);
            lv_obj_set_style_border_width(status_bar_, 2, 0);
        }
        if (status_label_) {
            lv_obj_set_style_text_color(status_label_, sage_gold, 0);
        }
        if (content_) {
            lv_obj_set_style_bg_color(content_, sage_bg, 0);

            lv_obj_t* banner = lv_obj_create(content_);
            lv_obj_set_size(banner, 360, 36);
            lv_obj_align(banner, LV_ALIGN_TOP_MID, 0, 8);
            lv_obj_set_style_bg_color(banner, sage_pan, 0);
            lv_obj_set_style_bg_opa(banner, LV_OPA_80, 0);
            lv_obj_set_style_border_color(banner, sage_cyan, 0);
            lv_obj_set_style_border_width(banner, 2, 0);
            lv_obj_set_style_radius(banner, 6, 0);
            lv_obj_clear_flag(banner, (lv_obj_flag_t)(LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE));

            lv_obj_t* banner_lbl = lv_label_create(banner);
            lv_label_set_text(banner_lbl, "<< UNIQUE SKILL: GREAT SAGE >>");
            lv_obj_set_style_text_color(banner_lbl, sage_gold, 0);
            lv_obj_center(banner_lbl);

            lv_obj_t* outer_ring = lv_obj_create(content_);
            lv_obj_set_size(outer_ring, 250, 250);
            lv_obj_align(outer_ring, LV_ALIGN_CENTER, 0, -15);
            lv_obj_set_style_radius(outer_ring, LV_RADIUS_CIRCLE, 0);
            lv_obj_set_style_bg_opa(outer_ring, LV_OPA_TRANSP, 0);
            lv_obj_set_style_border_color(outer_ring, sage_cyan, 0);
            lv_obj_set_style_border_width(outer_ring, 3, 0);
            lv_obj_clear_flag(outer_ring, (lv_obj_flag_t)(LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE));
            lv_obj_move_background(outer_ring);

            lv_obj_t* gold_ring = lv_obj_create(content_);
            lv_obj_set_size(gold_ring, 226, 226);
            lv_obj_align(gold_ring, LV_ALIGN_CENTER, 0, -15);
            lv_obj_set_style_radius(gold_ring, LV_RADIUS_CIRCLE, 0);
            lv_obj_set_style_bg_opa(gold_ring, LV_OPA_TRANSP, 0);
            lv_obj_set_style_border_color(gold_ring, sage_gold, 0);
            lv_obj_set_style_border_width(gold_ring, 2, 0);
            lv_obj_clear_flag(gold_ring, (lv_obj_flag_t)(LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE));
            lv_obj_move_background(gold_ring);

            static lv_point_precise_t tri1_pts[4];
            static lv_point_precise_t tri2_pts[4];
            static float sage_angle = 0.0f;

            lv_obj_t* tri1 = lv_line_create(content_);
            lv_obj_set_style_line_color(tri1, sage_cyan, 0);
            lv_obj_set_style_line_width(tri1, 2, 0);
            lv_obj_align(tri1, LV_ALIGN_CENTER, 0, -15);
            lv_obj_move_background(tri1);

            lv_obj_t* tri2 = lv_line_create(content_);
            lv_obj_set_style_line_color(tri2, sage_gold, 0);
            lv_obj_set_style_line_width(tri2, 2, 0);
            lv_obj_align(tri2, LV_ALIGN_CENTER, 0, -15);
            lv_obj_move_background(tri2);

            struct StarCtx { lv_obj_t* l1; lv_obj_t* l2; };
            static StarCtx sctx = { tri1, tri2 };

            auto update_star = [](lv_timer_t* t) {
                StarCtx* ctx = (StarCtx*)lv_timer_get_user_data(t);
                sage_angle += 0.05f;
                const float cx = 110.0f, cy = 110.0f, r = 104.0f;
                for (int i = 0; i < 4; i++) {
                    float a1 = sage_angle + (i % 3) * (2.0f * 3.14159f / 3.0f);
                    float a2 = -sage_angle + (3.14159f / 3.0f) + (i % 3) * (2.0f * 3.14159f / 3.0f);
                    tri1_pts[i].x = cx + cosf(a1) * r;
                    tri1_pts[i].y = cy + sinf(a1) * r;
                    tri2_pts[i].x = cx + cosf(a2) * r;
                    tri2_pts[i].y = cy + sinf(a2) * r;
                }
                lv_line_set_points(ctx->l1, tri1_pts, 4);
                lv_line_set_points(ctx->l2, tri2_pts, 4);
            };
            lv_timer_create(update_star, 60, &sctx);
        }
        if (chat_message_label_) {
            lv_obj_set_style_text_color(chat_message_label_, lv_color_hex(0xE0F7FA), 0);
            lv_obj_set_style_bg_color(chat_message_label_, sage_pan, 0);
            lv_obj_set_style_bg_opa(chat_message_label_, LV_OPA_80, 0);
            lv_obj_set_style_border_color(chat_message_label_, sage_cyan, 0);
            lv_obj_set_style_border_width(chat_message_label_, 2, 0);
            lv_obj_set_style_radius(chat_message_label_, 8, 0);
            lv_obj_set_style_pad_all(chat_message_label_, 10, 0);
        }


        // === GREAT SAGE (TENSURA) ASTRAL HUD & ROTATING HEXAGRAM ===
        lv_color_t sage_bg   = lv_color_hex(0x020814);
        lv_color_t sage_pan  = lv_color_hex(0x041E2E);
        lv_color_t sage_cyan = lv_color_hex(0x00F0FF);
        lv_color_t sage_gold = lv_color_hex(0xFFD54F);

        if (container_) {
            lv_obj_set_style_bg_color(container_, sage_bg, 0);
            lv_obj_set_style_text_color(container_, sage_cyan, 0);
        }
        if (status_bar_) {
            lv_obj_set_style_bg_color(status_bar_, sage_pan, 0);
            lv_obj_set_style_border_color(status_bar_, sage_cyan, 0);
            lv_obj_set_style_border_width(status_bar_, 2, 0);
        }
        if (status_label_) {
            lv_obj_set_style_text_color(status_label_, sage_gold, 0);
        }
        if (content_) {
            lv_obj_set_style_bg_color(content_, sage_bg, 0);

            lv_obj_t* banner = lv_obj_create(content_);
            lv_obj_set_size(banner, 360, 36);
            lv_obj_align(banner, LV_ALIGN_TOP_MID, 0, 8);
            lv_obj_set_style_bg_color(banner, sage_pan, 0);
            lv_obj_set_style_bg_opa(banner, LV_OPA_80, 0);
            lv_obj_set_style_border_color(banner, sage_cyan, 0);
            lv_obj_set_style_border_width(banner, 2, 0);
            lv_obj_set_style_radius(banner, 6, 0);
            lv_obj_clear_flag(banner, (lv_obj_flag_t)(LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE));

            lv_obj_t* banner_lbl = lv_label_create(banner);
            lv_label_set_text(banner_lbl, "<< UNIQUE SKILL: GREAT SAGE >>");
            lv_obj_set_style_text_color(banner_lbl, sage_gold, 0);
            lv_obj_center(banner_lbl);

            lv_obj_t* outer_ring = lv_obj_create(content_);
            lv_obj_set_size(outer_ring, 250, 250);
            lv_obj_align(outer_ring, LV_ALIGN_CENTER, 0, -15);
            lv_obj_set_style_radius(outer_ring, LV_RADIUS_CIRCLE, 0);
            lv_obj_set_style_bg_opa(outer_ring, LV_OPA_TRANSP, 0);
            lv_obj_set_style_border_color(outer_ring, sage_cyan, 0);
            lv_obj_set_style_border_width(outer_ring, 3, 0);
            lv_obj_clear_flag(outer_ring, (lv_obj_flag_t)(LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE));
            lv_obj_move_background(outer_ring);

            lv_obj_t* gold_ring = lv_obj_create(content_);
            lv_obj_set_size(gold_ring, 226, 226);
            lv_obj_align(gold_ring, LV_ALIGN_CENTER, 0, -15);
            lv_obj_set_style_radius(gold_ring, LV_RADIUS_CIRCLE, 0);
            lv_obj_set_style_bg_opa(gold_ring, LV_OPA_TRANSP, 0);
            lv_obj_set_style_border_color(gold_ring, sage_gold, 0);
            lv_obj_set_style_border_width(gold_ring, 2, 0);
            lv_obj_clear_flag(gold_ring, (lv_obj_flag_t)(LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE));
            lv_obj_move_background(gold_ring);

            static lv_point_precise_t tri1_pts[4];
            static lv_point_precise_t tri2_pts[4];
            static float sage_angle = 0.0f;

            lv_obj_t* tri1 = lv_line_create(content_);
            lv_obj_set_style_line_color(tri1, sage_cyan, 0);
            lv_obj_set_style_line_width(tri1, 2, 0);
            lv_obj_align(tri1, LV_ALIGN_CENTER, 0, -15);
            lv_obj_move_background(tri1);

            lv_obj_t* tri2 = lv_line_create(content_);
            lv_obj_set_style_line_color(tri2, sage_gold, 0);
            lv_obj_set_style_line_width(tri2, 2, 0);
            lv_obj_align(tri2, LV_ALIGN_CENTER, 0, -15);
            lv_obj_move_background(tri2);

            struct StarCtx { lv_obj_t* l1; lv_obj_t* l2; };
            static StarCtx sctx = { tri1, tri2 };

            auto update_star = [](lv_timer_t* t) {
                StarCtx* ctx = (StarCtx*)lv_timer_get_user_data(t);
                sage_angle += 0.05f;
                const float cx = 110.0f, cy = 110.0f, r = 104.0f;
                for (int i = 0; i < 4; i++) {
                    float a1 = sage_angle + (i % 3) * (2.0f * 3.14159f / 3.0f);
                    float a2 = -sage_angle + (3.14159f / 3.0f) + (i % 3) * (2.0f * 3.14159f / 3.0f);
                    tri1_pts[i].x = cx + cosf(a1) * r;
                    tri1_pts[i].y = cy + sinf(a1) * r;
                    tri2_pts[i].x = cx + cosf(a2) * r;
                    tri2_pts[i].y = cy + sinf(a2) * r;
                }
                lv_line_set_points(ctx->l1, tri1_pts, 4);
                lv_line_set_points(ctx->l2, tri2_pts, 4);
            };
            lv_timer_create(update_star, 60, &sctx);
        }
        if (chat_message_label_) {
            lv_obj_set_style_text_color(chat_message_label_, lv_color_hex(0xE0F7FA), 0);
            lv_obj_set_style_bg_color(chat_message_label_, sage_pan, 0);
            lv_obj_set_style_bg_opa(chat_message_label_, LV_OPA_80, 0);
            lv_obj_set_style_border_color(chat_message_label_, sage_cyan, 0);
            lv_obj_set_style_border_width(chat_message_label_, 2, 0);
            lv_obj_set_style_radius(chat_message_label_, 8, 0);
            lv_obj_set_style_pad_all(chat_message_label_, 10, 0);
        }


        // === GREAT SAGE (TENSURA) ASTRAL HUD & MAGIC CIRCLE ===
        lv_color_t sage_bg   = lv_color_hex(0x020814);
        lv_color_t sage_pan  = lv_color_hex(0x041E2E);
        lv_color_t sage_cyan = lv_color_hex(0x00F0FF);
        lv_color_t sage_gold = lv_color_hex(0xFFD54F);

        if (container_) {
            lv_obj_set_style_bg_color(container_, sage_bg, 0);
            lv_obj_set_style_text_color(container_, sage_cyan, 0);
        }
        if (status_bar_) {
            lv_obj_set_style_bg_color(status_bar_, sage_pan, 0);
            lv_obj_set_style_border_color(status_bar_, sage_cyan, 0);
            lv_obj_set_style_border_width(status_bar_, 2, 0);
        }
        if (status_label_) {
            lv_obj_set_style_text_color(status_label_, sage_gold, 0);
        }
        if (content_) {
            lv_obj_set_style_bg_color(content_, sage_bg, 0);

            // Top Great Sage Skill Banner
            lv_obj_t* banner = lv_obj_create(content_);
            lv_obj_set_size(banner, 360, 36);
            lv_obj_align(banner, LV_ALIGN_TOP_MID, 0, 8);
            lv_obj_set_style_bg_color(banner, sage_pan, 0);
            lv_obj_set_style_bg_opa(banner, LV_OPA_80, 0);
            lv_obj_set_style_border_color(banner, sage_cyan, 0);
            lv_obj_set_style_border_width(banner, 2, 0);
            lv_obj_set_style_radius(banner, 6, 0);
            lv_obj_clear_flag(banner, (lv_obj_flag_t)(LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE));

            lv_obj_t* banner_lbl = lv_label_create(banner);
            lv_label_set_text(banner_lbl, "<< UNIQUE SKILL: GREAT SAGE >>");
            lv_obj_set_style_text_color(banner_lbl, sage_gold, 0);
            lv_obj_center(banner_lbl);

            // Outer & Inner Concentric Magic Rings
            lv_obj_t* outer_ring = lv_obj_create(content_);
            lv_obj_set_size(outer_ring, 250, 250);
            lv_obj_align(outer_ring, LV_ALIGN_CENTER, 0, -15);
            lv_obj_set_style_radius(outer_ring, LV_RADIUS_CIRCLE, 0);
            lv_obj_set_style_bg_opa(outer_ring, LV_OPA_TRANSP, 0);
            lv_obj_set_style_border_color(outer_ring, sage_cyan, 0);
            lv_obj_set_style_border_width(outer_ring, 3, 0);
            lv_obj_clear_flag(outer_ring, (lv_obj_flag_t)(LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE));
            lv_obj_move_background(outer_ring);

            lv_obj_t* gold_ring = lv_obj_create(content_);
            lv_obj_set_size(gold_ring, 226, 226);
            lv_obj_align(gold_ring, LV_ALIGN_CENTER, 0, -15);
            lv_obj_set_style_radius(gold_ring, LV_RADIUS_CIRCLE, 0);
            lv_obj_set_style_bg_opa(gold_ring, LV_OPA_TRANSP, 0);
            lv_obj_set_style_border_color(gold_ring, sage_gold, 0);
            lv_obj_set_style_border_width(gold_ring, 2, 0);
            lv_obj_clear_flag(gold_ring, (lv_obj_flag_t)(LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE));
            lv_obj_move_background(gold_ring);

            // Rotating Hexagram Star Geometry (Two Overlapping Triangles)
            static lv_point_precise_t tri1_pts[4];
            static lv_point_precise_t tri2_pts[4];
            static float sage_angle = 0.0f;

            lv_obj_t* tri1 = lv_line_create(content_);
            lv_obj_set_style_line_color(tri1, sage_cyan, 0);
            lv_obj_set_style_line_width(tri1, 2, 0);
            lv_obj_align(tri1, LV_ALIGN_CENTER, 0, -15);
            lv_obj_move_background(tri1);

            lv_obj_t* tri2 = lv_line_create(content_);
            lv_obj_set_style_line_color(tri2, sage_gold, 0);
            lv_obj_set_style_line_width(tri2, 2, 0);
            lv_obj_align(tri2, LV_ALIGN_CENTER, 0, -15);
            lv_obj_move_background(tri2);

            struct StarCtx { lv_obj_t* l1; lv_obj_t* l2; };
            static StarCtx sctx = { tri1, tri2 };

            auto update_star = [](lv_timer_t* t) {
                StarCtx* ctx = (StarCtx*)lv_timer_get_user_data(t);
                sage_angle += 0.05f;
                const float cx = 110.0f, cy = 110.0f, r = 104.0f;
                for (int i = 0; i < 4; i++) {
                    float a1 = sage_angle + (i % 3) * (2.0f * 3.14159f / 3.0f);
                    float a2 = -sage_angle + (3.14159f / 3.0f) + (i % 3) * (2.0f * 3.14159f / 3.0f);
                    tri1_pts[i].x = cx + cosf(a1) * r;
                    tri1_pts[i].y = cy + sinf(a1) * r;
                    tri2_pts[i].x = cx + cosf(a2) * r;
                    tri2_pts[i].y = cy + sinf(a2) * r;
                }
                lv_line_set_points(ctx->l1, tri1_pts, 4);
                lv_line_set_points(ctx->l2, tri2_pts, 4);
            };
            lv_timer_create(update_star, 60, &sctx);
        }
        if (chat_message_label_) {
            lv_obj_set_style_text_color(chat_message_label_, lv_color_hex(0xE0F7FA), 0);
            lv_obj_set_style_bg_color(chat_message_label_, sage_pan, 0);
            lv_obj_set_style_bg_opa(chat_message_label_, LV_OPA_80, 0);
            lv_obj_set_style_border_color(chat_message_label_, sage_cyan, 0);
            lv_obj_set_style_border_width(chat_message_label_, 2, 0);
            lv_obj_set_style_radius(chat_message_label_, 8, 0);
            lv_obj_set_style_pad_all(chat_message_label_, 10, 0);
        }
    }
        if (status_bar_) {
            lv_obj_set_style_bg_color(status_bar_, sage_pan, 0);
            lv_obj_set_style_border_color(status_bar_, sage_cyan, 0);
            lv_obj_set_style_border_width(status_bar_, 1, 0);
        }
        if (status_label_) {
            lv_obj_set_style_text_color(status_label_, sage_gold, 0);
        }
        if (content_) {
            lv_obj_set_style_bg_color(content_, sage_bg, 0);
        }
        if (chat_message_label_) {
            lv_obj_set_style_text_color(chat_message_label_, lv_color_hex(0xE0F7FA), 0);
        }

        // Draw glowing concentric Great Sage magic circle rings in background
        if (content_) {
            lv_obj_t* outer_ring = lv_obj_create(content_);
            lv_obj_set_size(outer_ring, 240, 240);
            lv_obj_align(outer_ring, LV_ALIGN_CENTER, 0, -25);
            lv_obj_set_style_radius(outer_ring, LV_RADIUS_CIRCLE, 0);
            lv_obj_set_style_bg_opa(outer_ring, LV_OPA_TRANSP, 0);
            lv_obj_set_style_border_color(outer_ring, sage_cyan, 0);
            lv_obj_set_style_border_width(outer_ring, 2, 0);
            lv_obj_clear_flag(outer_ring, (lv_obj_flag_t)(LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE));
            lv_obj_move_background(outer_ring);

            lv_obj_t* inner_ring = lv_obj_create(content_);
            lv_obj_set_size(inner_ring, 212, 212);
            lv_obj_align(inner_ring, LV_ALIGN_CENTER, 0, -25);
            lv_obj_set_style_radius(inner_ring, LV_RADIUS_CIRCLE, 0);
            lv_obj_set_style_bg_opa(inner_ring, LV_OPA_TRANSP, 0);
            lv_obj_set_style_border_color(inner_ring, sage_gold, 0);
            lv_obj_set_style_border_width(inner_ring, 2, 0);
            lv_obj_clear_flag(inner_ring, (lv_obj_flag_t)(LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE));
            lv_obj_move_background(inner_ring);

            lv_obj_t* core_ring = lv_obj_create(content_);
            lv_obj_set_size(core_ring, 156, 156);
            lv_obj_align(core_ring, LV_ALIGN_CENTER, 0, -25);
            lv_obj_set_style_radius(core_ring, LV_RADIUS_CIRCLE, 0);
            lv_obj_set_style_bg_opa(core_ring, LV_OPA_20, 0);
            lv_obj_set_style_bg_color(core_ring, sage_pan, 0);
            lv_obj_set_style_border_color(core_ring, sage_cyan, 0);
            lv_obj_set_style_border_width(core_ring, 1, 0);
            lv_obj_clear_flag(core_ring, (lv_obj_flag_t)(LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE));
            lv_obj_move_background(core_ring);
        }

    }
};

class CustomBacklight : public Backlight {
public:
    CustomBacklight(esp_lcd_panel_io_handle_t panel_io) : Backlight(), panel_io_(panel_io) {}

protected:
    esp_lcd_panel_io_handle_t panel_io_;

    virtual void SetBrightnessImpl(uint8_t brightness) override {
        auto display = Board::GetInstance().GetDisplay();
        DisplayLockGuard lock(display);
        uint8_t data[1] = {((uint8_t)((255*  brightness) / 100))};
        int lcd_cmd = 0x51;
        lcd_cmd &= 0xff;
        lcd_cmd <<= 8;
        lcd_cmd |= LCD_OPCODE_WRITE_CMD << 24;
        esp_lcd_panel_io_tx_param(panel_io_, lcd_cmd, &data, sizeof(data));
    }
};

class WaveshareEsp32s3TouchAMOLED2inch06 : public WifiBoard {
private:
    i2c_master_bus_handle_t i2c_bus_;
    Pmic* pmic_ = nullptr;
    Button boot_button_;
    CustomLcdDisplay* display_;
    CustomBacklight* backlight_;
    PowerSaveTimer* power_save_timer_;

    void InitializePowerSaveTimer() {
        power_save_timer_ = new PowerSaveTimer(-1, 60, 300);
        power_save_timer_->OnEnterSleepMode([this]() {
            GetDisplay()->SetPowerSaveMode(true);
            GetBacklight()->SetBrightness(20); });
        power_save_timer_->OnExitSleepMode([this]() {
            GetDisplay()->SetPowerSaveMode(false);
            GetBacklight()->RestoreBrightness(); });
        power_save_timer_->OnShutdownRequest([this](){ 
            pmic_->PowerOff(); });
        power_save_timer_->SetEnabled(true);
    }

    void InitializeCodecI2c() {
        // Initialize I2C peripheral
        i2c_master_bus_config_t i2c_bus_cfg = {
            .i2c_port = I2C_NUM_0,
            .sda_io_num = AUDIO_CODEC_I2C_SDA_PIN,
            .scl_io_num = AUDIO_CODEC_I2C_SCL_PIN,
            .clk_source = I2C_CLK_SRC_DEFAULT,
            .flags = {
                .enable_internal_pullup = 1,
            },
        };
        ESP_ERROR_CHECK(i2c_new_master_bus(&i2c_bus_cfg, &i2c_bus_));
    }

    void InitializeAxp2101() {
        ESP_LOGI(TAG, "Init AXP2101");
        pmic_ = new Pmic(i2c_bus_, 0x34);
    }

    void InitializeSpi() {
        spi_bus_config_t buscfg = {};
        buscfg.sclk_io_num = EXAMPLE_PIN_NUM_LCD_PCLK;
        buscfg.data0_io_num = EXAMPLE_PIN_NUM_LCD_DATA0;
        buscfg.data1_io_num = EXAMPLE_PIN_NUM_LCD_DATA1;
        buscfg.data2_io_num = EXAMPLE_PIN_NUM_LCD_DATA2;
        buscfg.data3_io_num = EXAMPLE_PIN_NUM_LCD_DATA3;
        buscfg.max_transfer_sz = DISPLAY_WIDTH*  DISPLAY_HEIGHT*  sizeof(uint16_t);
        buscfg.flags = SPICOMMON_BUSFLAG_QUAD;
        ESP_ERROR_CHECK(spi_bus_initialize(SPI2_HOST, &buscfg, SPI_DMA_CH_AUTO));
    }

    void InitializeButtons() {
        boot_button_.OnClick([this]() {
            auto& app = Application::GetInstance();
            if (app.GetDeviceState() == kDeviceStateStarting) {
                EnterWifiConfigMode();
                return;
            }
            app.ToggleChatState();
        });

#if CONFIG_USE_DEVICE_AEC
        boot_button_.OnDoubleClick([this]() {
            auto& app = Application::GetInstance();
            if (app.GetDeviceState() == kDeviceStateIdle) {
                app.SetAecMode(app.GetAecMode() == kAecOff ? kAecOnDeviceSide : kAecOff);
            }
        });
#endif
    }

    void InitializeSH8601Display() {
        esp_lcd_panel_io_handle_t panel_io = nullptr;
        esp_lcd_panel_handle_t panel = nullptr;

        // 液晶屏控制IO初始化
        ESP_LOGD(TAG, "Install panel IO");
        esp_lcd_panel_io_spi_config_t io_config = {};
        io_config.cs_gpio_num = EXAMPLE_PIN_NUM_LCD_CS;
        io_config.dc_gpio_num = GPIO_NUM_NC;
        io_config.spi_mode = 0;
        io_config.pclk_hz = 40 * 1000 * 1000;
        io_config.trans_queue_depth = 10;
        io_config.lcd_cmd_bits = 32;
        io_config.lcd_param_bits = 8;
        io_config.flags.quad_mode = true;
        ESP_ERROR_CHECK(esp_lcd_new_panel_io_spi(SPI2_HOST, &io_config, &panel_io));

        // 初始化液晶屏驱动芯片
        ESP_LOGD(TAG, "Install LCD driver");
        const sh8601_vendor_config_t vendor_config = {
            .init_cmds = &vendor_specific_init[0],
            .init_cmds_size = sizeof(vendor_specific_init) / sizeof(sh8601_lcd_init_cmd_t),
            .flags = {
                .use_qspi_interface = 1,
            }};

        esp_lcd_panel_dev_config_t panel_config = {};
        panel_config.reset_gpio_num = EXAMPLE_PIN_NUM_LCD_RST;
        panel_config.rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB;
        panel_config.bits_per_pixel = 16;
        panel_config.vendor_config = (void* )&vendor_config;
        ESP_ERROR_CHECK(esp_lcd_new_panel_sh8601(panel_io, &panel_config, &panel));
        esp_lcd_panel_set_gap(panel, 0x16, 0);
        esp_lcd_panel_reset(panel);
        esp_lcd_panel_init(panel);
        esp_lcd_panel_invert_color(panel, false);
        esp_lcd_panel_mirror(panel, DISPLAY_MIRROR_X, DISPLAY_MIRROR_Y);
        esp_lcd_panel_disp_on_off(panel, true);
        display_ = new CustomLcdDisplay(panel_io, panel,
                                        DISPLAY_WIDTH, DISPLAY_HEIGHT, DISPLAY_OFFSET_X, DISPLAY_OFFSET_Y, DISPLAY_MIRROR_X, DISPLAY_MIRROR_Y, DISPLAY_SWAP_XY);
        backlight_ = new CustomBacklight(panel_io);
        backlight_->RestoreBrightness();
    }

    // 初始化工具
    void InitializeTools() {
        auto &mcp_server = McpServer::GetInstance();
        mcp_server.AddTool("self.system.reconfigure_wifi",
            "End this conversation and enter WiFi configuration mode.\n"
            "**CAUTION** You must ask the user to confirm this action.",
            PropertyList(), [this](const PropertyList& properties) {
                EnterWifiConfigMode();
                return true;
            });
    }

public:
    WaveshareEsp32s3TouchAMOLED2inch06() : boot_button_(BOOT_BUTTON_GPIO) {
        InitializePowerSaveTimer();
        InitializeCodecI2c();
        InitializeAxp2101();
        InitializeSpi();
        InitializeSH8601Display();
        ESP_ERROR_CHECK_WITHOUT_ABORT(AddAmoled206Touch(i2c_bus_, GPIO_NUM_9, GPIO_NUM_38));
        InitializeButtons();
        InitializeTools();
    }

    virtual AudioCodec* GetAudioCodec() override {
        static BoxAudioCodec audio_codec(
            i2c_bus_, 
            AUDIO_INPUT_SAMPLE_RATE, 
            AUDIO_OUTPUT_SAMPLE_RATE,
            AUDIO_I2S_GPIO_MCLK, 
            AUDIO_I2S_GPIO_BCLK, 
            AUDIO_I2S_GPIO_WS, 
            AUDIO_I2S_GPIO_DOUT, 
            AUDIO_I2S_GPIO_DIN,
            AUDIO_CODEC_PA_PIN, 
            AUDIO_CODEC_ES8311_ADDR, 
            AUDIO_CODEC_ES7210_ADDR, 
            AUDIO_INPUT_REFERENCE);
        return &audio_codec;
    }

    virtual Display* GetDisplay() override {
        return display_;
    }

    virtual Backlight* GetBacklight() override {
        return backlight_;
    }

    virtual bool GetBatteryLevel(int &level, bool &charging, bool &discharging) override {
        static bool last_discharging = false;
        charging = pmic_->IsCharging();
        discharging = pmic_->IsDischarging();
        if (discharging != last_discharging)
        {
            power_save_timer_->SetEnabled(discharging);
            last_discharging = discharging;
        }

        level = pmic_->GetBatteryLevel();
        return true;
    }

    virtual void SetPowerSaveLevel(PowerSaveLevel level) override {
        if (level != PowerSaveLevel::LOW_POWER) {
            power_save_timer_->WakeUp();
        }
        WifiBoard::SetPowerSaveLevel(level);
    }
};

DECLARE_BOARD(WaveshareEsp32s3TouchAMOLED2inch06);
