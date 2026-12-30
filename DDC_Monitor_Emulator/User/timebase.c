#include "timebase.h"
#include "ch32v20x.h"

/*
 * Free-running TIM2 1 ms timebase used for SCDC status timing.
 *
 * APB1 is HCLK/2 on this part, while the timer clock is the usual x2 APB
 * clock, so a prescaler derived from SystemCoreClock gives an approximate
 * millisecond counter.  Exact absolute timing is not critical here; it is
 * only used to avoid reporting SCDC lock status in the same DDC transaction
 * that configures scrambling.
 */
void Timebase_Init(void)
{
    TIM_TimeBaseInitTypeDef tim;
    uint32_t timer_clock = SystemCoreClock;

    RCC_APB1PeriphClockCmd(RCC_APB1Periph_TIM2, ENABLE);
    tim.TIM_Prescaler = (uint16_t)((timer_clock / 1000000U) - 1U);
    tim.TIM_Period = 999U;
    tim.TIM_ClockDivision = TIM_CKD_DIV1;
    tim.TIM_CounterMode = TIM_CounterMode_Up;
    tim.TIM_RepetitionCounter = 0U;
    TIM_TimeBaseInit(TIM2, &tim);
    TIM_SetCounter(TIM2, 0U);
    TIM_Cmd(TIM2, ENABLE);

}

uint16_t Timebase_Millis(void)
{
    return TIM_GetCounter(TIM2);
}
