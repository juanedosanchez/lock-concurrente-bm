# Compilacion por linea de comandos (alternativa a STM32CubeIDE).
#   make          genera build/Lock_Concurrente.elf, .bin y muestra el tamano
#   make flash    graba con OpenOCD y ST-LINK
#   make test     ejecuta pruebas de logica y de integracion en el PC
#   make clean
TARGET  := Lock_Concurrente
BUILD   := build
CC      := arm-none-eabi-gcc
CFLAGS  := -mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard -std=gnu11 -Os -g3 \
           -Wall -Wextra -ffunction-sections -fdata-sections \
           -DSTM32L4 -DSTM32 -DNUCLEO_L476RG -DSTM32L476RGTx -DUSE_FULL_LL_DRIVER
INCS    := -IApplication/Include -ICore/Include -IDrivers/LIB/Include \
           -IDrivers/CMSIS/Include -IDrivers/CMSIS/Device/ST/STM32L4xx/Include \
           -IDrivers/STM32L4xx_LL_Drivers/Inc
LDFLAGS := -mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard -TSTM32L476RGTX_FLASH.ld \
           --specs=nano.specs -Wl,-Map=$(BUILD)/$(TARGET).map -Wl,--gc-sections
SRCS    := $(wildcard Application/Source/*.c) $(wildcard Core/Source/*.c) \
           $(wildcard Drivers/LIB/Source/*.c) $(wildcard Drivers/STM32L4xx_LL_Drivers/Src/*.c) \
           Startup/startup_stm32l476rgtx.s
OBJS    := $(addprefix $(BUILD)/,$(addsuffix .o,$(basename $(SRCS))))

all: $(BUILD)/$(TARGET).elf $(BUILD)/$(TARGET).bin
	arm-none-eabi-size $(BUILD)/$(TARGET).elf

$(BUILD)/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $(INCS) -c $< -o $@

$(BUILD)/%.o: %.s
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -x assembler-with-cpp -c $< -o $@

$(BUILD)/$(TARGET).elf: $(OBJS)
	$(CC) $(OBJS) $(LDFLAGS) -o $@

$(BUILD)/$(TARGET).bin: $(BUILD)/$(TARGET).elf
	arm-none-eabi-objcopy -O binary $< $@

flash: $(BUILD)/$(TARGET).elf
	openocd -f interface/stlink.cfg -f target/stm32l4x.cfg -c "program $< verify reset exit"

test:
	@mkdir -p $(BUILD)
	cc -std=c11 -Wall -Wextra -IApplication/Include -ITests Tests/test_lock_logic.c \
	   Application/Source/lock_logic.c Application/Source/key_input.c -o $(BUILD)/test_lock_logic
	$(BUILD)/test_lock_logic
	cc -std=c11 -Wall -Wextra -IApplication/Include Tests/test_app.c \
	   Application/Source/app.c Application/Source/key_input.c \
	   Application/Source/lock_logic.c Application/Source/signaling.c -o $(BUILD)/test_app
	$(BUILD)/test_app

clean:
	rm -rf $(BUILD)

.PHONY: all flash test clean
