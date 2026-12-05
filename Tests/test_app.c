/* Integración del superloop con reloj, teclado y salidas simulados. */
#include <stdio.h>
#include <string.h>
#include "app.h"
#include "app_config.h"
#include "board.h"
#include "lock_logic.h"

static uint32_t now_ms;
static uint8_t raw_key;
static bool leds[BOARD_LED_D3 + 1];
static char display[5];
static unsigned display_calls;
static unsigned heartbeat_calls;
static unsigned failures;

void Board_Init(void){}
uint32_t Board_Millis(void){ return now_ms; }
uint8_t Board_Key_Scan(void){ return raw_key; }
void Board_Led_Write(board_led_t led, bool on){ leds[led] = on; }
void Board_Heartbeat_Update(void){ heartbeat_calls++; }

void Board_Display_Refresh(uint8_t *message){
	memcpy(display, message, sizeof(display));
	display_calls++;
}

static void advance(uint32_t duration_ms, uint8_t key){
	raw_key = key;
	for (uint32_t i = 0; i < duration_ms; i++){
		now_ms++;
		Inputs_Update();
		PSM_Process();
		Outputs_Update();
	}
}

static void type(const char *keys){
	for (; *keys; keys++){
		advance(100, (uint8_t)*keys);
		advance(100, 0);
	}
}

static void expect(const char *id, const char *expected, bool passed){
	printf("%s esperado: %s | obtenido: %s\n", id, expected,
	       passed ? "coincide" : "FALLA");
	if (!passed){
		printf("    t=%lu, estado=%d, display=%s, D1=%d, D2=%d, D3=%d\n",
		       (unsigned long)now_ms, Lock_Logic_Get_State(), display,
		       leds[BOARD_LED_D1], leds[BOARD_LED_D2], leds[BOARD_LED_D3]);
		failures++;
	}
}

int main(void){
	App_Init();
	advance(1, 0);
	expect("I01", "Open y D1-D3 apagados",
	       strcmp(display, "Open") == 0 &&
	       !leds[BOARD_LED_D1] && !leds[BOARD_LED_D2] && !leds[BOARD_LED_D3]);

	type("1234");
	expect("I02", "_Ok_ al fijar el codigo", strcmp(display, "_Ok_") == 0);
	advance(CONFIRM_MS, 0);
	expect("I03", "Lock con D2 encendido",
	       strcmp(display, "Lock") == 0 && leds[BOARD_LED_D2]);

	for (unsigned attempt = 1; attempt <= MAX_FAILED_ATTEMPTS; attempt++){
		type("1111");
		if (attempt < MAX_FAILED_ATTEMPTS){
			advance(DENIED_MS, 0);
		}
	}
	expect("I04", "Fail durante la tercera denegacion", strcmp(display, "Fail") == 0);
	for (uint32_t i = 0; i < DENIED_MS && Lock_Logic_Get_State() == LOCK_ST_DENIED; i++){
		advance(1, 0);
	}
	uint32_t blocked_at = now_ms;
	advance(MESSAGE_REFRESH_MS, 0);
	expect("I05", "b@10 con D2 y D3 encendidos",
	       strcmp(display, "b@10") == 0 && leds[BOARD_LED_D2] && leds[BOARD_LED_D3]);

	unsigned frames_before = display_calls;
	unsigned heartbeat_before = heartbeat_calls;
	advance(100, '1');
	expect("I06", "D1 confirma rechazo mientras D3 y el contador siguen activos",
	       leds[BOARD_LED_D1] && leds[BOARD_LED_D3] && strcmp(display, "b@10") == 0);
	advance(100, '1');
	bool d3_toggled = !leds[BOARD_LED_D3];
	advance(900, '1');
	expect("I07", "D3 conmuta y el display llega a b@@9 sin reemitir el pulso de D1",
	       d3_toggled && !leds[BOARD_LED_D1] && leds[BOARD_LED_D3] && strcmp(display, "b@@9") == 0);
	expect("I08", "se atienden el display y D4 en las 1100 vueltas",
	       display_calls - frames_before == 1100 && heartbeat_calls - heartbeat_before == 1100);

	advance(BLOCK_MS - (now_ms - blocked_at) - 1U, '1');
	expect("I09", "sigue bloqueado 1 ms antes del plazo, display en b@@1",
	       Lock_Logic_Get_State() == LOCK_ST_BLOCKED && strcmp(display, "b@@1") == 0);
	advance(1, '1');
	expect("I10", "vence exactamente a los 10000 ms y D3 se apaga",
	       Lock_Logic_Get_State() == LOCK_ST_LOCKED && !leds[BOARD_LED_D3]);
	advance(100, '1');
	expect("I11", "la tecla mantenida en el bloqueo no inicia una captura",
	       Lock_Logic_Get_Digits() == 0 && strcmp(display, "Lock") == 0);
	advance(100, 0);
	type("1234");
	expect("I12", "codigo correcto abre y apaga D2",
	       strcmp(display, "Open") == 0 && !leds[BOARD_LED_D2]);

	return failures ? 1 : 0;
}
