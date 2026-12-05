# Cerradura con bloqueo temporal — firmware bare-metal cooperativo

Placa **Nucleo-L476RG**, keypad externo 4×4 y shield del curso con display de 4 dígitos y LEDs D1–D4. Sin RTOS, sin `HAL_Delay`, sin esperas activas.

## 1. Qué hace el sistema

La cerradura guarda un código de 4 dígitos, se cierra, y solo se abre con ese código. Tras 3 intentos fallidos entra en un **bloqueo temporal de 10 s** durante el cual el display muestra la cuenta regresiva, D3 parpadea y el teclado **sigue siendo atendido** (cada tecla ignorada se señala con D1) sin afectar al temporizador del bloqueo. Es esa coordinación entre las tres máquinas de estados lo que añade respecto al material.

### Entradas, salidas y condiciones

| Recurso | Pines | Uso |
|---|---|---|
| Teclado 4×4 | filas PA12, PA11, PB12, PB11 · columnas PB2, PB1, PB15, PB14 | dígitos `0-9`, `*` = cancelar |
| LED D1 | PA5 | pulso por tecla; parpadeo en "Ok" y "Fail" |
| LED D2 | PA6 | encendido mientras la cerradura está cerrada |
| LED D3 | PA7 | parpadeo durante el bloqueo |
| LED D4 | PB6 | latido del superloop (liveness) |
| Display 7 seg ×4 | LCLK PB5 · SRCLK PA8 · SER PA9 (registros de desplazamiento) | mensajes y cuenta regresiva |
| Reloj | SysTick 1 ms (HCLK = 4 MHz, MSI por defecto) | base de tiempo (`Get_Tick`) |

Condiciones: el código vive en RAM (se pierde al reiniciar; tras un reinicio la cerradura vuelve a `OPEN`). Solo se atiende una tecla a la vez.

## 2. Requisitos funcionales

| ID | Requisito | Prueba |
|---|---|---|
| RF-01 | Al arrancar, estado `OPEN`, display `Open`, D1–D3 apagados y D4 parpadeando. | T01, placa P1 |
| RF-02 | En `OPEN`, 4 dígitos fijan el código; el display muestra un `_` por dígito capturado. | T02, T02b, T03 |
| RF-03 | Al fijar el código se muestra `_Ok_` 2 s con D1 parpadeando y luego pasa a `LOCKED` (`Lock`, D2 encendido). | T03, T04 |
| RF-04 | En `LOCKED`, el código correcto pasa a `OPEN` y apaga D2. | T05 |
| RF-05 | Mostrar `Fail` durante 2 s con D1 parpadeando tras un código incorrecto. Después de los dos primeros fallos, volver a `LOCKED`. | T06, T07 |
| RF-06 | Tras el tercer fallo y su aviso `Fail`, activar 10 s de bloqueo, con D3 parpadeando y la cuenta regresiva visible. | T08, T11 |
| RF-07 | En confirmación, denegación o bloqueo, rechazar las teclas y activar D1 durante 300 ms desde el último rechazo, sin reiniciar el plazo del estado. | T12, T12b, T13, I06–I10, P6 |
| RF-08 | Al vencer el bloqueo se vuelve a `LOCKED` con el contador de fallos en 0. | T09, T10 |
| RF-09 | `*` cancela la captura en curso y vuelve al estado estable (`OPEN` o `LOCKED`). | T16, T17 |
| RF-10 | Descartar la captura después de 8 s sin introducir otro dígito válido. | T18, T19 |
| RF-11 | Teclas no válidas (letras, `#`) se rechazan sin contar como dígito. | T14, T15 |
| RF-12 | Antirrebote de 30 ms; una pulsación genera un solo evento aunque se mantenga, y no se espera a que se suelte. | T21, T22, T23 |
| RF-13 | Abrir con éxito reinicia el contador de fallos. | T20 |
| RF-14 | Ninguna función del superloop espera: todo se resuelve con comparaciones de `now - t0`, correctas al desbordar `uint32_t`. | T24, inspección §6 |
| RF-15 | El display se refresca continuamente (hasta un dígito por llamada, base de 1 ms) incluso durante bloqueo y entradas. | I08, P5, P6 |

## 3. Arquitectura

