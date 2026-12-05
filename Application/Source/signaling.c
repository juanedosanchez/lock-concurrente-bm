/*
 * signaling.c
 *
 * Estados de la FSM:
 *  SIG_STATIC    sin parpadeos de estado; D1 solo con pulsos de tecla
 *  SIG_FEEDBACK  D1 parpadea FEEDBACK_DURATION_MS (eventos CODE_SET y DENIED)
 *  SIG_BLOCKED   D3 parpadea hasta BLOCK_ENDED; D1 sigue mostrando teclas ignoradas
 * El pulso de tecla (ack) es un temporizador independiente que corre en cualquier estado.
 */
#include "signaling.h"
#include "lock_logic.h"
#include "board.h"
#include "app_config.h"

typedef enum {
	SIG_STATIC,
	SIG_FEEDBACK,
	SIG_BLOCKED
} signaling_state_t;

#define MESSAGE_LENGTH 4U
#define BLANK_CHAR     '@'   /* el decodificador del display lo mapea a "apagado" */
#define FILL_CHAR      '_'

static signaling_state_t state;
static uint32_t feedback_since_ms;
static uint32_t blink_ms;           /* ultimo cambio del parpadeo activo */
static bool blink_on;
static uint32_t ack_since_ms;
static uint32_t ack_duration_ms;
static bool ack_active;
static uint32_t message_ms;
static uint8_t message[MESSAGE_LENGTH + 1U];

static bool elapsed(uint32_t now_ms, uint32_t since_ms, uint32_t duration_ms){
	return (now_ms - since_ms) >= duration_ms;
}

static void start_ack(uint32_t now_ms, uint32_t duration_ms){
	ack_active = true;
	ack_since_ms = now_ms;
	ack_duration_ms = duration_ms;
}

static void consume_events(uint32_t now_ms){
	lock_event_t event;

	while ((event = Lock_Logic_Take_Event()) != LOCK_EVT_NONE){
		switch(event){
		case LOCK_EVT_KEY_ACCEPTED:
			start_ack(now_ms, ACK_PULSE_ACCEPTED_MS);
			break;
		case LOCK_EVT_KEY_REJECTED:
			start_ack(now_ms, ACK_PULSE_REJECTED_MS);
			break;
		case LOCK_EVT_CODE_SET:
		case LOCK_EVT_DENIED:
			state = SIG_FEEDBACK;
			feedback_since_ms = now_ms;
			blink_ms = now_ms;
			blink_on = true;
			break;
		case LOCK_EVT_BLOCK_STARTED:
			state = SIG_BLOCKED;
			blink_ms = now_ms;
			blink_on = true;
			break;
		case LOCK_EVT_BLOCK_ENDED:
		case LOCK_EVT_UNLOCKED:
		case LOCK_EVT_TIMEOUT:
		case LOCK_EVT_NONE:
			if (state != SIG_FEEDBACK){
				state = SIG_STATIC;
			}
			break;
		}
	}
}

static void build_message(uint32_t now_ms){
	uint8_t i, digits, seconds;

	switch(Lock_Logic_Get_State()){
	case LOCK_ST_OPEN:
		message[0] = 'O'; message[1] = 'p'; message[2] = 'e'; message[3] = 'n';
		break;
	case LOCK_ST_CONFIRM:
		message[0] = FILL_CHAR; message[1] = 'O'; message[2] = 'k'; message[3] = FILL_CHAR;
		break;
	case LOCK_ST_LOCKED:
		message[0] = 'L'; message[1] = 'o'; message[2] = 'c'; message[3] = 'k';
		break;
	case LOCK_ST_DENIED:
		message[0] = 'F'; message[1] = 'a'; message[2] = 'i'; message[3] = 'l';
		break;
	case LOCK_ST_BLOCKED:
		seconds = Lock_Logic_Get_Block_Seconds(now_ms);
		message[0] = 'b';
		message[1] = BLANK_CHAR;
		message[2] = (seconds >= 10U) ? (uint8_t)('0' + (seconds / 10U)) : BLANK_CHAR;
		message[3] = (uint8_t)('0' + (seconds % 10U));
		break;
	case LOCK_ST_SETTING:
	case LOCK_ST_ENTERING:
		digits = Lock_Logic_Get_Digits();
		for (i = 0; i < MESSAGE_LENGTH; i++){
			message[i] = (i >= (MESSAGE_LENGTH - digits)) ? FILL_CHAR : BLANK_CHAR;
		}
		break;
	}
	message[MESSAGE_LENGTH] = 0;
}

static void update_leds(uint32_t now_ms){
	bool d1 = false;
	bool d3 = false;
	lock_state_t lock_state = Lock_Logic_Get_State();

	switch(state){
	case SIG_STATIC:
		break;
	case SIG_FEEDBACK:
		if (elapsed(now_ms, feedback_since_ms, FEEDBACK_DURATION_MS)){
			state = (lock_state == LOCK_ST_BLOCKED) ? SIG_BLOCKED : SIG_STATIC;
		}else{
			if (elapsed(now_ms, blink_ms, FEEDBACK_BLINK_MS)){
				blink_ms = now_ms;
				blink_on = !blink_on;
			}
			d1 = blink_on;
		}
		break;
	case SIG_BLOCKED:
		if (elapsed(now_ms, blink_ms, BLOCK_BLINK_MS)){
			blink_ms = now_ms;
			blink_on = !blink_on;
		}
		d3 = blink_on;
		break;
	}

	if (ack_active){
		if (elapsed(now_ms, ack_since_ms, ack_duration_ms)){
			ack_active = false;
		}else{
			d1 = true;
		}
	}

	Board_Led_Write(BOARD_LED_D1, d1);
	Board_Led_Write(BOARD_LED_D2, (lock_state == LOCK_ST_LOCKED) || (lock_state == LOCK_ST_ENTERING) ||
			(lock_state == LOCK_ST_DENIED) || (lock_state == LOCK_ST_BLOCKED));
	Board_Led_Write(BOARD_LED_D3, d3);
}

void Signaling_Init(uint32_t now_ms){
	state = SIG_STATIC;
	feedback_since_ms = now_ms;
	blink_ms = now_ms;
	blink_on = false;
	ack_active = false;
	message_ms = now_ms;
	build_message(now_ms);
}

void Signaling_Update(uint32_t now_ms){
	consume_events(now_ms);
	update_leds(now_ms);
	if (elapsed(now_ms, message_ms, MESSAGE_REFRESH_MS)){
		message_ms = now_ms;
		build_message(now_ms);
	}
	Board_Display_Refresh(message);   /* un digito por llamada, con su propia base de 1 ms */
}
