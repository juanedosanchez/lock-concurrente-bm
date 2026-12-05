# Drivers de los periféricos

La aplicación utiliza estos drivers en C a través de `Application/Source/board.c`. Cada implementación de `Source/` tiene su cabecera en `Include/`. Las dependencias CMSIS y STM32 LL, con sus licencias, se incluyen en `Drivers/`.

| Driver | Periférico | Funciones usadas |
|---|---|---|
| `keypad.c` | Teclado matricial pasivo 4×4 | `Keypad_Init()` configura entradas con pull-up y salidas de columna. `Keypad_Scan()` activa una columna a la vez y devuelve la primera tecla detectada o 0. El antirrebote se aplica en `key_input.c`. |
| `mf_shield.c` | LEDs y display de 7 segmentos del shield | `Dx_Init()`, `D1_On/Off()`, `D2_On/Off()` y `D3_On/Off()` controlan LEDs activos en bajo. `Display_Init()` prepara el GPIO y `FSM_Write_D4()` multiplexa un dígito por actualización habilitada por el reloj. `FSM_D4_Blink()` controla el LED D4. |
| `systick.c` | Temporizador SysTick | `SysTick_Handler()` incrementa un contador `volatile` de 32 bits. `Get_Tick()` entrega los milisegundos al superloop. |

## Cableado

Conecta el shield a la Nucleo-L476RG con la placa apagada. Conecta las ocho líneas del teclado al conector **ST Morpho CN10**. El keypad pasivo solo usa las cuatro filas y las cuatro columnas.

| Línea del keypad | GPIO | Pin CN10 |
|---|---|---:|
| Fila 1 · 1 2 3 A | PA12 | 12 |
| Fila 2 · 4 5 6 B | PA11 | 14 |
| Fila 3 · 7 8 9 C | PB12 | 16 |
| Fila 4 · * 0 # D | PB11 | 18 |
| Columna 1 · 1 4 7 * | PB2 | 22 |
| Columna 2 · 2 5 8 0 | PB1 | 24 |
| Columna 3 · 3 6 9 # | PB15 | 26 |
| Columna 4 · A B C D | PB14 | 28 |

El display del shield utiliza registros de desplazamiento con LCLK en PB5, SRCLK en PA8 y SER en PA9. Los LEDs D1, D2, D3 y D4 corresponden a PA5, PA6, PA7 y PB6, respectivamente. SysTick usa el reloj interno configurado para una base de 1 ms.

Los drivers provienen de la cerradura del curso. Se corrigió el pin de `D4_On()`, se ajustaron los glifos `n/N` y se declaró `volatile` el contador compartido con la interrupción.

[Pinout oficial de la Nucleo-L476RG](https://www.st.com/resource/en/user_manual/dm00105823.pdf#page=62)
