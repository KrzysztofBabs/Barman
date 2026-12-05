#ifndef MODEL_HPP
#define MODEL_HPP

#include <cstdint>

class ModelListener;

class Model
{
public:
    enum ScreenId
    {
        SCREEN_1,
        SCREEN_2,
        SCREEN_POUR
    };

    Model();

    void bind(ModelListener* listener)
    {
        modelListener = listener;
    }
    void setValve(bool state);

    void setActiveScreen(ScreenId screen)
    {
        activeScreen = screen;
    }
    void leavePourScreen();

    void tick();
protected:
    ModelListener* modelListener;
    ScreenId activeScreen;
    ScreenId returnScreen;
    uint16_t lastPourId;
};

#endif // MODEL_HPP
