/*
 * lock_logic.h
 *
 * FSM 2 - Logica de la cerradura (sin acceso a hardware).
 * Recibe teclas y la hora, y publica su estado y eventos para que otros
 * modulos reaccionen sin que esta FSM sepa que existen.
 */
#ifndef INCLUDE_LOCK_LOGIC_H_
#define INCLUDE_LOCK_LOGIC_H_

#include <stdint.h>
#include <stdbool.h>

typedef enum {
	LOCK_ST_OPEN,       /* abierta, esperando un codigo nuevo */
	LOCK_ST_SETTING,    /* capturando el codigo nuevo */
	LOCK_ST_CONFIRM,    /* codigo guardado, mensaje "Ok" temporizado */
	LOCK_ST_LOCKED,     /* cerrada */
	LOCK_ST_ENTERING,   /* capturando el codigo para abrir */
	LOCK_ST_DENIED,     /* codigo erroneo, mensaje temporizado */
	LOCK_ST_BLOCKED     /* bloqueo temporal por intentos agotados */
} lock_state_t;

typedef enum {
	LOCK_EVT_NONE,
	LOCK_EVT_KEY_ACCEPTED,
	LOCK_EVT_KEY_REJECTED,
	LOCK_EVT_CODE_SET,
	LOCK_EVT_UNLOCKED,
	LOCK_EVT_DENIED,
	LOCK_EVT_BLOCK_STARTED,
	LOCK_EVT_BLOCK_ENDED,
	LOCK_EVT_TIMEOUT
} lock_event_t;

void Lock_Logic_Init(uint32_t now_ms);

/* Una llamada por vuelta del superloop. has_key indica si 'key' es valida. */
void Lock_Logic_Update(uint32_t now_ms, bool has_key, uint8_t key);

lock_state_t Lock_Logic_Get_State(void);
uint8_t Lock_Logic_Get_Digits(void);                       /* digitos capturados */
uint8_t Lock_Logic_Get_Block_Seconds(uint32_t now_ms);     /* segundos restantes del bloqueo */
lock_event_t Lock_Logic_Take_Event(void);                  /* LOCK_EVT_NONE si la cola esta vacia */

#endif /* INCLUDE_LOCK_LOGIC_H_ */