```
main.c ── superloop ──► Inputs_Update ─► PSM_Process ─► Outputs_Update
                            │               │               │
                        key_input        lock_logic      signaling
                        (FSM 1)          (FSM 2)         (FSM 3)
                            │   evento      │ estado +      │
                            └── de tecla ──►│ eventos ─────►│
                            ▲                               ▼
                         board.c  ◄──────────────────── board.c
                       (teclado)                  (LEDs, display, latido)
                            ▲
                    Drivers/LIB (keypad, mf_shield, systick) + LL
```

| Módulo | Responsabilidad | Interfaz pública | Hardware |
|---|---|---|---|
| `key_input` (FSM 1) | antirrebote y un evento por pulsación | `Key_Input_Update(now, raw)`, `Key_Input_Get(&key)` | no |
| `lock_logic` (FSM 2) | reglas de la cerradura y todos sus temporizadores | `Lock_Logic_Update(now, has_key, key)`, `Get_State`, `Get_Digits`, `Get_Block_Seconds`, `Take_Event` | no |
| `signaling` (FSM 3) | LEDs y mensaje del display según estado y eventos | `Signaling_Init/Update(now)` | vía `board` |
| `board` | único acceso a la biblioteca del shield | `Board_Millis`, `Board_Key_Scan`, `Board_Led_Write`, `Board_Display_Refresh`, `Board_Heartbeat_Update` | sí |
| `app` | une las FSM y define el orden de llamada | `App_Init`, `Inputs_Update`, `PSM_Process`, `Outputs_Update` | no |
| `app_config.h` | constantes simbólicas (tiempos, longitudes, teclas) | — | — |

Intercambio de datos sin variables globales compartidas: el estado de cada módulo es `static` y se consulta con funciones. La única "memoria" entre FSM es el evento de tecla (1 posición, en `key_input`) y una cola de 4 eventos en `lock_logic` que `signaling` vacía en cada vuelta. No se usan interrupciones propias: solo `SysTick_Handler` de la biblioteca, que incrementa `msTick`. El contador es `volatile`, tiene un solo escritor y su lectura alineada de 32 bits es atómica en Cortex-M4.

## 4. Máquinas de estados

### FSM 1 — `key_input`

| Estado | Evento / condición | Acción | Siguiente |
|---|---|---|---|
| `IDLE` | lectura ≠ 0 | guarda candidata, marca tiempo | `DEBOUNCE_PRESS` |
| `DEBOUNCE_PRESS` | lectura ≠ candidata | descarta (rebote) | `IDLE` |
| `DEBOUNCE_PRESS` | misma tecla ≥ 30 ms | **emite evento de tecla** | `HELD` |
| `HELD` | lectura ≠ tecla | marca tiempo | `DEBOUNCE_RELEASE` |
| `DEBOUNCE_RELEASE` | lectura = tecla | descarta (rebote al soltar) | `HELD` |
| `DEBOUNCE_RELEASE` | ≥ 30 ms sin la tecla | — | `IDLE` |

Muestrea cada 5 ms. En ningún estado espera: si la condición no se cumple, retorna.

### FSM 2 — `lock_logic`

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
| `CONFIRM`, `DENIED`, `BLOCKED` | cualquier tecla | ignorada, **el temporizador no se reinicia** | `KEY_REJECTED` |

### FSM 3 — `signaling`

| Estado | Evento / condición | Acción | Siguiente |
|---|---|---|---|
| `STATIC` | `CODE_SET` o `DENIED` | D1 empieza a parpadear (100 ms) | `FEEDBACK` |
| `STATIC` | `BLOCK_STARTED` | D3 empieza a parpadear (250 ms) | `BLOCKED` |
| `FEEDBACK` | 2 s | D1 deja de parpadear | `STATIC` (o `BLOCKED` si el bloqueo ya empezó) |
| `FEEDBACK` | `BLOCK_STARTED` | pasa a parpadear D3 | `BLOCKED` |
| `BLOCKED` | `BLOCK_ENDED` | D3 apagado | `STATIC` |
| cualquiera | `KEY_ACCEPTED` / `KEY_REJECTED` | pulso de D1 de 60 ms / 300 ms (temporizador independiente) | sin cambio |

D2 y el mensaje del display se derivan en cada llamada del estado de `lock_logic`; el mensaje se reconstruye cada 50 ms.

## 5. Qué se reutilizó y qué se agregó

