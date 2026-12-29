/* Native C++ bridge for MainMenu's StepperGroup and MainMenuItem (in main_menu.c).
 * Gives MainMenuItem a genuine Clang++ Stepper vtable and constructs StepperGroup via placement new. */

#include "common.h"
#include "engine/menu/stepper.h"
#include "engine/gfx/ordering_table.h"
#include "engine/math/sin_cos.h"
#include "engine/sound/sound_control.h"
#include "engine/system/memory.h"
#include "title/title_classes.h"
#include <new>

extern "C" {
    extern s32 MAIN_MENU_CURSOR;
    extern const TitleImage MAIN_MENU_IMAGES[14];
    s32 getMainMenuItemY(s32 index);
    void *mainMenuDrawImage(u_long *ot, s32 x, s32 y, const TitleImage *image, s32 semiTrans);
}

class PcMainMenuItem : public Stepper {
public:
    const TitleImage *label;
    s32 flashPhase;
    s32 y;
    s32 frame;
    s32 locked;

    PcMainMenuItem(const TitleImage *lbl, s32 isLocked) : Stepper(0) {
        label = lbl;
        flashPhase = 0;
        y = 0x2000;
        frame = 0;
        locked = isLocked;
    }

    void focus(s32 arg) override {
        (void)arg;
        soundControlPlaySound(&SOUND_CONTROL, SOUND_MENU_CURSOR, 0);
    }

    s32 cancel(s32 arg, s32 held, s32 own) override {
        (void)arg; (void)held;
        if (own != 0) return -1;
        soundControlPlaySound(&SOUND_CONTROL, SOUND_MENU_BACK, 0);
        return 0;
    }

    s32 confirm(s32 arg, s32 held, s32 own) override {
        (void)arg; (void)held;
        if (own != 0) return 0;
        if (locked == 1) {
            soundControlPlaySound(&SOUND_CONTROL, SOUND_MENU_REFUSE, 0);
            return -1;
        }
        soundControlPlaySound(&SOUND_CONTROL, SOUND_MENU_CONFIRM, 0);
        return 0;
    }

    s32 input(s32 arg, s32 held, u32 buttons) override {
        (void)arg; (void)held; (void)buttons;
        flashPhase += 0x180;
        if (flashPhase >= 0x5A00) {
            stepperCloseGroup(index);
        }
        return 1;
    }

    void draw(s32 arg, s32 isCurrent, s32 active) override {
        (void)arg; (void)active;
        u_long *front = FRAME_OT.firstDrawn + 5;
        if (index * 8 < frame) {
            y += ((getMainMenuItemY(index) << 4) - y) >> 3;
        }
        SPRT *sprt = (SPRT *)mainMenuDrawImage(front, 0x80, y >> 4, label, 0);
        s32 brightness = COS_SIN_TABLE[flashPhase & 0xFFF].cos >> 7;
        brightness += isCurrent ? 0x80 : 0x40;
        setRGB0(sprt, brightness, brightness, brightness);
        if (isCurrent) {
            MAIN_MENU_CURSOR = index;
        }
        sprt = (SPRT *)mainMenuDrawImage(front, 0x82, (y >> 4) + 4, &MAIN_MENU_IMAGES[11], 1);
        setRGB0(sprt, 0x40, 0x40, 0x40);
        frame++;
    }
};

static_assert(sizeof(StepperGroup) <= 0x44, "StepperGroup must fit inside MainMenuGroup (0x44 bytes)");

extern "C" {

void *pc_mainMenuItem_create(const TitleImage *label, s32 locked) {
    return new PcMainMenuItem(label, locked);
}

void pc_stepperGroup_init(void *mem, s32 in_chrg, const StepperButtons *buttons) {
    (void)in_chrg;
    new (mem) StepperGroup(buttons);
}

void pc_stepperGroup_destroy(void *mem, s32 flags) {
    (void)flags;
    ((StepperGroup *)mem)->~StepperGroup();
}

void pc_stepperGroup_setWraps(void *mem, s32 wraps) {
    ((StepperGroup *)mem)->wraps = wraps ? 1 : 0;
}

}
