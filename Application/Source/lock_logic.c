/*
 * lock_logic.c
 *
 * Tabla de transiciones (evento -> accion):
 *
 *  Estado     Evento                          Accion / siguiente estado
 *  OPEN       digito                          guarda 1er digito             -> SETTING
 *  SETTING    digito (n<4)                    guarda digito                 -> SETTING
 *  SETTING    digito (n=4)                    codigo fijado                 -> CONFIRM
 *  SETTING    KEY_CLEAR / inactividad 8 s     descarta captura              -> OPEN
 *  CONFIRM    2 s                                                           -> LOCKED
 *  LOCKED     digito                          guarda 1er digito             -> ENTERING
 *  ENTERING   digito (n<4)                    guarda digito                 -> ENTERING
 *  ENTERING   digito (n=4), coincide          fallos=0                      -> OPEN
 *  ENTERING   digito (n=4), no coincide       fallos++                      -> DENIED
 *  ENTERING   KEY_CLEAR / inactividad 8 s     descarta captura              -> LOCKED
 *  DENIED     2 s, fallos < 3                                               -> LOCKED
 *  DENIED     2 s, fallos = 3                                               -> BLOCKED
 *  BLOCKED    10 s                            fallos=0                      -> LOCKED
 *  CONFIRM, DENIED, BLOCKED: cualquier tecla se rechaza y el temporizador sigue corriendo.
 *  Tecla no valida en cualquier estado: se rechaza sin cambiar de estado.
 */
#include <string.h>
#include "lock_logic.h"
#include "app_config.h"

#define EVENT_QUEUE_SIZE 4U

static lock_state_t state;
static uint8_t stored_code[CODE_LENGTH];
static uint8_t typed_code[CODE_LENGTH];
static uint8_t digits_typed;
static uint8_t failed_attempts;
static uint32_t state_since_ms;      /* entrada al estado (temporizadores de estado) */
static uint32_t last_key_ms;         /* ultima tecla aceptada (inactividad) */

static lock_event_t event_queue[EVENT_QUEUE_SIZE];
static uint8_t queue_head, queue_count;

static void push_event(lock_event_t event){
	if (queue_count < EVENT_QUEUE_SIZE){
		event_queue[(queue_head + queue_count) % EVENT_QUEUE_SIZE] = event;
		queue_count++;
	}
}

static void enter_state(lock_state_t next, uint32_t now_ms){
	state = next;
	state_since_ms = now_ms;
}

static bool is_digit(uint8_t key){
	return (key >= '0') && (key <= '9');
}

static bool elapsed(uint32_t now_ms, uint32_t since_ms, uint32_t duration_ms){
	return (now_ms - since_ms) >= duration_ms;
}

/* Captura de dígitos compartida por SETTING y ENTERING. Devuelve true si se completo. */
static bool capture_key(uint8_t key, uint8_t *buffer, uint32_t now_ms){
	buffer[digits_typed++] = key;
	last_key_ms = now_ms;
	push_event(LOCK_EVT_KEY_ACCEPTED);
	return digits_typed == CODE_LENGTH;
}

static void handle_key(uint32_t now_ms, uint8_t key){
	switch(state){
	case LOCK_ST_OPEN:
		if (is_digit(key)){
			digits_typed = 0;
			capture_key(key, stored_code, now_ms);
			enter_state(LOCK_ST_SETTING, now_ms);
		}else{
			push_event(LOCK_EVT_KEY_REJECTED);
		}
		break;
	case LOCK_ST_SETTING:
		if (is_digit(key)){
			if (capture_key(key, stored_code, now_ms)){
				digits_typed = 0;
				push_event(LOCK_EVT_CODE_SET);
				enter_state(LOCK_ST_CONFIRM, now_ms);
			}
		}else if (key == KEY_CLEAR){
			digits_typed = 0;
			push_event(LOCK_EVT_KEY_ACCEPTED);
			enter_state(LOCK_ST_OPEN, now_ms);
		}else{
			push_event(LOCK_EVT_KEY_REJECTED);
		}
		break;
	case LOCK_ST_LOCKED:
		if (is_digit(key)){
			digits_typed = 0;
			capture_key(key, typed_code, now_ms);
			enter_state(LOCK_ST_ENTERING, now_ms);
		}else{
			push_event(LOCK_EVT_KEY_REJECTED);
		}
		break;
	case LOCK_ST_ENTERING:
		if (is_digit(key)){
			if (capture_key(key, typed_code, now_ms)){
				digits_typed = 0;
				if (memcmp(stored_code, typed_code, CODE_LENGTH) == 0){
					failed_attempts = 0;
					push_event(LOCK_EVT_UNLOCKED);
					enter_state(LOCK_ST_OPEN, now_ms);
				}else{
					failed_attempts++;
					push_event(LOCK_EVT_DENIED);
					enter_state(LOCK_ST_DENIED, now_ms);
				}
			}
		}else if (key == KEY_CLEAR){
			digits_typed = 0;
			push_event(LOCK_EVT_KEY_ACCEPTED);
			enter_state(LOCK_ST_LOCKED, now_ms);
		}else{
			push_event(LOCK_EVT_KEY_REJECTED);
		}
		break;
	case LOCK_ST_CONFIRM:
	case LOCK_ST_DENIED:
	case LOCK_ST_BLOCKED:
		push_event(LOCK_EVT_KEY_REJECTED);   /* entrada ignorada; el temporizador no se toca */
		break;
	}
}

