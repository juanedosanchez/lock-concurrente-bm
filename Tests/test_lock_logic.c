/*
 * test_lock_logic.c
 *
 * Pruebas en el PC de key_input y lock_logic con tiempo simulado.
 * Cada caso imprime condicion inicial, accion, esperado y obtenido.
 * Compilar y ejecutar:  make test
 */
#include <stdio.h>
#include <string.h>
#include "key_input.h"
#include "lock_logic.h"
#include "app_config.h"

static uint32_t now;
static int failures;
static int checks;

static const char *state_name(lock_state_t s){
	static const char *names[] = {"OPEN","SETTING","CONFIRM","LOCKED","ENTERING","DENIED","BLOCKED"};
	return names[s];
}

static void reset(void){
	now = 1000;
	Key_Input_Init();
	Lock_Logic_Init(now);
	while (Lock_Logic_Take_Event() != LOCK_EVT_NONE) {}
}

/* Una vuelta de superloop: lee teclado (raw), avanza FSM 1 y FSM 2. */
static void loop_once(uint8_t raw){
	uint8_t key = 0;
	Key_Input_Update(now, raw);
	bool has = Key_Input_Get(&key);
	Lock_Logic_Update(now, has, key);
}

static void run_ms(uint32_t ms, uint8_t raw){
	for (uint32_t t = 0; t < ms; t++){
		loop_once(raw);
		now++;
	}
}

static void press(uint8_t key){      /* pulsacion limpia: 80 ms pulsada, 80 ms suelta */
	run_ms(80, key);
	run_ms(80, 0);
}

static void type(const char *keys){
	while (*keys) { press((uint8_t)*keys++); }
}

static void expect_state(const char *id, const char *action, lock_state_t expected){
	lock_state_t got = Lock_Logic_Get_State();
	checks++;
	printf("%-5s %-58s esperado=%-8s obtenido=%-8s %s\n", id, action, state_name(expected),
	       state_name(got), got == expected ? "OK" : "FALLA");
	if (got != expected) failures++;
}

static void expect_int(const char *id, const char *action, int expected, int got){
	checks++;
	printf("%-5s %-58s esperado=%-8d obtenido=%-8d %s\n", id, action, expected, got,
	       got == expected ? "OK" : "FALLA");
	if (got != expected) failures++;
}

static void set_code(void){ type("1234"); run_ms(CONFIRM_MS + 50, 0); }

