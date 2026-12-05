/*
 * systick.c
 *
 *  Created on: Nov 2, 2022
 *      Author: gosor
 */

#include "systick.h"

/* La ISR escribe el contador; el superloop lo lee por Get_Tick(). */
static volatile uint32_t msTick = 0;

void SysTick_Handler(void){
	SysTick_Callback();
}

void SysTick_Callback(void){
	msTick++;
}

uint32_t Get_Tick(void){
	return msTick;
}
