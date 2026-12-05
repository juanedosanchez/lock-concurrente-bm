# Cerradura con bloqueo temporal — firmware bare-metal cooperativo

**Placa:** Nucleo-L476RG (STM32L476RG, Cortex-M4F), keypad externo 4×4 y shield del curso (display de 4 dígitos y LEDs D1–D4)
**Lenguaje:** C (`gnu11`) con las bibliotecas LL de STMicroelectronics
**Sin:** RTOS, HAL, `HAL_Delay`, `LL_mDelay` ni esperas activas

> Las fórmulas usan notación LaTeX (`$...$`). Se ven en GitHub y en la vista previa de Markdown de VS Code (`⇧⌘V`).
> La [portada del proyecto](../README.md) reúne el video y los archivos de entrega. Este documento desarrolla los requisitos, el diseño y la verificación.

---

## Tabla de contenido

1. [Qué es y qué hace](#1-qué-es-y-qué-hace)
2. [Qué no hace](#2-qué-no-hace)
3. [Hardware](#3-hardware)
4. [Requisitos funcionales](#4-requisitos-funcionales)
5. [Arquitectura](#5-arquitectura)
6. [Máquinas de estados](#6-máquinas-de-estados)
7. [Referencia de funciones](#7-referencia-de-funciones)
8. [Temporización y matemática del diseño](#8-temporización-y-matemática-del-diseño)
9. [Cómo se hizo](#9-cómo-se-hizo)
10. [Comparación con la cerradura original](#10-comparación-con-la-cerradura-original)
11. [Compilar, grabar y depurar](#11-compilar-grabar-y-depurar)
12. [Pruebas](#12-pruebas)
13. [Limitaciones](#13-limitaciones)
14. [Estructura de carpetas](#14-estructura-de-carpetas)

---

## 1. Qué es y qué hace

Es una **cerradura electrónica de 4 dígitos** con bloqueo temporal tras intentos fallidos. Se opera con el teclado 4×4 y se ve en el display y los LEDs del shield.

### 1.1 Uso normal

1. **Arranque.** La cerradura está *abierta* y el display muestra `Open`.
2. **Fijar el código.** Se teclean 4 dígitos. El display muestra un `_` por cada dígito capturado (`___`, `__`, `_`…). Al completar el cuarto aparece `_Ok_` durante 2 s con D1 parpadeando.
3. **Cerrada.** El display muestra `Lock` y D2 queda encendido.
4. **Abrir.** Se teclea el código. Si es correcto, la cerradura pasa a `Open` y D2 se apaga.
5. **Código incorrecto.** El display muestra `Fail` 2 s con D1 parpadeando y vuelve a `Lock`.
6. **Tres fallos seguidos.** Entra en **bloqueo de 10 s**. El display muestra `b` seguido de los segundos restantes (`b 10`, `b 9`, … `b 1`), D3 parpadea y el teclado no abre nada. Al terminar, vuelve a `Lock` con el contador de fallos en 0.

### 1.2 Reglas adicionales

- **`*`** cancela la captura en curso y vuelve al estado estable (`Open` o `Lock`).
- **8 s sin teclas** durante una captura la descartan.
- **Teclas no válidas** (`A`–`D`, `#`) se rechazan sin contar como dígito.
- **Durante `_Ok_`, `Fail` y el bloqueo**, cada tecla se rechaza con un pulso de D1 de 300 ms y no altera ningún temporizador.
- **Abrir con éxito** pone el contador de fallos en 0.

### 1.3 Señalización

| LED / display | Significado | Pin |
|---|---|---|
| D1 | Pulso de 60 ms por tecla aceptada, de 300 ms por tecla rechazada, y parpadeo rápido (100 ms) en `_Ok_` y `Fail` | PA5 |
| D2 | Encendido mientras la cerradura está cerrada | PA6 |
| D3 | Parpadeo de 250 ms durante el bloqueo | PA7 |
| D4 | Latido del superloop, parpadeo de 1 Hz: si se detiene, el programa se colgó | PB6 |
| Display | Mensajes de estado, `_` por dígito y cuenta regresiva | LCLK PB5 · SRCLK PA8 · SER PA9 |

---

## 2. Qué no hace

Para evitar suposiciones al presentar el proyecto:

| No hace | Consecuencia |
|---|---|
| Guardar el código en memoria no volátil | El código vive en RAM. Al reiniciar se pierde y la cerradura vuelve a `Open` |
| Recordar el bloqueo tras un reset | Un reset (botón RESET o corte de energía) elude el bloqueo de 10 s |
| Mostrar los dígitos tecleados | Muestra `_` por cada dígito, así que nadie puede leerlos en el display |
| Aceptar códigos de longitud distinta de 4 | `CODE_LENGTH` es una constante de compilación |
| Cambiar el código sin abrirla | Sólo se puede fijar un código nuevo desde `Open` |
| Atender dos teclas a la vez | `Keypad_Scan` devuelve sólo la primera tecla que detecta |
| Controlar una cerradura física | No hay salida de potencia: D2 es el único indicador |
| Usar interrupciones propias | La única ISR es `SysTick_Handler`, de la biblioteca |
| Ejecutar los temporizadores con hardware (TIM) | Todos son comparaciones en software contra `Get_Tick()` |

---

## 3. Hardware

### 3.1 Placa

- **MCU:** STM32L476RG (Cortex-M4F, 1 MiB de flash, 128 KB de SRAM).
- **Reloj:** HCLK = 4 MHz (MSI, valor por defecto). No se configuró un reloj más rápido porque no hace falta.
- **Depurador:** ST-LINK integrado en la Nucleo, conectado por el USB CN1.

### 3.2 Teclado 4×4

Matriz de 4 filas (entradas con *pull-up*) y 4 columnas (salidas).

| | |
|---|---|
| Filas | PA12, PA11, PB12, PB11 |
| Columnas | PB2, PB1, PB15, PB14 |

`Keypad_Scan` baja una columna a la vez y lee las filas. Una fila en 0 indica tecla pulsada:

| | Col 0 | Col 1 | Col 2 | Col 3 |
|---|:-:|:-:|:-:|:-:|
| Fila 0 | `1` | `2` | `3` | `A` |
| Fila 1 | `4` | `5` | `6` | `B` |
| Fila 2 | `7` | `8` | `9` | `C` |
| Fila 3 | `*` | `0` | `#` | `D` |

Devuelve el carácter de la primera tecla encontrada, o `0` si no hay ninguna.

### 3.3 Display de 4 dígitos

Los dígitos y los segmentos se controlan con **registros de desplazamiento** (LCLK = latch, SRCLK = reloj, SER = dato). Cada escritura envía 16 bits: 8 de segmentos (punto + a–g, activos en bajo) y 8 de selección de dígito. Sólo **un dígito está encendido a la vez**: el display se *multiplexa*, y el ojo integra los cuatro como si fueran continuos.

Las letras se dibujan con una tabla de 7 segmentos indexada por `carácter − '0'`, en `Drivers/LIB/Source/mf_shield.c`. Algunos caracteres especiales:

| Carácter | Efecto |
|---|---|
| `@` | Dígito apagado (`0x00`) |
| `_` | Sólo el segmento inferior |

Algunas letras no se pueden dibujar con exactitud en 7 segmentos: `k`, `b` y `c` se ven como una aproximación. La `n` de `Open` se dibuja como una "∩" (segmentos a, b, c, e, f = `0x76`).

---

## 4. Requisitos funcionales

| ID | Requisito | Prueba |
|---|---|---|
| RF-01 | Al arrancar, estado `OPEN`, display `Open`, D1–D3 apagados y D4 parpadeando | T01, P1 |
| RF-02 | En `OPEN`, 4 dígitos fijan el código; el display muestra un `_` por dígito capturado | T02, T02b, T03 |
| RF-03 | Al fijar el código se muestra `_Ok_` 2 s con D1 parpadeando y luego pasa a `LOCKED` | T03, T04 |
| RF-04 | En `LOCKED`, el código correcto pasa a `OPEN` y apaga D2 | T05 |
| RF-05 | Mostrar `Fail` durante 2 s con D1 parpadeando tras un código incorrecto. Después de los dos primeros fallos, volver a `LOCKED`. | T06, T07 |
| RF-06 | Tras el tercer fallo y su aviso `Fail`, activar 10 s de bloqueo, con D3 parpadeando y la cuenta regresiva visible. | T08, T11 |
| RF-07 | En confirmación, denegación o bloqueo, rechazar las teclas y activar D1 durante 300 ms desde el último rechazo, sin reiniciar el plazo del estado. | T12, T12b, T13, I06–I10, P6 |
| RF-08 | Al vencer el bloqueo se vuelve a `LOCKED` con el contador de fallos en 0 | T09, T10 |
| RF-09 | `*` cancela la captura en curso | T16, T17 |
| RF-10 | Descartar la captura después de 8 s sin introducir otro dígito válido. | T18, T19 |
| RF-11 | Teclas no válidas se rechazan sin contar como dígito | T14, T15 |
| RF-12 | Antirrebote de 30 ms; una pulsación genera un solo evento aunque se mantenga | T21, T22, T23 |
| RF-13 | Abrir con éxito reinicia el contador de fallos | T20 |
| RF-14 | Ninguna función del superloop espera: todo son comparaciones `now − t0`, correctas al desbordar `uint32_t` | T24, inspección |
| RF-15 | El display se refresca continuamente, incluso durante bloqueo y entradas | I08, P5, P6 |

---

## 5. Arquitectura

### 5.1 Vista general

```
main.c ── superloop ──► Inputs_Update ─► PSM_Process ─► Outputs_Update
                            │               │               │
                        key_input        lock_logic      signaling
                        (FSM 1)          (FSM 2)         (FSM 3)
                            │   evento      │ estado +      │
                            └── de tecla ──►│ eventos ─────►│
                            ▲                               ▼
                         board.c  ◄──────────────────── board.c
                       (teclado)                 (LEDs, display, latido)
                            ▲
                    Drivers/LIB (keypad, mf_shield, systick) + LL
```

El **superloop** de `main.c`:

```c
int main(void){
	LL_Init1msTick(4000000);   /* SysTick a 1 ms con HCLK = 4 MHz */
	App_Init();
	while(1){
		Inputs_Update();       /* FSM 1: teclado */
		PSM_Process();         /* FSM 2: lógica */
		Outputs_Update();      /* FSM 3: LEDs y display */
	}
}
```

### 5.2 Módulos

| Módulo | Responsabilidad | Hardware |
|---|---|---|
| `key_input` (FSM 1) | Antirrebote y un evento por pulsación | No |
| `lock_logic` (FSM 2) | Reglas de la cerradura y todos sus temporizadores | No |
| `signaling` (FSM 3) | LEDs y mensaje del display según estado y eventos | Vía `board` |
| `board` | Único acceso a la biblioteca del shield | Sí |
| `app` | Une las FSM y fija el orden de llamada | No |
| `app_config.h` | Constantes simbólicas (tiempos, longitudes, teclas) | — |

### 5.3 Principios de diseño

- **Separación de responsabilidades.** `lock_logic` ignora LEDs y display. `signaling` sólo observa; nunca modifica el comportamiento de la lógica.
- **Sin variables globales compartidas.** Cada módulo guarda su estado en variables `static` y lo expone con funciones (`Get_State`, `Get_Digits`…).
- **Comunicación por eventos.** El único "dato" que viaja de FSM 1 a FSM 2 es el evento de tecla (1 posición). De FSM 2 a FSM 3 viaja un estado y una cola circular de 4 eventos que `signaling` vacía en cada vuelta.
- **Sin esperas.** Cada función hace una cantidad acotada de trabajo y retorna. Ver §7.5.
- **Lógica sin hardware.** `key_input` y `lock_logic` no incluyen cabeceras de LL, así que compilan en el PC (`make test`).

### 5.4 Interfaz de eventos de `lock_logic`

| Evento | Se publica cuando | Lo usa |
|---|---|---|
| `KEY_ACCEPTED` | Un dígito o `*` se acepta | D1: pulso de 60 ms |
| `KEY_REJECTED` | Tecla inválida, o cualquier tecla en `CONFIRM`/`DENIED`/`BLOCKED` | D1: pulso de 300 ms |
| `CODE_SET` | Se completa el código nuevo | D1 parpadea 2 s |
| `DENIED` | Código incorrecto | D1 parpadea 2 s |
| `UNLOCKED` | Código correcto | — |
| `BLOCK_STARTED` | Terminan los 2 s de `DENIED` con 3 fallos | D3 parpadea |
| `BLOCK_ENDED` | Vencen los 10 s | D3 se apaga |
| `TIMEOUT` | 8 s sin teclas durante una captura | — |

---

## 6. Máquinas de estados

### 6.1 FSM 1 — `key_input` (antirrebote)

```mermaid
stateDiagram-v2
    [*] --> IDLE
    IDLE --> DEBOUNCE_PRESS: lectura ≠ 0
    DEBOUNCE_PRESS --> IDLE: otra lectura (rebote)
    DEBOUNCE_PRESS --> HELD: misma tecla ≥ 30 ms / emite evento
    HELD --> DEBOUNCE_RELEASE: lectura distinta
    DEBOUNCE_RELEASE --> HELD: vuelve la tecla (rebote al soltar)
    DEBOUNCE_RELEASE --> IDLE: ≥ 30 ms sin la tecla
```

| Estado | Condición | Acción | Siguiente |
|---|---|---|---|
| `IDLE` | lectura ≠ 0 | guarda candidata y marca tiempo | `DEBOUNCE_PRESS` |
| `DEBOUNCE_PRESS` | lectura ≠ candidata | descarta (rebote) | `IDLE` |
| `DEBOUNCE_PRESS` | misma tecla ≥ 30 ms | **emite evento** | `HELD` |
| `HELD` | lectura ≠ tecla | marca tiempo | `DEBOUNCE_RELEASE` |
| `DEBOUNCE_RELEASE` | lectura = tecla | descarta (rebote al soltar) | `HELD` |
| `DEBOUNCE_RELEASE` | ≥ 30 ms sin la tecla | — | `IDLE` |

Muestrea cada 5 ms (`KEY_SAMPLE_PERIOD_MS`). En ningún estado espera.

### 6.2 FSM 2 — `lock_logic`

```mermaid
stateDiagram-v2
    [*] --> OPEN
    OPEN --> SETTING: dígito
    SETTING --> SETTING: dígito (n<4)
    SETTING --> CONFIRM: 4º dígito
    SETTING --> OPEN: '*' o 8 s sin teclas
    CONFIRM --> LOCKED: 2 s
    LOCKED --> ENTERING: dígito
    ENTERING --> ENTERING: dígito (n<4)
    ENTERING --> OPEN: 4º dígito, código correcto
    ENTERING --> DENIED: 4º dígito, código incorrecto (fallos++)
    ENTERING --> LOCKED: '*' o 8 s sin teclas
    DENIED --> LOCKED: 2 s, fallos < 3
    DENIED --> BLOCKED: 2 s, fallos = 3
    BLOCKED --> LOCKED: 10 s (fallos = 0)
```

| Estado | Evento / condición | Acción | Evento publicado |
|---|---|---|---|
| `OPEN` | dígito | guarda dígito 1 | `KEY_ACCEPTED` |
| `OPEN`, `LOCKED` | tecla no numérica | ninguna | `KEY_REJECTED` |
| `SETTING` | 4º dígito | código fijado | `KEY_ACCEPTED`, `CODE_SET` |
| `SETTING`, `ENTERING` | `*` | descarta captura | `KEY_ACCEPTED` |
| `SETTING`, `ENTERING` | 8 s sin teclas | descarta captura | `TIMEOUT` |
| `ENTERING` | 4º dígito, coincide | fallos = 0 | `UNLOCKED` |
| `ENTERING` | 4º dígito, no coincide | fallos++ | `DENIED` |
| `DENIED` | 2 s y fallos = 3 | — | `BLOCK_STARTED` |
| `BLOCKED` | 10 s | fallos = 0 | `BLOCK_ENDED` |
| `CONFIRM`, `DENIED`, `BLOCKED` | cualquier tecla | ignorada; **el temporizador no se reinicia** | `KEY_REJECTED` |

### 6.3 FSM 3 — `signaling`

| Estado | Evento / condición | Acción | Siguiente |
|---|---|---|---|
| `STATIC` | `CODE_SET` o `DENIED` | D1 empieza a parpadear (100 ms) | `FEEDBACK` |
| `STATIC` | `BLOCK_STARTED` | D3 empieza a parpadear (250 ms) | `BLOCKED` |
| `FEEDBACK` | 2 s | D1 deja de parpadear | `STATIC` (o `BLOCKED` si el bloqueo ya empezó) |
| `FEEDBACK` | `BLOCK_STARTED` | pasa a parpadear D3 | `BLOCKED` |
| `BLOCKED` | `BLOCK_ENDED` | D3 apagado | `STATIC` |
| cualquiera | `KEY_ACCEPTED` / `KEY_REJECTED` | pulso de D1 de 60 ms / 300 ms (temporizador independiente) | sin cambio |

D2 y el mensaje del display se derivan en cada llamada del estado de `lock_logic`; el mensaje se reconstruye cada 50 ms (`MESSAGE_REFRESH_MS`).

---

## 7. Referencia de funciones

### 7.1 `app` — capa de aplicación (`app.c`)

| Función | Qué hace |
|---|---|
| `App_Init()` | Inicializa la placa y las tres FSM con la hora actual |
| `Inputs_Update()` | Lee el teclado crudo y avanza `key_input`: `Key_Input_Update(Board_Millis(), Board_Key_Scan())` |
| `PSM_Process()` | Toma el evento de tecla pendiente, si hay, y avanza `lock_logic` |
| `Outputs_Update()` | Avanza `signaling` y el latido de D4 |

### 7.2 `key_input` — FSM 1 (`key_input.c`)

| Función | Parámetros | Retorno | Qué hace |
|---|---|---|---|
| `Key_Input_Init()` | — | — | Estado `IDLE` y sin evento pendiente |
| `Key_Input_Update(now_ms, raw_key)` | hora en ms; tecla cruda (`0` si ninguna) | — | Muestrea cada 5 ms y avanza el antirrebote. Si confirma una pulsación, guarda un evento |
| `Key_Input_Get(&key)` | puntero a la tecla | `true` si había evento | Entrega y consume el evento pendiente |

### 7.3 `lock_logic` — FSM 2 (`lock_logic.c`)

| Función | Parámetros | Retorno | Qué hace |
|---|---|---|---|
| `Lock_Logic_Init(now_ms)` | hora | — | Estado `OPEN`, sin código, sin fallos, cola vacía |
| `Lock_Logic_Update(now_ms, has_key, key)` | hora; si hay tecla; tecla | — | Procesa la tecla (si hay) y luego los temporizadores. Se llama **una vez por vuelta** |
| `Lock_Logic_Get_State()` | — | `lock_state_t` | Estado actual |
| `Lock_Logic_Get_Digits()` | — | `uint8_t` | Dígitos capturados (0–4) |
| `Lock_Logic_Get_Block_Seconds(now_ms)` | hora | `uint8_t` | Segundos restantes del bloqueo, redondeados hacia arriba. `0` si no está bloqueada |
| `Lock_Logic_Take_Event()` | — | `lock_event_t` | Saca un evento de la cola, o `LOCK_EVT_NONE` |

Funciones internas (`static`):

| Función | Qué hace |
|---|---|
| `handle_key(now, key)` | Una tabla de decisiones por estado actual (ver §6.2) |
| `handle_time(now)` | Revisa los vencimientos de cada estado temporizado |
| `capture_key(key, buf, now)` | Guarda un dígito, actualiza `last_key_ms`, publica `KEY_ACCEPTED`. Devuelve `true` si completó los 4 |
| `enter_state(next, now)` | Cambia de estado y marca `state_since_ms` |
| `push_event(e)` | Agrega a la cola circular de 4 posiciones. Si está llena, descarta el evento |
| `is_digit(k)` | `'0' ≤ k ≤ '9'` |
| `elapsed(now, since, dur)` | `(now − since) ≥ dur`, correcto al desbordar `uint32_t` |

Temporizadores: `state_since_ms` mide la permanencia en el estado actual (2 s en `CONFIRM`/`DENIED`, 10 s en `BLOCKED`). `last_key_ms` mide la inactividad de una captura (8 s).

### 7.4 `signaling` — FSM 3 (`signaling.c`)

| Función | Qué hace |
|---|---|
| `Signaling_Init(now_ms)` | Estado `STATIC`, sin pulsos activos y mensaje inicial |
| `Signaling_Update(now_ms)` | Consume eventos, actualiza LEDs y reconstruye el mensaje cada 50 ms. Refresca un dígito del display en cada llamada |

Internas: `consume_events` (vacía la cola con un `while` de ≤ 4 iteraciones), `build_message` (arma los 4 caracteres según el estado), `update_leds` (D1, D2 y D3), `start_ack` (inicia un pulso de D1).

### 7.5 `board` — adaptador al hardware (`board.c`)

| Función | Qué hace | Llama a |
|---|---|---|
| `Board_Init()` | Inicializa LEDs, teclado y display; apaga D1–D3 | `Dx_Init`, `Keypad_Init`, `Display_Init` |
| `Board_Millis()` | Hora en ms | `Get_Tick` |
| `Board_Key_Scan()` | Tecla pulsada o `0` | `Keypad_Scan` |
| `Board_Led_Write(led, on)` | Enciende o apaga D1–D3 | `D1/D2/D3_On/Off` |
| `Board_Display_Refresh(msg)` | Escribe como máximo un dígito por llamada | `FSM_Write_D4` |
| `Board_Heartbeat_Update()` | Parpadeo de D4 | `FSM_D4_Blink` |

### 7.6 Biblioteca del shield (`Drivers/LIB`)

| Función | Trabajo por llamada | ¿Bloquea? |
|---|---|---|
| `Keypad_Scan` | 4 columnas × 4 lecturas de GPIO | No |
| `FSM_Write_D4` | 1 dígito cada ≥ 1 ms: 16 pulsos de reloj y 1 latch | No |
| `FSM_D4_Blink` | Compara tiempo; a lo sumo conmuta un pin (cada 500 ms) | No |
| `D1..D3_On/Off/Toggle` | Una escritura de GPIO | No |
| `Get_Tick` | Devuelve `msTick` | No |
| `SysTick_Handler` | Incrementa `msTick` cada 1 ms | No |
| `LL_Init1msTick` | Sólo en `main` antes del superloop | No aplica |

No se usa `HAL_Delay`, `LL_mDelay` ni bucles `while` de espera. Los únicos `while` son el superloop y el vaciado de la cola de eventos, acotado a 4 iteraciones.

---

## 8. Temporización y matemática del diseño

### 8.1 Base de tiempo

Con HCLK = 4 MHz y una interrupción cada 1 ms, la recarga de SysTick es

$$
\text{RELOAD} = f_{\text{HCLK}} \cdot T_{\text{tick}} - 1 = 4\,000\,000 \times 10^{-3} - 1 = 3999
$$

(`LL_Init1msTick(4000000)`). `SysTick_Handler` incrementa `msTick` y `Get_Tick()` lo devuelve.

### 8.2 Comparaciones sin esperas

```c
static bool elapsed(uint32_t now_ms, uint32_t since_ms, uint32_t duration_ms){
	return (now_ms - since_ms) >= duration_ms;
}
```

### 8.3 Desbordamiento de `uint32_t`

`msTick` es un entero de 32 bits en ms y se desborda cada

$$
2^{32}\ \text{ms} \approx 4{,}29\times 10^{9}\ \text{ms} \approx 49{,}7\ \text{días}
$$

La resta sin signo se evalúa módulo $2^{32}$:

$$
\Delta t = (t_{\text{now}} - t_0) \bmod 2^{32}
$$

y da el tiempo correcto aunque $t_{\text{now}} < t_0$ por haber dado la vuelta, siempre que el intervalo real sea menor que $2^{32}$ ms. Aquí el máximo es 10 s. La prueba T24 lo verifica.

### 8.4 Antirrebote

Con $T_s = 5\ \text{ms}$ y $T_d = 30\ \text{ms}$, una pulsación se acepta sólo si la misma tecla se lee sin interrupción durante $T_d$:

$$
\text{evento} \iff \forall\, t \in [t_0,\; t_0 + T_d]:\ k(t) = k_0
$$

Si la tecla se detecta con retraso $\delta_1 \in [0, T_s)$ y se confirma en la primera muestra con $\Delta t \ge T_d$, la latencia es

$$
L \approx \delta_1 + T_d + \delta_2,\quad \delta_1,\delta_2 \in [0, T_s)
\;\Rightarrow\; 30\ \text{ms} \le L < 40\ \text{ms}
$$

### 8.5 Cuenta regresiva

Los segundos restantes se redondean hacia arriba, para mostrar `b 1` hasta el final y no `b 0`:

$$
s = \left\lceil \frac{T_{\text{block}} - \Delta t}{1000} \right\rceil
$$

Con $\lceil a/b \rceil = \lfloor (a + b - 1)/b \rfloor$ el código queda:

```c
(uint8_t)(((BLOCK_MS - elapsed_ms) + 999U) / 1000U)
```

### 8.6 Refresco del display

Un dígito por milisegundo; el cuadro completo de 4 dígitos tarda 4 ms:

$$
f_{\text{refresco}} = \frac{1}{4 \times 1\ \text{ms}} = 250\ \text{Hz}
$$

Es mucho más alta que el umbral de parpadeo visible (~60 Hz) y se mantiene durante el bloqueo y las entradas.

### 8.7 Memoria

`arm-none-eabi-size` (compilado con `-Os`):

| text | data | bss |
|---:|---:|---:|
| 3816 B | 8 B | 1664 B |

$$
\text{Flash} \approx \frac{3816 + 8}{1\,048\,576} \approx 0{,}36\ \%
\qquad
\text{RAM} \approx \frac{8 + 1664}{131\,072} \approx 1{,}3\ \%
$$

Sin contar la pila.

### 8.8 Constantes (`app_config.h`)

| Constante | Valor | Uso |
|---|---:|---|
| `KEY_SAMPLE_PERIOD_MS` | 5 ms | Muestreo del teclado |
| `KEY_DEBOUNCE_MS` | 30 ms | Antirrebote |
| `CODE_LENGTH` | 4 | Dígitos del código |
| `KEY_CLEAR` | `'*'` | Tecla de cancelar |
| `ENTRY_TIMEOUT_MS` | 8000 ms | Inactividad máxima en una captura |
| `CONFIRM_MS` | 2000 ms | Mensaje `_Ok_` |
| `DENIED_MS` | 2000 ms | Mensaje `Fail` |
| `MAX_FAILED_ATTEMPTS` | 3 | Fallos antes del bloqueo |
| `BLOCK_MS` | 10000 ms | Duración del bloqueo |
| `ACK_PULSE_ACCEPTED_MS` | 60 ms | Pulso D1, tecla aceptada |
| `ACK_PULSE_REJECTED_MS` | 300 ms | Pulso D1, tecla rechazada |
| `FEEDBACK_BLINK_MS` | 100 ms | Parpadeo D1 en `Ok`/`Fail` |
| `FEEDBACK_DURATION_MS` | 2000 ms | Duración del parpadeo de D1 |
| `BLOCK_BLINK_MS` | 250 ms | Parpadeo D3 |
| `MESSAGE_REFRESH_MS` | 50 ms | Reconstrucción del mensaje |

---

## 9. Cómo se hizo

### 9.1 Punto de partida

La base fue la cerradura del curso (`04. Libraries/Lock`): una FSM de 12 estados en un solo archivo que leía el teclado, manejaba LEDs y armaba el mensaje del display. Se conservó su estructura de superloop (`Inputs_Update / PSM_Process / Outputs_Update`), `Get_Tick` y SysTick, y la biblioteca del shield.

### 9.2 Proceso

1. **Análisis del original.** Se revisó el código y se encontraron cuatro defectos (ver §10.4) y una arquitectura que impedía atender el teclado durante el bloqueo.
2. **Requisitos.** Se escribieron 15 requisitos funcionales con identificador (RF-01…RF-15), cada uno ligado a una o más pruebas (§4).
3. **Separación en tres FSM.** Se partió la FSM monolítica según responsabilidad: entradas, lógica y salidas. Cada una tiene su tabla de transiciones (§6).
4. **Capa `board`.** Se aisló el acceso a la biblioteca del shield en un único módulo, para que la lógica no dependa del hardware.
5. **Lógica sin hardware primero.** `key_input` y `lock_logic` se escribieron como funciones puras de `(hora, entrada)` con el estado `static`, y se probaron en el PC con tiempo simulado antes de tocar la placa.
6. **Integración y señalización.** Se añadió `signaling` y la capa `app`, y se compiló para la Nucleo.
7. **Verificación progresiva.** Primero se comprobaron la lógica y el antirrebote, luego las tres FSM integradas en el PC. Los casos P1–P10 quedan preparados para la placa (§12.2).
8. **Compilación alternativa.** Se añadió un `Makefile` además del proyecto de STM32CubeIDE, y una configuración de VS Code con Cortex-Debug y OpenOCD.

### 9.3 Toolchain

| | |
|---|---|
| Compilador | `arm-none-eabi-gcc` |
| Flags | `-mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard -std=gnu11 -Os -g3 -Wall -Wextra -ffunction-sections -fdata-sections` |
| Enlazado | `STM32L476RGTX_FLASH.ld`, `--specs=nano.specs`, `-Wl,--gc-sections`, mapa en `build/Lock_Concurrente.map` |
| Definiciones | `STM32L4`, `STM32`, `NUCLEO_L476RG`, `STM32L476RGTx`, `USE_FULL_LL_DRIVER` |
| Depuración | OpenOCD + ST-LINK, `arm-none-eabi-gdb`, extensión Cortex-Debug de VS Code |

### 9.4 Qué se reutilizó y qué se añadió

| Elemento | Origen | Cambio |
|---|---|---|
| Superloop, `Get_Tick`, SysTick | `04. Libraries/Lock` | Se conserva |
| Flujo de la cerradura (fijar → cerrar → abrir, 3 fallos, bloqueo de 10 s, mensajes) | `Lock.c` | Reescrito: de 1 FSM monolítica a 3 módulos |
| `keypad`, `mf_shield`, `systick`, drivers LL | Material compartido | Se corrigió `D4_On`, se ajustó `n/N` de `0x15` a `0x76` y se declaró `volatile` el contador de SysTick |
| Antirrebote | `Keypad_Read` (emitía al **soltar**, sin tiempo de rebote) | FSM con 30 ms que emite al **pulsar** |
| **Nuevo** | — | Capa `board`, cola de eventos, cancelar con `*`, timeout de captura, D1 como señal de teclas ignoradas, cuenta regresiva, reinicio de fallos, pruebas en PC |

### 9.5 Problema de conexión resuelto

Al grabar desde VS Code, OpenOCD detectaba la ST-LINK (`STLINK V2J46M33`, 3,25 V) pero fallaba con `target stm32l4x.cpu examination failed`. Un firmware ya grabado puede dejar el MCU sin atender el depurador. Se resolvió conectando **bajo reset**, con esta línea en `.vscode/launch.json`:

```json
"openOCDPreConfigLaunchCommands": ["reset_config srst_only srst_nogate connect_assert_srst"]
```

---

## 10. Comparación con la cerradura original

### 10.1 Arquitectura

- **Original (`Lock.c`):** un archivo de 242 líneas con una FSM de 12 estados: `LOCK_IDLE, IN_1..IN_4, LOCKED, OP_1..OP_4, LOCK_ERROR, BLOCKED`. `FSM_Lock()` ejecuta su `switch` sólo si `current_tick − last_tick ≥ 100`. Hay ocho estados casi idénticos (uno por dígito), y la misma FSM lee el teclado, enciende LEDs y cambia de estado.
- **Concurrente:** tres FSM independientes (`key_input`, `lock_logic`, `signaling`) con una cola de eventos y una capa `board` (§5).

### 10.2 Antirrebote

Un contacto mecánico rebota unos milisegundos al cerrarse o abrirse, y la lectura oscila entre 1 y 0 antes de estabilizarse.

- **Original:** `Keypad_Read` pasa a `KEY_PRESSED` en cuanto `Keypad_Scan() ≠ 0` y devuelve la tecla cuando `Keypad_Scan() = 0`, es decir, **al soltar**. No filtra de forma explícita; lo poco que filtra es un efecto secundario del muestreo de 100 ms. Un rebote al soltar emite la tecla antes de tiempo, y una pulsación más corta que el periodo de muestreo puede perderse.
- **Concurrente:** FSM de 4 estados con 30 ms de estabilización al pulsar **y** al soltar, muestreando cada 5 ms (§6.1 y §8.4). La tecla cuenta al **pulsar**, una sola vez, aunque se mantenga.

### 10.3 Temporización

Con $T$ la duración nominal y $T_p$ el periodo de evaluación:

- **Original:** $T_p = 100\ \text{ms}$, así que $T \le T_{\text{real}} < T + 100\ \text{ms}$. El bloqueo de 10 s dura entre 10,000 s y 10,100 s, y el parpadeo de D1 y D3 queda fijo en 100 ms.
- **Concurrente:** cada módulo evalúa su condición en cada vuelta del superloop (resolución de 1 ms).

### 10.4 Errores del original corregidos

| # | Error | Detalle |
|---|---|---|
| 1 | Desbordamiento de buffer | `Msg` mide 5 bytes y `strcpy(Msg, "Block")` copia 6 (5 letras + terminador): escribe 1 byte fuera del arreglo |
| 2 | Contador de fallos | `error_count` sólo se reinicia al salir de `BLOCKED`. Abrir con éxito no lo borra, así que dos fallos viejos más uno nuevo bloquean |
| 3 | Antirrebote ausente | Ver §10.2 |
| 4 | Sin cancelación ni timeout | Un error en el primer dígito obliga a completar el código; una captura a medias espera indefinidamente |

### 10.5 Comportamiento durante el bloqueo

| | Original | Concurrente |
|---|---|---|
| Teclado en `BLOCKED` | No se lee: se ignora en silencio | Se atiende |
| Respuesta a una tecla | Ninguna | Pulso de D1 de 300 ms (`KEY_REJECTED`) |
| Efecto en el temporizador | — | Ninguno: `state_since_ms` no se toca |
| Display | `Block` fijo | Cuenta regresiva `b 10 … b 1` |

### 10.6 Tabla resumen

| Aspecto | Original (`Lock`) | `Lock_Concurrente` |
|---|---|---|
| Arquitectura | 1 FSM monolítica, 12 estados | 3 FSM + capa `board` |
| Muestreo del teclado | 100 ms | 5 ms |
| Antirrebote | Ninguno explícito | 30 ms al pulsar y al soltar |
| Evento de tecla | Al soltar | Al pulsar, una sola vez |
| Resolución de temporizadores | $[T,\ T+100\ \text{ms})$ | ≈ 1 ms |
| Desbordamiento de `uint32_t` | Mismo patrón, sin prueba | Probado (T24) |
| Teclado en el bloqueo | Ignorado en silencio | Atendido, con señal en D1 |
| Display en el bloqueo | `Block` fijo | `b 10 … b 1` |
| Cancelar / timeout | No | `*` / 8 s |
| Fallos al abrir con éxito | No se reinicia | Se reinicia |
| Buffer de mensaje | Desborda 1 byte | Correcto |
| Comunicación entre partes | Todo en un `switch` | Cola de 4 eventos |
| Constantes | Números mágicos (`2000`, `10000`, `100`) | `app_config.h` |
| Pruebas | Ninguna | 38 comprobaciones en PC y 10 casos de placa definidos |

### 10.7 ¿Por qué "concurrente"?

No hay hilos ni RTOS. Es **concurrencia cooperativa**: tres máquinas de estados avanzan "a la vez" porque ninguna espera. Cada una revisa en cada vuelta si ya pasó su tiempo (`now − t0`) y, si no, retorna. Así el display se refresca cada milisegundo, el teclado se atiende cada 5 ms y los temporizadores de 2 s y 10 s corren simultáneamente sin bloquearse entre sí.

---

## 11. Compilar, grabar y depurar

**Material:** Nucleo-L476RG, shield del curso, cable USB **con datos** (al conector ST-LINK CN1).

### 11.1 Línea de comandos

Requiere `arm-none-eabi-gcc` y, para grabar, `openocd`.

```
make          # genera build/Lock_Concurrente.elf y .bin y muestra el tamaño
make flash    # graba con OpenOCD + ST-LINK
make test     # lógica e integración en el PC
make clean
```

Ejecutar estos comandos desde `03. Lock_Concurrente`. Conectar el shield con la placa apagada y luego conectar el USB de datos a ST-LINK (CN1). `make flash` graba, verifica y reinicia la placa. Para comprobar el firmware que ya está instalado, usar la verificación de solo lectura indicada abajo.

### PlatformIO en VS Code

Abrir la carpeta que contiene `platformio.ini`. En PlatformIO, seleccionar el entorno `nucleo_l476rg` y ejecutar **Build** y **Upload**. Desde PlatformIO Core CLI:

```sh
pio run -e nucleo_l476rg
pio run -e nucleo_l476rg -t upload
```

Conectar la Nucleo por el USB de ST-LINK (CN1). Confirmar `Verified OK` y observar `OPEN` tras el reinicio. Para compilar desde cero, ejecutar primero `pio run -e nucleo_l476rg -t clean`.

[Drivers de periféricos y cableado de CN10](../Drivers/LIB/README.md).

### 11.2 STM32CubeIDE

`File ▸ Open Projects from File System…` → esta carpeta → `Build` → `Run` o `Debug`. El archivo `Lock_Concurrente.launch` ya configura la sesión con la ST-LINK.

### 11.3 VS Code (Cortex-Debug + OpenOCD)

1. Instalar la extensión **Cortex-Debug**.
2. Abrir la carpeta del proyecto.
3. Pulsar **F5** con la configuración *Debug Nucleo-L476RG (OpenOCD)*. Compila (`make`), graba y se detiene en `main()`.
4. F5 de nuevo para continuar. Para sólo dejar el programa grabado, ⇧F5 tras continuar: queda en la flash y arranca solo con RESET.

Grabar sin depurar:

```
openocd -f interface/stlink.cfg -f target/stm32l4x.cfg -c "program build/Lock_Concurrente.elf verify reset exit"
```

### 11.4 Si no conecta

| Síntoma | Causa y arreglo |
|---|---|
| `Error: open failed` | macOS no ve la ST-LINK: cable sin datos, hub, conector equivocado |
| `target examination failed` | Firmware previo que ocupa el SWD: conectar bajo reset (§9.5) o borrar con `STM32_Programmer_CLI -c port=SWD mode=UR reset=HWrst -e all` |
| `openocd: command not found` | `brew install openocd` |
| Otro programa usa la ST-LINK | Cerrar STM32CubeIDE y STM32CubeProgrammer |

### 11.5 Ver el ensamblador generado

```
arm-none-eabi-objdump -d -S build/Lock_Concurrente.elf > build/Lock_Concurrente.lst
```

`-S` intercala cada línea de C con su ensamblador. También está en VS Code: *Cortex-Debug: Show Disassembly* durante una sesión, y en STM32CubeIDE: *Window ▸ Show View ▸ Disassembly*.

---

## 12. Pruebas

### 12.1 En el PC (`make test`)

Ejecutan los archivos reales `key_input.c` y `lock_logic.c` con tiempo simulado (1 ms por vuelta). Cada caso imprime condición inicial, acción, esperado y obtenido.

**Resultado de lógica y entrada: 26 comprobaciones, 0 fallas.** Cubren T01–T24: arranque, captura, apertura, 3 fallos y bloqueo, teclas durante el bloqueo, teclas inválidas, `*`, timeouts de inactividad, rebotes menores de 30 ms, tecla mantenida 500 ms, rebote al soltar y desbordamiento de `uint32_t`.

**Resultado de integración: 12 comprobaciones, 0 fallas.** `test_app.c` llama a las funciones reales del superloop con reloj, teclado y salidas simulados. `@` representa un dígito apagado en el mensaje enviado al adaptador.

| Casos | Condición inicial | Acción | Esperado | Obtenido en el PC |
|---|---|---|---|---|
| I01 | Inicialización | Ejecutar el primer ciclo | `Open`, D1–D3 apagados | `Open`, D1–D3 apagados |
| I02–I03 | `OPEN` | Teclear `1234` y dejar vencer la confirmación | `_Ok_` seguido de `Lock` con D2 encendido | Se observaron ambos mensajes y D2 quedó encendido |
| I04–I05 | `LOCKED` | Introducir tres códigos erróneos, respetando las pausas de `Fail` | Tercer `Fail` seguido de `b@10`, D2 y D3 encendidos | Se observaron ambos mensajes y los dos LED quedaron activos al comenzar el bloqueo |
| I06–I08 | Bloqueo en curso | Mantener una tecla durante 1100 ms | D1 acusa el rechazo una vez, D3 conmuta y el display sigue actualizándose | D1 se activó y se apagó sin repetir. D3 conmutó, el mensaje pasó a `b@@9` y se llamó al refresco y al latido en las 1100 vueltas |
| I09–I11 | Bloqueo con tecla sostenida | Avanzar hasta 9999 ms y luego a 10000 ms desde el inicio del bloqueo | `b@@1` justo antes del vencimiento, luego `LOCKED`, D3 apagado y ninguna captura nueva | Se observaron `b@@1`, transición a los 10000 ms, D3 apagado y cero dígitos capturados |
| I12 | `LOCKED` tras el vencimiento | Soltar la tecla y teclear `1234` | `Open` y D2 apagado | `Open` y D2 apagado |
| T14–T17 | `OPEN` o captura parcial | Pulsar letras o `#`, o pulsar `*` durante la captura | Las teclas inválidas conservan el estado y el progreso. `*` cancela la captura | Se conservaron `OPEN` y los dos dígitos en los casos de entrada inválida. Las cancelaciones volvieron a `OPEN` o `LOCKED` según el caso |
| T18–T19 | Captura de dos dígitos | Dejar pasar 8 s sin introducir otro dígito válido | Se descarta la captura | Se recuperó `OPEN` al fijar el código y `LOCKED` al intentar abrir |
| T21–T23 | Teclado libre o tecla sostenida | Simular rebotes de pulsación y liberación y mantener una tecla 500 ms | Se ignoran los rebotes y cada pulsación estable se registra una vez | Se mantuvo `OPEN` ante los rebotes de pulsación. La tecla sostenida contó una vez y el rebote al soltar no duplicó la siguiente tecla |

### 12.2 En la placa

Requieren el shield. Preparar la condición inicial de cada caso y anotar la observación real en la columna *Obtenido*. Para preparar `LOCKED`, fijar `1234` desde `Open` y esperar a que termine `_Ok_`. Antes de grabar, desde `03. Lock_Concurrente` se puede comprobar si la imagen compilada ya está en la flash:

```sh
openocd -f interface/stlink.cfg -f target/stm32l4x.cfg \
  -c 'init' -c 'verify_image build/Lock_Concurrente.bin 0x08000000 bin' -c 'shutdown'
```

PlatformIO grabó y verificó el firmware mediante ST-LINK en un segundo intento. La tabla recoge las observaciones de las pruebas funcionales en placa. Los tiempos de la columna *Esperado* son valores nominales del firmware.

| ID | Condición inicial | Acciones | Esperado | Obtenido |
|---|---|---|---|---|
| P1 Arranque | Placa recién grabada o reset | Observar | `Open` en el display; D1–D3 apagados; D4 parpadea a 1 Hz | El display mostró `OPEN`. D1–D3 quedaron apagados y D4 parpadeó. |
| P2 Operación normal | `OPEN` | Teclear `1234` | `_`, `__`, `___`; al cuarto dígito, `_Ok_` 2 s con D1 parpadeando; después `Lock` con D2 fijo | Los tres primeros dígitos aparecieron como guiones. El cuarto mostró `_Ok_` con D1 parpadeando. Luego apareció `Lock` y D2 quedó encendido. |
| P3 Abrir | `LOCKED` | Teclear `1234` | `Open`, D2 apagado | Al introducir `1234` reapareció `OPEN` y se apagó D2. |
| P4 Entrada inválida | `LOCKED` | Pulsar `A`, `#`; luego `1`, `2`, `A`. Al terminar, pulsar `*` | D1 pulso largo (~300 ms) en `A` y `#`; el display conserva dos guiones hasta pulsar `*`, que devuelve a `Lock` | D1 indicó el rechazo de `A` y `#`. En captura, la `A` posterior a `12` dejó dos guiones. Al pulsar `*` volvió `Lock`. |
| P5 Bloqueo | `LOCKED` | Teclear `1111` tres veces, esperando a que termine cada mensaje `Fail` antes del siguiente intento | `Fail` 2 s (×3); luego `b 10 … b 1` bajando cada segundo; D3 parpadea; al llegar a 0, `Lock` | Cada intento erróneo mostró `Fail`. Después del tercero apareció `b 10`, D3 parpadeó y el display descontó hasta volver a `Lock`. |
| P6 Teclas durante el bloqueo | Cuenta regresiva en curso | Pulsar una tecla y mantenerla 1 s. Soltarla, esperar a que se apague D1 y pulsar otra | Cada pulsación separada activa D1 una vez; la cuenta no se detiene ni se reinicia; D3 y el display siguen normales | La tecla mantenida activó D1 una sola vez. La segunda pulsación volvió a activar D1 mientras D3 y la cuenta regresiva seguían su curso. |
| P7 Recuperación | Tras P5 | Teclear el código correcto | `Open` | Tras el bloqueo, el código correcto volvió a abrir la cerradura y apareció `OPEN`. |
| P8 Inactividad | `LOCKED` | Teclear `12` y esperar 8 s | Vuelve a `Lock`; display sin dígitos | Al vencer el plazo de inactividad, desaparecieron los dos guiones y el display volvió a `Lock`. |
| P9 Cancelar | `LOCKED` | Teclear `12*` | `Lock` | Al pulsar `*`, se descartaron los dos dígitos y reapareció `Lock`. |
| P10 Antirrebote | `OPEN` | Pulsar una tecla de forma brusca y mantenerla 2 s | Un solo dígito capturado | La tecla mantenida produjo un solo dígito capturado, indicado con un guion. |

### 12.3 Guion de demostración

Desde `Open`, fijar el código `1234` y esperar `Lock`. Introducir `1111` tres veces. Esperar a que termine cada mensaje `Fail` antes de volver a teclear. Cuando empiece la cuenta regresiva, mantener una tecla durante un segundo. Mostrar que D1 indica el rechazo mientras D3 sigue parpadeando, D4 mantiene el latido y el display sigue descontando. Esperar `Lock` y teclear `1234` para volver a `Open`.

El video muestra la operación física en silencio. La explicación de las tres máquinas de estados está en la sección 6 y en el [informe IEEE](../Informe_Lock_Concurrente.pdf). SysTick sólo incrementa el contador de milisegundos. Las tres FSM avanzan en vueltas sucesivas del superloop.

La compilación y las 38 comprobaciones en el PC verifican el flujo de control, las transiciones y las órdenes de señalización. Las diez pruebas en placa coincidieron con lo esperado. Durante el bloqueo, la entrada generó señalización de rechazo sin interrumpir la cuenta regresiva ni el parpadeo de D3.

---

## 13. Limitaciones

**De funcionamiento**

- El código no persiste (sin flash ni EEPROM) y un reset elude el bloqueo.
- Sólo se atiende una tecla a la vez. `Keypad_Scan` devuelve la primera detectada y no trata pulsaciones simultáneas ni *ghosting*.
- Un código no se puede cambiar sin abrir la cerradura antes.
- No hay salida de potencia para un cerrojo físico.

**De diseño**

- La cola de eventos tiene 4 posiciones. Si `signaling` dejara de vaciarla, los eventos nuevos se perderían sin aviso ni error. En la práctica se vacía en cada vuelta.
- Toda la temporización depende de que el superloop dé vueltas más rápido que el requisito más fino (1 ms del display). Si se añadiera trabajo lento a una vuelta, el refresco del display y el antirrebote se degradarían.
- `msTick` es `volatile` y sólo la ISR lo escribe. El superloop lo lee mediante `Get_Tick()`; la lectura alineada de 32 bits es atómica en Cortex-M4.
- El reloj es de 4 MHz (MSI por defecto). No se configuró uno más rápido porque no hace falta.

**De la biblioteca del shield**

- El display depende de la tabla de 7 segmentos: `k`, `b` y `c` se ven con un trazo aproximado.
- Los LEDs son activos en bajo, y la biblioteca ya lo resuelve.
- D1 combina el pulso de tecla con el parpadeo de confirmación y fallo. Si se superponen, el pulso puede verse como una prolongación del encendido. Dos rechazos separados por menos de 300 ms prolongan el mismo pulso.

**De la verificación**

- Las pruebas en el PC cubren las tres FSM y su coordinación. Las pruebas en placa comprueban el comportamiento observable del teclado, los LED y el display.
- La latencia de 30–40 ms (§8.4) y los 250 Hz (§8.6) son valores calculados a partir del código, no medidos con osciloscopio o analizador lógico.

---

## 14. Estructura de carpetas

```
Application/Include   app.h  app_config.h  board.h  key_input.h  lock_logic.h  signaling.h
Application/Source    app.c  board.c       key_input.c lock_logic.c signaling.c
Core/                 main.c main.h        (superloop)
Drivers/LIB/          keypad, mf_shield, systick   (material compartido)
Drivers/              CMSIS, STM32L4xx_LL_Drivers
Startup/              startup_stm32l476rgtx.s      (vector de interrupciones y reset)
Tests/                test_lock_logic.c, test_app.c (pruebas en PC)
Makefile              compilación por línea de comandos
.cproject, .project   proyecto de STM32CubeIDE
.vscode/              launch.json y tasks.json (Cortex-Debug + OpenOCD)
STM32L476RGTX_*.ld    linker scripts
build/                salida de compilación (.elf, .bin, .map)
README.es.md          informe corto con las pruebas en placa
README.md             portada, demostración y entregables
docs/                 documentación técnica completa
```
