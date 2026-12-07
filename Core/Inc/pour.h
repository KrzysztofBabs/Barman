#ifndef POUR_H
#define POUR_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define POUR_STEP_MAX      4
#define POUR_RECIPE_COUNT  3

typedef enum
{
    POUR_IDLE = 0,
    POUR_BOTTLE,
    POUR_RECIPE,
    POUR_MIX
} PourKind;

typedef struct
{
    PourKind kind;
    uint8_t recipe;
    uint8_t bottle;
    uint8_t step;
    uint8_t stepCount;
    uint8_t stopped;
    uint16_t pourId;
    uint32_t elapsedMs;
    uint32_t totalMs;
} PourState;

void Pour_Init(void);

uint8_t Pour_StartBottle(uint8_t bottle);
uint8_t Pour_StartBottleMs(uint8_t bottle, uint16_t ms);
uint8_t Pour_StartRecipe(uint8_t recipe);
uint8_t Pour_StartMix(const uint8_t *bottles, const uint16_t *times, uint8_t count);

void Pour_Stop(void);

uint8_t Pour_IsBusy(void);
void Pour_GetState(PourState *state);
const char *Pour_GetRecipeName(uint8_t recipe);

#ifdef __cplusplus
}
#endif

#endif