| Elemento | Origen | Cambio |
|---|---|---|
| Estructura superloop `Inputs_Update / PSM_Process / Outputs_Update`, `Get_Tick`, SysTick | `04. Libraries/Lock` | se conserva |
| Flujo de la cerradura (fijar código → cerrar → abrir, 3 fallos, bloqueo 10 s, mensajes `Open/Lock/Fail/_Ok_`) | `Lock.c` | reescrito: de una FSM monolítica de 12 estados con teclado, display y LEDs mezclados, a 3 módulos |
| `keypad`, `mf_shield`, `systick`, drivers LL | material compartido | se corrigió `D4_On`, se ajustaron los glifos `n/N` y se declaró `volatile` el contador de SysTick |
| Antirrebote | `Keypad_Read` (emitía al **soltar**, sin tiempo de rebote) | FSM con 30 ms de antirrebote que emite al **pulsar** |
| **Nuevo** | — | separación `board`/lógica/señalización; cola de eventos; cancelar con `*`; timeout de captura; D1 como realimentación de teclas ignoradas durante el bloqueo; cuenta regresiva en el display; reinicio de fallos al abrir; pruebas en PC |

Errores del original corregidos: `"Block"` (6 bytes) en un buffer de 5 (desbordamiento); el contador de fallos nunca se reiniciaba al abrir con éxito; las teclas se contaban al soltar sin antirrebote.

## 6. Revisión de funciones de biblioteca (bloqueos)

| Función | Trabajo por llamada | ¿Bloquea? |
|---|---|---|
| `Keypad_Scan` | 4 columnas × 4 lecturas de GPIO | no |
| `FSM_Write_D4` | 1 dígito cada ≥ 1 ms: 16 pulsos de reloj y 1 latch | no |
| `FSM_D4_Blink` | compara tiempo, a lo sumo conmuta un pin | no |
| `D1..D3_On/Off/Toggle` | una escritura de GPIO | no |
| `LL_Init1msTick` | solo en `main` antes del superloop | no aplica |

No se usa `HAL_Delay`, `LL_mDelay` ni bucles `while` de espera. Comprobación: `grep -rnE "Delay|HAL_" Application Core` no devuelve nada, y los únicos `while` son el superloop de `main.c` y el vaciado de la cola de eventos en `signaling.c`, acotado a 4 iteraciones.

## 7. Pruebas

### 7.1 Pruebas ejecutadas en el PC (`make test`)

Ejecutan `key_input.c` y `lock_logic.c` reales con tiempo simulado (1 ms por vuelta). Resultado: **26 comprobaciones, 0 fallas** (casos T01–T24, ver la tabla de trazabilidad del §2). Incluye rebotes de 3 ms, tecla mantenida 500 ms, teclas durante el bloqueo y desbordamiento de `uint32_t`.

