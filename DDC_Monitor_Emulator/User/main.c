/********************************** (C) COPYRIGHT *******************************
 * File Name          : main.c
 * Author             : WCH
 * Version            : V1.0.0
 * Date               : 2021/06/06
 * Description        : Main program body.
 *********************************************************************************
 * Copyright (c) 2021 Nanjing Qinheng Microelectronics Co., Ltd.
 * Attention: This software (modified or not) and binary are used for 
 * microcontroller manufactured by Nanjing Qinheng Microelectronics.
 *******************************************************************************/

/*
 *@Note
 *USART Print debugging routine:
 *USART1_Tx(PA9).
 *This example demonstrates using USART1(PA9) as a print debug port output.
 *
 */

#include "debug.h"
#include "ddc_sim.h"
#include "config_store.h"
#include "uart_protocol.h"
#include "timebase.h"
#include "scdc_forward.h"

/*********************************************************************
 * @fn      main
 *
 * @brief   Main program.
 *
 * @return  none
 */
int main(void)
{
    NVIC_PriorityGroupConfig(NVIC_PriorityGroup_1);
    SystemCoreClockUpdate();
    Delay_Init();
    Timebase_Init();

    /*
     * GPU-facing DDC: PB10=SCL, PB11=SDA, PA15 controls HPD through 2N7002.
     * Downstream DDC: PB8/PB9 are GPIO software-I2C master pins.
     */
    DDC_Sim_Init();
    SCDC_Forward_Init();

    /* Load the last valid flash slot, or use the built-in MAG defaults. */
    ConfigStore_Init();
    DDC_Sim_ApplyConfig(&g_device_config);
    UART_Protocol_Init();

    /* Let the bus settle with HPD low, then assert HPD and start answering DDC. */
    Delay_Ms(50);
    DDC_Sim_HpdEnable();

    while(1)
    {
        DDC_Sim_Poll();
        UART_Protocol_Poll();
    }
}
