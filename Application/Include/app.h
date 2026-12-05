/*
 * app.h
 *
 * Capa de aplicacion: une las tres FSM y las llama desde el superloop.
 */
#ifndef INCLUDE_APP_H_
#define INCLUDE_APP_H_

void App_Init(void);
void Inputs_Update(void);    /* FSM 1: teclado */
void PSM_Process(void);      /* FSM 2: logica de la cerradura */
void Outputs_Update(void);   /* FSM 3: LEDs y display */

#endif /* INCLUDE_APP_H_ */
