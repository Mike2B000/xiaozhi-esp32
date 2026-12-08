#pragma once
#include <lvgl.h>
#include <time.h>
#include <stdlib.h>

class UltraWatchface {
public:
    void Init(lv_obj_t* parent) {
        setenv("TZ", "CST6CDT,M3.2.0,M11.1.0", 1);
        tzset();
        pill_ = lv_btn_create(parent);
        lv_obj_set_size(pill_, 116, 32);
        lv_obj_align(pill_, LV_ALIGN_BOTTOM_MID, 0, -12);
        lv_obj_set_style_radius(pill_, 16, 0);
        lv_obj_set_style_bg_color(pill_, lv_color_hex(0x1A1008), 0);
        lv_obj_set_style_border_color(pill_, lv_color_hex(0xFF6900), 0);
        lv_obj_set_style_border_width(pill_, 2, 0);
        lv_obj_t* pl = lv_label_create(pill_);
        lv_label_set_text(pl, "ULTRA HUD");
        lv_obj_set_style_text_color(pl, lv_color_hex(0xFF6900), 0);
        lv_obj_center(pl);

        screen_ = lv_obj_create(parent);
        lv_obj_set_size(screen_, LV_PCT(100), LV_PCT(100));
        lv_obj_set_style_bg_color(screen_, lv_color_hex(0x000000), 0);
        lv_obj_set_style_border_color(screen_, lv_color_hex(0xFF6900), 0);
        lv_obj_set_style_border_width(screen_, 3, 0);
        lv_obj_set_style_radius(screen_, 54, 0);
        lv_obj_clear_flag(screen_, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_add_flag(screen_, LV_OBJ_FLAG_HIDDEN);

        hdr_ = lv_label_create(screen_);
        lv_label_set_text(hdr_, "MOCHI ULTRA // 410x502");
        lv_obj_set_style_text_color(hdr_, lv_color_hex(0xFF6900), 0);
        lv_obj_align(hdr_, LV_ALIGN_TOP_MID, 0, 18);

        time_lbl_ = lv_label_create(screen_);
        lv_label_set_text(time_lbl_, "12:00");
        lv_obj_set_style_text_color(time_lbl_, lv_color_hex(0xFFFFFF), 0);
        lv_obj_set_style_transform_zoom(time_lbl_, 720, 0);
        lv_obj_align(time_lbl_, LV_ALIGN_CENTER, -35, -55);

        sec_lbl_ = lv_label_create(screen_);
        lv_label_set_text(sec_lbl_, ":00\nTUE 08");
        lv_obj_set_style_text_color(sec_lbl_, lv_color_hex(0xFF6900), 0);
        lv_obj_align(sec_lbl_, LV_ALIGN_CENTER, 115, -35);

        night_btn_ = lv_btn_create(screen_);
        lv_obj_set_size(night_btn_, 165, 58);
        lv_obj_align(night_btn_, LV_ALIGN_BOTTOM_LEFT, 16, -24);
        lv_obj_set_style_bg_color(night_btn_, lv_color_hex(0x181818), 0);
        lv_obj_set_style_radius(night_btn_, 16, 0);
        lv_obj_t* nl = lv_label_create(night_btn_);
        lv_label_set_text(nl, "NIGHT MODE");
        lv_obj_set_style_text_color(nl, lv_color_hex(0xFF3B30), 0);
        lv_obj_center(nl);

        back_btn_ = lv_btn_create(screen_);
        lv_obj_set_size(back_btn_, 165, 58);
        lv_obj_align(back_btn_, LV_ALIGN_BOTTOM_RIGHT, -16, -24);
        lv_obj_set_style_bg_color(back_btn_, lv_color_hex(0xFF6900), 0);
        lv_obj_set_style_radius(back_btn_, 16, 0);
        lv_obj_t* bl = lv_label_create(back_btn_);
        lv_label_set_text(bl, "MOCHI AI >");
        lv_obj_set_style_text_color(bl, lv_color_hex(0x000000), 0);
        lv_obj_center(bl);

        lv_obj_add_event_cb(pill_, [](lv_event_t* e){ static_cast<UltraWatchface*>(lv_event_get_user_data(e))->Show(); }, LV_EVENT_CLICKED, this);
        lv_obj_add_event_cb(back_btn_, [](lv_event_t* e){ static_cast<UltraWatchface*>(lv_event_get_user_data(e))->Hide(); }, LV_EVENT_CLICKED, this);
        lv_obj_add_event_cb(night_btn_, [](lv_event_t* e){ static_cast<UltraWatchface*>(lv_event_get_user_data(e))->ToggleNight(); }, LV_EVENT_CLICKED, this);
        lv_obj_add_event_cb(parent, [](lv_event_t* e){
            auto* s = static_cast<UltraWatchface*>(lv_event_get_user_data(e));
            lv_dir_t d = lv_indev_get_gesture_dir(lv_indev_active());
            if (d == LV_DIR_LEFT) s->Show();
            else if (d == LV_DIR_RIGHT) s->Hide();
        }, LV_EVENT_GESTURE, this);
        lv_timer_create([](lv_timer_t* t){ static_cast<UltraWatchface*>(lv_timer_get_user_data(t))->Tick(); }, 1000, this);
    }
    void Show() { lv_obj_clear_flag(screen_, LV_OBJ_FLAG_HIDDEN); Tick(); }
    void Hide() { lv_obj_add_flag(screen_, LV_OBJ_FLAG_HIDDEN); }
    void ToggleNight() {
        night_ = !night_;
        lv_color_t ac = night_ ? lv_color_hex(0xFF2414) : lv_color_hex(0xFF6900);
        lv_obj_set_style_border_color(screen_, ac, 0);
        lv_obj_set_style_text_color(hdr_, ac, 0);
        lv_obj_set_style_text_color(time_lbl_, night_ ? ac : lv_color_hex(0xFFFFFF), 0);
        lv_obj_set_style_text_color(sec_lbl_, ac, 0);
        lv_obj_set_style_bg_color(back_btn_, ac, 0);
    }
    void Tick() {
        if (lv_obj_has_flag(screen_, LV_OBJ_FLAG_HIDDEN)) return;
        time_t now = time(nullptr);
        struct tm ti; localtime_r(&now, &ti);
        char tb[16], sb[24];
        strftime(tb, sizeof(tb), "%I:%M", &ti);
        strftime(sb, sizeof(sb), ":%S\n%a %d", &ti);
        lv_label_set_text(time_lbl_, tb);
        lv_label_set_text(sec_lbl_, sb);
    }
private:
    bool night_ = false;
    lv_obj_t *pill_=nullptr, *screen_=nullptr, *hdr_=nullptr, *time_lbl_=nullptr, *sec_lbl_=nullptr, *night_btn_=nullptr, *back_btn_=nullptr;
};
