/*
 * app.c
 *
 * Flujo de datos por vuelta del superloop:
 *   teclado --(evento de tecla)--> logica --(estado + eventos)--> senalizacion
 */
#include "app.h"
#include "board.h"
#include "key_input.h"
#include "lock_logic.h"
#include "signaling.h"

void App_Init(void){
	uint32_t now_ms;

	Board_Init();
	now_ms = Board_Millis();
	Key_Input_Init();
	Lock_Logic_Init(now_ms);
	Signaling_Init(now_ms);
}

void Inputs_Update(void){
	Key_Input_Update(Board_Millis(), Board_Key_Scan());
}

void PSM_Process(void){
	uint8_t key = 0;
	bool has_key = Key_Input_Get(&key);

	Lock_Logic_Update(Board_Millis(), has_key, key);
}

void Outputs_Update(void){
	Signaling_Update(Board_Millis());
	Board_Heartbeat_Update();
}
