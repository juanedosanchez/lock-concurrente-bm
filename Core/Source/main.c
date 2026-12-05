/*
 * main.c
 *
 *  Created on: Nov 11, 2022
 *      Author: gosor
 */
#include "main.h"
#include "app.h"

int main(void){
	LL_Init1msTick(4000000);

	App_Init();
	while(1){
		Inputs_Update();
		PSM_Process();
		Outputs_Update();
	}
}
