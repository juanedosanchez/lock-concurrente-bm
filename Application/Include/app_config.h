/*
 * app_config.h
 *
 * Constantes simbolicas de la aplicacion (tiempos, longitudes, teclas).
 * Todos los tiempos estan en milisegundos.
 */
#ifndef INCLUDE_APP_CONFIG_H_
#define INCLUDE_APP_CONFIG_H_

/* Teclado: muestreo y antirrebote (no bloqueante, basado en tiempo) */
#define KEY_SAMPLE_PERIOD_MS      5U
#define KEY_DEBOUNCE_MS           30U

/* Cerradura */
#define CODE_LENGTH               4U
#define KEY_CLEAR                 '*'     /* cancela la captura en curso */
#define ENTRY_TIMEOUT_MS          8000U   /* inactividad maxima durante una captura */
#define CONFIRM_MS                2000U   /* muestra "_Ok_" tras fijar el codigo */
#define DENIED_MS                 2000U   /* muestra "Fail" tras un codigo erroneo */
#define MAX_FAILED_ATTEMPTS       3U
#define BLOCK_MS                  10000U  /* bloqueo temporal tras agotar intentos */

/* Senalizacion */
#define ACK_PULSE_ACCEPTED_MS     60U     /* D1: tecla aceptada */
#define ACK_PULSE_REJECTED_MS     300U    /* D1: tecla rechazada o ignorada */
#define FEEDBACK_BLINK_MS         100U    /* D1: parpadeo en "Ok" y "Fail" */
#define FEEDBACK_DURATION_MS      2000U
#define BLOCK_BLINK_MS            250U    /* D3: parpadeo durante el bloqueo */
#define MESSAGE_REFRESH_MS        50U     /* reconstruccion del mensaje del display */

#endif /* INCLUDE_APP_CONFIG_H_ */
