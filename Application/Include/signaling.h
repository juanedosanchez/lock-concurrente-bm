/*
 * signaling.h
 *
 * FSM 3 - Senalizacion: LEDs y display. Solo observa a la logica
 * (estado y eventos); nunca modifica su comportamiento.
 *
 *  D1  pulso por tecla (aceptada/rechazada); parpadeo rapido en "Ok" y "Fail"
 *  D2  encendido mientras la cerradura esta cerrada
 *  D3  parpadeo durante el bloqueo temporal
 *  D4  latido del superloop (lo maneja Board_Heartbeat_Update)
 */
#ifndef INCLUDE_SIGNALING_H_
#define INCLUDE_SIGNALING_H_

#include <stdint.h>

void Signaling_Init(uint32_t now_ms);
void Signaling_Update(uint32_t now_ms);

#endif /* INCLUDE_SIGNALING_H_ */
