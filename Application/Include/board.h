/*
 * board.h
 *
 * Unico punto de acceso al hardware del shield (LEDs, display, teclado,
 * base de tiempo). Los modulos de logica no incluyen cabeceras del HAL/LL.
 * Todas las funciones hacen una cantidad acotada de trabajo y no esperan.
 */
#ifndef INCLUDE_BOARD_H_
#define INCLUDE_BOARD_H_

#include <stdint.h>
#include <stdbool.h>

typedef enum {
	BOARD_LED_D1,
	BOARD_LED_D2,
	BOARD_LED_D3
} board_led_t;

void Board_Init(void);
uint32_t Board_Millis(void);
uint8_t Board_Key_Scan(void);                 /* 0 si no hay tecla */
void Board_Led_Write(board_led_t led, bool on);
void Board_Display_Refresh(uint8_t *message); /* multiplexa un digito por llamada */
void Board_Heartbeat_Update(void);            /* LED D4: el superloop sigue vivo */

#endif /* INCLUDE_BOARD_H_ */
