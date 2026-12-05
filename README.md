# Lock Concurrente

Cerradura de cuatro dígitos para la **Nucleo-L476RG**, con keypad 4×4 y shield de cuatro dígitos de siete segmentos. El firmware bare-metal ejecuta tres máquinas de estados en un superloop cooperativo que atiende el teclado con antirrebote, la lógica de la cerradura y la señalización. SysTick proporciona una base de 1 ms, sin RTOS ni retardos bloqueantes.

## Funcionamiento

1. Al reiniciar aparece `OPEN` y D4 parpadea. Teclea cuatro dígitos para fijar el código. El display muestra `_Ok_` y después `Lock`.
2. El código correcto vuelve a abrir la cerradura. Durante una captura, `*` cancela y 8 s sin un dígito válido descartan la entrada.
3. Tras el tercer intento incorrecto y su aviso `Fail`, se activa un bloqueo de 10 s. Si pulsas una tecla, D1 indica el rechazo mientras D3 parpadea y el display sigue descontando. Al vencer el plazo vuelve `Lock`.

## Demostración

[![Vista previa animada de la cuenta regresiva mientras se pulsa una tecla](media/Previa_Bloqueo.gif)](media/Demostracion_Lock_Concurrente.mp4)

[Ver la demostración completa (MP4, sin audio)](media/Demostracion_Lock_Concurrente.mp4)

## Requisitos funcionales

| ID | Requisito | Prueba |
|---|---|---|
| RF-01 | Arrancar en `OPEN`, con D1–D3 apagados y D4 parpadeando. | T01, P1 |
| RF-02 | Fijar el código con cuatro dígitos y enmascarar la captura con guiones. | T02–T03, P2 |
| RF-03 | Mostrar `_Ok_` durante 2 s con D1 parpadeando y pasar a `LOCKED`. | T03–T04, I02–I03, P2 |
| RF-04 | Abrir con el código correcto y apagar D2. | T05, I12, P3 |
| RF-05 | Mostrar `Fail` durante 2 s con D1 parpadeando tras un código incorrecto. Después de los dos primeros fallos, volver a `LOCKED`. | T06–T07, I04, P5 |
| RF-06 | Tras el tercer fallo y su aviso `Fail`, activar 10 s de bloqueo, con D3 parpadeando y la cuenta regresiva visible. | T08, T11, I05–I09, P5 |
| RF-07 | En confirmación, denegación o bloqueo, rechazar las teclas y activar D1 durante 300 ms desde el último rechazo, sin reiniciar el plazo del estado. | T12–T13, I06–I10, P6 |
| RF-08 | Al vencer el bloqueo, volver a `LOCKED` y reiniciar el contador de fallos. | T09–T10, I09–I12, P5, P7 |
| RF-09 | Cancelar la captura con `*` y volver al estado estable anterior. | T16–T17, P9 |
| RF-10 | Descartar la captura después de 8 s sin introducir otro dígito válido. | T18–T19, P8 |
| RF-11 | Rechazar letras y `#` sin añadir un dígito a la captura. | T14–T15, P4 |
| RF-12 | Aplicar 30 ms de antirrebote y emitir un solo evento por pulsación mantenida. | T21–T23, P10 |
| RF-13 | Reiniciar el contador de fallos al abrir con éxito. | T20 |
| RF-14 | Actualizar los módulos sin esperas activas y comprobar los plazos por tiempo transcurrido, incluso al desbordar el contador. | T24 e inspección |
| RF-15 | Mantener el refresco del display durante las pulsaciones y el bloqueo. | I08, P5–P6 |

## Máquinas de estados

El `superloop` llama a `Inputs_Update()`, `PSM_Process()` y `Outputs_Update()`. La entrada entrega eventos a la lógica, y la señalización consume sus eventos y consulta el estado para actualizar los indicadores.

### Entrada · `key_input`

| Estado | Evento o condición | Acción y siguiente estado |
|---|---|---|
| `IDLE` | Detecta una tecla | Guarda la candidata e inicia `DEBOUNCE_PRESS`. |
| `DEBOUNCE_PRESS` | La candidata se mantiene 30 ms | Emite un evento y pasa a `HELD`. Si cambia antes del plazo, descarta la lectura y vuelve a `IDLE`. |
| `HELD` | Deja de detectarse la tecla | Inicia `DEBOUNCE_RELEASE`. |
| `DEBOUNCE_RELEASE` | La tecla deja de detectarse durante 30 ms | Vuelve a `IDLE`. Si reaparece antes, vuelve a `HELD`. |

### Cerradura · `lock_logic`