int main(void){
	int events;
	uint32_t t0;

	reset();
	expect_state("T01", "Arranque", LOCK_ST_OPEN);

	reset(); type("12");
	expect_state("T02", "Dos digitos en OPEN", LOCK_ST_SETTING);
	expect_int("T02b", "Digitos capturados", 2, Lock_Logic_Get_Digits());

	reset(); type("1234");
	expect_state("T03", "Cuarto digito fija el codigo", LOCK_ST_CONFIRM);
	run_ms(CONFIRM_MS + 50, 0);
	expect_state("T04", "Vence CONFIRM (2 s)", LOCK_ST_LOCKED);

	reset(); set_code(); type("1234");
	expect_state("T05", "Codigo correcto abre", LOCK_ST_OPEN);

	reset(); set_code(); type("1111");
	expect_state("T06", "Codigo incorrecto", LOCK_ST_DENIED);
	run_ms(DENIED_MS + 50, 0);
	expect_state("T07", "Vence DENIED (1 fallo)", LOCK_ST_LOCKED);

	reset(); set_code();
	for (int i = 0; i < 3; i++){ type("1111"); run_ms(DENIED_MS + 50, 0); }
	expect_state("T08", "Tercer fallo -> bloqueo", LOCK_ST_BLOCKED);
	run_ms(BLOCK_MS + 50, 0);
	expect_state("T09", "Vence BLOCKED (10 s)", LOCK_ST_LOCKED);
	type("1234");
	expect_state("T10", "Tras el bloqueo el codigo correcto abre", LOCK_ST_OPEN);

	/* Concurrencia: el teclado sigue atendido y el bloqueo sigue corriendo */
	reset(); set_code();
	for (int i = 0; i < 3; i++){ type("1111"); run_ms(DENIED_MS + 50, 0); }
	while (Lock_Logic_Take_Event() != LOCK_EVT_NONE) {}
	t0 = now;
	run_ms(3000, 0);
	expect_int("T11", "Segundos restantes a los ~3 s de bloqueo", 7, Lock_Logic_Get_Block_Seconds(now));
	events = 0;
	for (const char *k = "12345"; *k; k++){   /* como la senalizacion: vacia la cola en cada vuelta */
		press((uint8_t)*k);
		for (lock_event_t e; (e = Lock_Logic_Take_Event()) != LOCK_EVT_NONE;) { if (e == LOCK_EVT_KEY_REJECTED) events++; }
	}
	expect_int("T12", "Teclas durante bloqueo: eventos KEY_REJECTED", 5, events);
	expect_state("T12b", "Teclas durante bloqueo no cambian el estado", LOCK_ST_BLOCKED);
	run_ms(BLOCK_MS - (now - t0) + 100, 0);
	expect_state("T13", "El bloqueo vence a los 10 s pese a las teclas", LOCK_ST_LOCKED);

	/* Entradas invalidas */
	reset(); type("A#");
	expect_state("T14", "Teclas no numericas en OPEN se ignoran", LOCK_ST_OPEN);
	reset(); type("12A");
	expect_int("T15", "Tecla invalida en captura no cuenta", 2, Lock_Logic_Get_Digits());
	reset(); type("12*");
	expect_state("T16", "'*' cancela la captura del codigo", LOCK_ST_OPEN);
	reset(); set_code(); type("12*");
	expect_state("T17", "'*' cancela la captura al abrir", LOCK_ST_LOCKED);

	/* Inactividad */
	reset(); type("12"); run_ms(ENTRY_TIMEOUT_MS + 50, 0);
	expect_state("T18", "Inactividad al fijar codigo -> OPEN", LOCK_ST_OPEN);
	reset(); set_code(); type("12"); run_ms(ENTRY_TIMEOUT_MS + 50, 0);
	expect_state("T19", "Inactividad al abrir -> LOCKED", LOCK_ST_LOCKED);

	/* Contador de fallos se reinicia al abrir */
	reset(); set_code();
	type("1111"); run_ms(DENIED_MS + 50, 0); type("1111"); run_ms(DENIED_MS + 50, 0); type("1234");
	set_code();
	type("1111"); run_ms(DENIED_MS + 50, 0);
	expect_state("T20", "Fallos previos no se acumulan tras abrir", LOCK_ST_LOCKED);

	/* Antirrebote */
	reset();
	for (int i = 0; i < 5; i++){ run_ms(3, '1'); run_ms(3, 0); }
	run_ms(100, 0);
	expect_state("T21", "Rebotes < 30 ms no generan tecla", LOCK_ST_OPEN);
	run_ms(500, '1');
	expect_int("T22", "Tecla mantenida 500 ms genera 1 sola pulsacion", 1, Lock_Logic_Get_Digits());
	run_ms(100, 0);
	run_ms(60, '2');
	run_ms(5, 0);
	run_ms(5, '2');
	run_ms(5, 0);
	run_ms(80, '2');
	run_ms(80, 0);
	expect_int("T23", "Rebote al soltar no duplica la pulsacion", 2, Lock_Logic_Get_Digits());

	/* Desborde del contador de milisegundos */
	reset();
	now = 0xFFFFFF00U; Lock_Logic_Init(now); Key_Input_Init();
	type("1234");
	run_ms(CONFIRM_MS + 50, 0);
	expect_state("T24", "Temporizacion correcta al desbordar uint32_t", LOCK_ST_LOCKED);

	printf("\n%d pruebas, %d fallas\n", checks, failures);
	return failures ? 1 : 0;
}
