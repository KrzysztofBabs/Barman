#ifndef SCREEN2VIEW_HPP
#define SCREEN2VIEW_HPP

#include <gui_generated/screen2_screen/Screen2ViewBase.hpp>
#include <gui/screen2_screen/Screen2Presenter.hpp>
#include "pour.h"

extern "C"{
    const char *GetBottleName(uint8_t bottle_id);
    uint16_t GetBottleVolume(uint8_t bottle_id);
    uint8_t GetBottleNamesVersion(void);
    void SetMixerState(uint8_t state);
}

class Screen2View : public Screen2ViewBase
{
public:
    Screen2View();
    virtual ~Screen2View() {}
    virtual void setupScreen();
    virtual void tearDownScreen();

    virtual void selectDrink1();
    virtual void selectDrink2();
    virtual void selectDrink3();
    virtual void selectDrink4();

    virtual void toggleMixer();

    virtual void handleTickEvent();

protected:

    uint8_t lastBottleNamesVersion;
    static bool mixerOn;

    void updateBottleNames();
    void updateMixerButton();
};

#endif // SCREEN2VIEW_HPP