static void handle_time(uint32_t now_ms){
	switch(state){
	case LOCK_ST_SETTING:
		if (elapsed(now_ms, last_key_ms, ENTRY_TIMEOUT_MS)){
			digits_typed = 0;
			push_event(LOCK_EVT_TIMEOUT);
			enter_state(LOCK_ST_OPEN, now_ms);
		}
		break;
	case LOCK_ST_ENTERING:
		if (elapsed(now_ms, last_key_ms, ENTRY_TIMEOUT_MS)){
			digits_typed = 0;
			push_event(LOCK_EVT_TIMEOUT);
			enter_state(LOCK_ST_LOCKED, now_ms);
		}
		break;
	case LOCK_ST_CONFIRM:
		if (elapsed(now_ms, state_since_ms, CONFIRM_MS)){
			enter_state(LOCK_ST_LOCKED, now_ms);
		}
		break;
	case LOCK_ST_DENIED:
		if (elapsed(now_ms, state_since_ms, DENIED_MS)){
			if (failed_attempts >= MAX_FAILED_ATTEMPTS){
				push_event(LOCK_EVT_BLOCK_STARTED);
				enter_state(LOCK_ST_BLOCKED, now_ms);
			}else{
				enter_state(LOCK_ST_LOCKED, now_ms);
			}
		}
		break;
	case LOCK_ST_BLOCKED:
		if (elapsed(now_ms, state_since_ms, BLOCK_MS)){
			failed_attempts = 0;
			push_event(LOCK_EVT_BLOCK_ENDED);
			enter_state(LOCK_ST_LOCKED, now_ms);
		}
		break;
	case LOCK_ST_OPEN:
	case LOCK_ST_LOCKED:
		break;
	}
}

void Lock_Logic_Init(uint32_t now_ms){
	memset(stored_code, 0, sizeof(stored_code));
	memset(typed_code, 0, sizeof(typed_code));
	digits_typed = 0;
	failed_attempts = 0;
	queue_head = 0;
	queue_count = 0;
	last_key_ms = now_ms;
	enter_state(LOCK_ST_OPEN, now_ms);
}

void Lock_Logic_Update(uint32_t now_ms, bool has_key, uint8_t key){
	if (has_key){
		handle_key(now_ms, key);
	}
	handle_time(now_ms);
}

lock_state_t Lock_Logic_Get_State(void){
	return state;
}

uint8_t Lock_Logic_Get_Digits(void){
	return digits_typed;
}

uint8_t Lock_Logic_Get_Block_Seconds(uint32_t now_ms){
	uint32_t elapsed_ms = now_ms - state_since_ms;

	if ((state != LOCK_ST_BLOCKED) || (elapsed_ms >= BLOCK_MS)){
		return 0;
	}
	return (uint8_t)(((BLOCK_MS - elapsed_ms) + 999U) / 1000U);
}

lock_event_t Lock_Logic_Take_Event(void){
	lock_event_t event;

	if (queue_count == 0){
		return LOCK_EVT_NONE;
	}
	event = event_queue[queue_head];
	queue_head = (queue_head + 1U) % EVENT_QUEUE_SIZE;
	queue_count--;
	return event;
}
