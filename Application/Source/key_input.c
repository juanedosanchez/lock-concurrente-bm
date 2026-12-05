/*
 * key_input.c
 *
 * Estados:  IDLE -> DEBOUNCE_PRESS -> HELD -> DEBOUNCE_RELEASE -> IDLE
 *  IDLE              espera una lectura distinta de 0
 *  DEBOUNCE_PRESS    la misma tecla debe mantenerse KEY_DEBOUNCE_MS; luego emite el evento
 *  HELD              tecla confirmada; no emite mas eventos mientras siga pulsada
 *  DEBOUNCE_RELEASE  la tecla debe dejar de leerse KEY_DEBOUNCE_MS para volver a IDLE
 */
#include "key_input.h"
#include "app_config.h"

typedef enum {
	KEY_IDLE,
	KEY_DEBOUNCE_PRESS,
	KEY_HELD,
	KEY_DEBOUNCE_RELEASE
} key_state_t;

static key_state_t state = KEY_IDLE;
static uint8_t candidate_key = 0;
static uint32_t state_since_ms = 0;
static uint32_t last_sample_ms = 0;
static bool event_pending = false;
static uint8_t event_key = 0;

void Key_Input_Init(void){
	state = KEY_IDLE;
	candidate_key = 0;
	state_since_ms = 0;
	last_sample_ms = 0;
	event_pending = false;
}

void Key_Input_Update(uint32_t now_ms, uint8_t raw_key){
	if ((now_ms - last_sample_ms) < KEY_SAMPLE_PERIOD_MS){
		return;
	}
	last_sample_ms = now_ms;

	switch(state){
	case KEY_IDLE:
		if (raw_key != 0){
			candidate_key = raw_key;
			state_since_ms = now_ms;
			state = KEY_DEBOUNCE_PRESS;
		}
		break;
	case KEY_DEBOUNCE_PRESS:
		if (raw_key != candidate_key){
			state = KEY_IDLE;               /* rebote: descarta la lectura */
		}else if ((now_ms - state_since_ms) >= KEY_DEBOUNCE_MS){
			event_key = candidate_key;
			event_pending = true;
			state = KEY_HELD;
		}
		break;
	case KEY_HELD:
		if (raw_key != candidate_key){
			state_since_ms = now_ms;
			state = KEY_DEBOUNCE_RELEASE;
		}
		break;
	case KEY_DEBOUNCE_RELEASE:
		if (raw_key == candidate_key){
			state = KEY_HELD;               /* rebote al soltar */
		}else if ((now_ms - state_since_ms) >= KEY_DEBOUNCE_MS){
			state = KEY_IDLE;
		}
		break;
	}
}

bool Key_Input_Get(uint8_t *key){
	if (!event_pending){
		return false;
	}
	*key = event_key;
	event_pending = false;
	return true;
}