| Estado | Evento o condición | Acción y siguiente estado |
|---|---|---|
| `OPEN` / `LOCKED` | Primer dígito | Inicia `SETTING` al fijar el código o `ENTERING` al intentar abrir. |
| `SETTING` / `ENTERING` | Dígito antes del cuarto | Guarda el dígito, actualiza el plazo de inactividad y permanece en captura. |
| `SETTING` | Cuarto dígito | Guarda el código y pasa a `CONFIRM`. |
| `ENTERING` | Cuarto dígito | Si coincide, reinicia los fallos y pasa a `OPEN`. Si difiere, suma un fallo y pasa a `DENIED`. |
| `SETTING` / `ENTERING` | `*` o 8 s sin un dígito válido | Descarta la captura y vuelve a `OPEN` o `LOCKED`, respectivamente. |
| `CONFIRM` | Vencen 2 s | Pasa a `LOCKED`. |
| `DENIED` | Vencen 2 s | Vuelve a `LOCKED` o, tras el tercer fallo, inicia `BLOCKED`. |
| `BLOCKED` | Vencen 10 s | Reinicia los fallos y vuelve a `LOCKED`. |

Las teclas inválidas y las pulsaciones en `CONFIRM`, `DENIED` o `BLOCKED` generan un evento de rechazo y dejan correr el plazo vigente.

### Señalización · `signaling`

| Estado | Evento o condición | Acción y siguiente estado |
|---|---|---|
| `STATIC` | Código fijado o intento denegado | Pasa a `FEEDBACK` y activa el parpadeo de D1. |
| `FEEDBACK` | Vencen 2 s | Termina el parpadeo y vuelve a `STATIC` si el bloqueo no ha comenzado. |
| `STATIC` / `FEEDBACK` | Comienza el bloqueo | Pasa a `BLOCKED` y activa el parpadeo de D3. |
| `BLOCKED` | Termina el bloqueo | Apaga D3 y vuelve a `STATIC`. |
| Cualquiera | Tecla aceptada o rechazada | Activa una indicación temporizada en D1 sin cambiar de estado. |

D2 y el mensaje del display se derivan del estado de la cerradura, incluida la cuenta regresiva.

## Drivers

`board.c` adapta la aplicación a los [drivers y cabeceras de `Drivers/LIB`](Drivers/LIB/README.md).

| Driver | Periférico | Interfaz utilizada |
|---|---|---|
| [`keypad.c`](Drivers/LIB/Source/keypad.c) | Matriz 4×4 por GPIO | `Keypad_Init()` y `Keypad_Scan()`. |
| [`mf_shield.c`](Drivers/LIB/Source/mf_shield.c) | LEDs D1–D4 y display multiplexado | `Dx_Init()`, `Display_Init()`, control de LEDs, `FSM_Write_D4()` y `FSM_D4_Blink()`. |
| [`systick.c`](Drivers/LIB/Source/systick.c) | SysTick de 1 ms | `SysTick_Handler()` incrementa el contador `volatile` y `Get_Tick()` lo lee. |


## Compilar y grabar

Monta el shield y conecta el keypad según la [guía de cableado de CN10](Drivers/LIB/README.md). Abre esta carpeta en **VS Code con PlatformIO IDE**, selecciona **nucleo_l476rg** y ejecuta **Build**. Con la Nucleo conectada por el USB de ST-LINK (CN1), ejecuta **Upload** y comprueba **Verified OK**.

## Entregables

| Entregable | Contenido |
|---|---|
| Código y compilación | [Aplicación](Application/), [superloop](Core/Source/main.c), [drivers](Drivers/LIB/) y [configuración de PlatformIO](platformio.ini) |
| Informe y documentación | [Informe IEEE en PDF](Informe_Lock_Concurrente.pdf), [fuente LaTeX](Informe_Lock_Concurrente.tex) y [documentación técnica](docs/Documentacion_tecnica.md) con requisitos, arquitectura, estados, interfaces y reutilización |
| Hardware | [Componentes, periféricos y pines](Drivers/LIB/README.md#cableado) |
| Verificación | [Pruebas en computador y en placa](docs/Documentacion_tecnica.md#12-pruebas) y [limitaciones](docs/Documentacion_tecnica.md#13-limitaciones) |
| Demostración | [Video de funcionamiento concurrente](media/Demostracion_Lock_Concurrente.mp4) |

**Estado de verificación.** Pasaron 38 comprobaciones en computador y las 10 pruebas funcionales en placa dieron el resultado esperado. La carga por ST-LINK quedó verificada. Durante el bloqueo, D1 indicó el rechazo de teclas mientras D3 y la cuenta regresiva siguieron activos.
