/*
 * key_input.h
 *
 * FSM 1 - Gestion de entradas: antirrebote no bloqueante y generacion de
 * un evento por cada pulsacion. No espera a que se suelte la tecla: el
 * evento se entrega al confirmarse la pulsacion y la FSM sigue evolucionando.
 * No depende del hardware: recibe la lectura cruda como parametro.
 */
#ifndef INCLUDE_KEY_INPUT_H_
#define INCLUDE_KEY_INPUT_H_

#include <stdint.h>
#include <stdbool.h>

void Key_Input_Init(void);

/* raw_key: 0 si no hay tecla, o el caracter leido del teclado. */
void Key_Input_Update(uint32_t now_ms, uint8_t raw_key);

/* Entrega y consume el evento pendiente. Devuelve false si no hay ninguno. */
bool Key_Input_Get(uint8_t *key);

#endif /* INCLUDE_KEY_INPUT_H_ */