También se ejecutaron **12 comprobaciones de integración** con las tres FSM y un adaptador de placa simulado. El informe completo incluye resultados y guion de demostración en la [sección de pruebas de la documentación técnica](docs/Documentacion_tecnica.md#12-pruebas).

### 7.2 Pruebas en la placa

PlatformIO grabó y verificó el firmware mediante ST-LINK. La columna *Obtenido* recoge las observaciones de las pruebas funcionales en placa. Los tiempos de la columna *Esperado* son valores nominales del firmware.

| ID | Condición inicial | Acciones | Esperado | Obtenido |
|---|---|---|---|---|
| P1 Arranque | placa recién grabada o reset | observar | `Open` en el display; D1–D3 apagados; D4 parpadea a 1 Hz | El display mostró `OPEN`. D1–D3 quedaron apagados y D4 parpadeó. |
| P2 Operación normal | `OPEN` | teclear `1234` | `_`, `__`, `___`; al cuarto dígito, `_Ok_` 2 s con D1 parpadeando; después `Lock` y D2 fijo | Los tres primeros dígitos aparecieron como guiones. El cuarto mostró `_Ok_` con D1 parpadeando. Luego apareció `Lock` y D2 quedó encendido. |
| P3 Abrir | `LOCKED` | teclear `1234` | `Open`, D2 apagado | Al introducir `1234` reapareció `OPEN` y se apagó D2. |
| P4 Entrada inválida | `LOCKED` | pulsar `A`, `#`; luego `1`, `2`, `A`. Al terminar, pulsar `*` | D1 pulso largo (~300 ms) en `A` y `#`; el display conserva dos guiones hasta pulsar `*`, que devuelve a `Lock` | D1 indicó el rechazo de `A` y `#`. En captura, la `A` posterior a `12` dejó dos guiones. Al pulsar `*` volvió `Lock`. |
| P5 Vencimiento de temporización | `LOCKED` | teclear `1111` tres veces, esperando a que termine cada mensaje `Fail` antes del siguiente intento | `Fail` 2 s (×3); luego `b 10` … `b  1` bajando cada segundo; D3 parpadea; al llegar a 0, `Lock` | Cada intento erróneo mostró `Fail`. Después del tercero apareció `b 10`, D3 parpadeó y el display descontó hasta volver a `Lock`. |
| P6 **Entrada con temporización activa** | durante el bloqueo (cuenta regresiva en curso) | pulsar una tecla y mantenerla 1 s. Soltarla, esperar a que se apague D1 y pulsar otra | cada pulsación separada activa D1 una vez; la cuenta regresiva no se detiene ni se reinicia; D3 y el display siguen su ritmo normal | La tecla mantenida activó D1 una sola vez. La segunda pulsación volvió a activar D1 mientras D3 y la cuenta regresiva seguían su curso. |
| P7 Recuperación | tras P5 | teclear el código correcto | `Open` | Tras el bloqueo, el código correcto volvió a abrir la cerradura y apareció `OPEN`. |
| P8 Inactividad | `LOCKED` | teclear `12` y esperar 8 s | vuelve a `Lock`; display sin dígitos | Al vencer el plazo de inactividad, desaparecieron los dos guiones y el display volvió a `Lock`. |
| P9 Cancelar | `LOCKED` | teclear `12*` | `Lock` | Al pulsar `*`, se descartaron los dos dígitos y reapareció `Lock`. |
| P10 Antirrebote | `OPEN` | pulsar una tecla de forma brusca y mantenerla 2 s | un solo dígito capturado | La tecla mantenida produjo un solo dígito capturado, indicado con un guion. |

## 8. Limitaciones

- En el PC se verificaron las tres FSM y su coordinación con un adaptador simulado. Las diez pruebas funcionales en placa coincidieron con los resultados esperados.
- El código no persiste (sin flash/EEPROM) y un reset elude el bloqueo.
- `Keypad_Scan` devuelve solo la primera tecla detectada; pulsaciones simultáneas o *ghosting* no se tratan.
- El mensaje del display depende de la tabla de 7 segmentos de la biblioteca; `k`, `b`, `c` se ven con un trazo aproximado.
- Cola de eventos de 4 posiciones: si `signaling` dejara de vaciarla, se pierden eventos nuevos (no hay bloqueo ni error).
- Reloj a 4 MHz (MSI por defecto): no se configuró un reloj más rápido porque no hace falta.

## 9. Compilar y ejecutar

**Material:** Nucleo-L476RG, shield del curso, cable USB (ST-LINK).

**STM32CubeIDE:** `File ▸ Import ▸ Existing Projects into Workspace` → esta carpeta → `Build` → `Run`/`Debug`.

**Línea de comandos** (necesita `arm-none-eabi-gcc` y, para grabar, `openocd`):

```
make          # build/Lock_Concurrente.elf y .bin
make flash    # graba con openocd + ST-LINK
make test     # lógica e integración en el PC
```

### PlatformIO en VS Code

Abrir la carpeta que contiene `platformio.ini`. En PlatformIO, seleccionar el entorno `nucleo_l476rg` y ejecutar **Build** y **Upload**. Desde PlatformIO Core CLI:

```sh
pio run -e nucleo_l476rg
pio run -e nucleo_l476rg -t upload
```

Conectar la Nucleo por el USB de ST-LINK (CN1). Confirmar `Verified OK` y observar `OPEN` tras el reinicio. Para compilar desde cero, ejecutar primero `pio run -e nucleo_l476rg -t clean`.

[Drivers de periféricos y cableado de CN10](Drivers/LIB/README.md).

## 10. Estructura

```
Application/Include  app.h  app_config.h  board.h  key_input.h  lock_logic.h  signaling.h
Application/Source   app.c  board.c       key_input.c lock_logic.c signaling.c
Core/                main.c main.h (superloop)
Drivers/LIB/         keypad, mf_shield, systick (material compartido)
Tests/               test_lock_logic.c
Makefile             build por línea de comandos
```
