/*
 * board.c
 *
 * Adaptador entre la aplicacion y la biblioteca del shield (mf_shield, keypad, systick).
 */
#include "board.h"
#include "main.h"

void Board_Init(void){
	Dx_Init();
	Board_Led_Write(BOARD_LED_D1, false);
	Board_Led_Write(BOARD_LED_D2, false);
	Board_Led_Write(BOARD_LED_D3, false);
	Keypad_Init();
	Display_Init();
}

uint32_t Board_Millis(void){
	return Get_Tick();
}

uint8_t Board_Key_Scan(void){
	return Keypad_Scan();
}

void Board_Led_Write(board_led_t led, bool on){
	/* Los LEDs del shield son activos en bajo; la biblioteca ya lo resuelve. */
	switch(led){
	case BOARD_LED_D1:
		if (on) { D1_On(); } else { D1_Off(); }
		break;
	case BOARD_LED_D2:
		if (on) { D2_On(); } else { D2_Off(); }
		break;
	case BOARD_LED_D3:
		if (on) { D3_On(); } else { D3_Off(); }
		break;
	}
}

void Board_Display_Refresh(uint8_t *message){
	FSM_Write_D4(message);
}

void Board_Heartbeat_Update(void){
	FSM_D4_Blink();
}
