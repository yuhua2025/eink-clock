# 自动生成：HMCLOCK DA14585 GCC 工程（由 Keil uvprojx 转换）
CROSS ?= arm-none-eabi-
CC      := $(CROSS)gcc
AS      := $(CROSS)gcc
LD      := $(CROSS)gcc
OBJCOPY := $(CROSS)objcopy
SIZE    := $(CROSS)size

TARGET := hmcclock
BUILD_DIR := build

# Cortex-M0 / armv6-m
CPUFLAGS := -mcpu=cortex-m0 -mthumb -march=armv6-m -mfloat-abi=soft

# 强制包含配置头（等价于 Keil MiscControls）
FORCE_INC := -include da1458x_config_basic.h -include da1458x_config_advanced.h -include user_config.h

# include 路径
INCS := -Isdk/app_modules/api -Isdk/ble_stack/controller/em -Isdk/ble_stack/controller/llc -Isdk/ble_stack/controller/lld -Isdk/ble_stack/controller/llm -Isdk/ble_stack/ea/api -Isdk/ble_stack/em/api -Isdk/ble_stack/hci/api
INCS += -Isdk/ble_stack/hci/src -Isdk/ble_stack/host/att -Isdk/ble_stack/host/att/attc -Isdk/ble_stack/host/att/attm -Isdk/ble_stack/host/att/atts -Isdk/ble_stack/host/gap -Isdk/ble_stack/host/gap/gapc -Isdk/ble_stack/host/gap/gapm
INCS += -Isdk/ble_stack/host/gatt -Isdk/ble_stack/host/gatt/gattc -Isdk/ble_stack/host/gatt/gattm -Isdk/ble_stack/host/l2c/l2cc -Isdk/ble_stack/host/l2c/l2cm -Isdk/ble_stack/host/smp -Isdk/ble_stack/host/smp/smpc -Isdk/ble_stack/host/smp/smpm
INCS += -Isdk/ble_stack/profiles -Isdk/ble_stack/profiles/anc -Isdk/ble_stack/profiles/anc/ancc/api -Isdk/ble_stack/profiles/anp -Isdk/ble_stack/profiles/anp/anpc/api -Isdk/ble_stack/profiles/anp/anps/api -Isdk/ble_stack/profiles/bas/basc/api -Isdk/ble_stack/profiles/bas/bass/api
INCS += -Isdk/ble_stack/profiles/bcs -Isdk/ble_stack/profiles/bcs/bcsc/api -Isdk/ble_stack/profiles/bcs/bcss/api -Isdk/ble_stack/profiles/blp -Isdk/ble_stack/profiles/blp/blpc/api -Isdk/ble_stack/profiles/blp/blps/api -Isdk/ble_stack/profiles/bms -Isdk/ble_stack/profiles/bms/bmsc/api
INCS += -Isdk/ble_stack/profiles/bms/bmss/api -Isdk/ble_stack/profiles/cpp -Isdk/ble_stack/profiles/cpp/cppc/api -Isdk/ble_stack/profiles/cpp/cpps/api -Isdk/ble_stack/profiles/cscp -Isdk/ble_stack/profiles/cscp/cscpc/api -Isdk/ble_stack/profiles/cscp/cscps/api -Isdk/ble_stack/profiles/cts
INCS += -Isdk/ble_stack/profiles/cts/ctsc/api -Isdk/ble_stack/profiles/cts/ctss/api -Isdk/ble_stack/profiles/custom -Isdk/ble_stack/profiles/custom/custs/api -Isdk/ble_stack/profiles/dis/disc/api -Isdk/ble_stack/profiles/dis/diss/api -Isdk/ble_stack/profiles/find -Isdk/ble_stack/profiles/find/findl/api
INCS += -Isdk/ble_stack/profiles/find/findt/api -Isdk/ble_stack/profiles/gatt/gatt_client/api -Isdk/ble_stack/profiles/glp -Isdk/ble_stack/profiles/glp/glpc/api -Isdk/ble_stack/profiles/glp/glps/api -Isdk/ble_stack/profiles/hogp -Isdk/ble_stack/profiles/hogp/hogpbh/api -Isdk/ble_stack/profiles/hogp/hogpd/api
INCS += -Isdk/ble_stack/profiles/hogp/hogprh/api -Isdk/ble_stack/profiles/hrp -Isdk/ble_stack/profiles/hrp/hrpc/api -Isdk/ble_stack/profiles/hrp/hrps/api -Isdk/ble_stack/profiles/htp -Isdk/ble_stack/profiles/htp/htpc/api -Isdk/ble_stack/profiles/htp/htpt/api -Isdk/ble_stack/profiles/lan
INCS += -Isdk/ble_stack/profiles/lan/lanc/api -Isdk/ble_stack/profiles/lan/lans/api -Isdk/ble_stack/profiles/pasp -Isdk/ble_stack/profiles/pasp/paspc/api -Isdk/ble_stack/profiles/pasp/pasps/api -Isdk/ble_stack/profiles/prox/proxm/api -Isdk/ble_stack/profiles/prox/proxr/api -Isdk/ble_stack/profiles/rscp
INCS += -Isdk/ble_stack/profiles/rscp/rscpc/api -Isdk/ble_stack/profiles/rscp/rscps/api -Isdk/ble_stack/profiles/scpp -Isdk/ble_stack/profiles/scpp/scppc/api -Isdk/ble_stack/profiles/scpp/scpps/api -Isdk/ble_stack/profiles/suota/suotar/api -Isdk/ble_stack/profiles/tip -Isdk/ble_stack/profiles/tip/tipc/api
INCS += -Isdk/ble_stack/profiles/tip/tips/api -Isdk/ble_stack/profiles/uds -Isdk/ble_stack/profiles/uds/udsc/api -Isdk/ble_stack/profiles/uds/udss/api -Isdk/ble_stack/profiles/wss -Isdk/ble_stack/profiles/wss/wssc/api -Isdk/ble_stack/profiles/wss/wsss/api -Isdk/ble_stack/rwble
INCS += -Isdk/ble_stack/rwble_hl -Isdk/common_project_files -Isdk/platform/arch -Isdk/platform/arch/boot -Isdk/platform/arch/boot/ARM -Isdk/platform/arch/boot/GCC -Isdk/platform/arch/compiler -Isdk/platform/arch/compiler/ARM
INCS += -Isdk/platform/arch/compiler/GCC -Isdk/platform/arch/ll -Isdk/platform/arch/main -Isdk/platform/core_modules/arch_console -Isdk/platform/core_modules/common/api -Isdk/platform/core_modules/crypto -Isdk/platform/core_modules/dbg/api -Isdk/platform/core_modules/gtl/api
INCS += -Isdk/platform/core_modules/gtl/src -Isdk/platform/core_modules/h4tl/api -Isdk/platform/core_modules/ke/api -Isdk/platform/core_modules/ke/src -Isdk/platform/core_modules/nvds/api -Isdk/platform/core_modules/rf/api -Isdk/platform/core_modules/rwip/api -Isdk/platform/driver/adc
INCS += -Isdk/platform/driver/battery -Isdk/platform/driver/ble -Isdk/platform/driver/dma -Isdk/platform/driver/gpio -Isdk/platform/driver/hw_otpc -Isdk/platform/driver/i2c -Isdk/platform/driver/i2c_eeprom -Isdk/platform/driver/pdm
INCS += -Isdk/platform/driver/reg -Isdk/platform/driver/rtc -Isdk/platform/driver/spi -Isdk/platform/driver/spi_flash -Isdk/platform/driver/spi_hci -Isdk/platform/driver/syscntl -Isdk/platform/driver/systick -Isdk/platform/driver/timer
INCS += -Isdk/platform/driver/trng -Isdk/platform/driver/uart -Isdk/platform/driver/wkupct_quadec -Isdk/platform/include -Isdk/platform/include/CMSIS/5.9.0/CMSIS/Core/Include -Isdk/platform/system_library/include -Isdk/platform/utilities/otp_cs -Isdk/platform/utilities/otp_hdr
INCS += -Isrc -Isrc/config -Isrc/custom_profile -Isrc/epd -Ithird_party/hash -Ithird_party/rand

DEFS := -D__DA14585__ -DDA14585 -DKE_MSG_SEND=ke_msg_send

CFLAGS := $(CPUFLAGS) $(DEFS) $(FORCE_INC) $(INCS) \
          -Os -ffunction-sections -fdata-sections -fno-builtin \
          -std=gnu11 -Wall -Wno-unused-parameter -g -MMD -MP
AFLAGS := $(CPUFLAGS) $(DEFS) $(INCS) -x assembler-with-cpp

# 链接脚本需先用 C 预处理
LDS_CPP := $(CC) -E -P -x c $(DEFS) $(INCS)
LDS_SRC := sdk/common_project_files/ldscripts/ldscript_DA14585_586.lds.S
LDS     := $(BUILD_DIR)/ldscript.lds

# DA14585 system_library 用 IAR 预编译库（ELF/ar，GCC 可链接）
SYSLIB := sdk/platform/system_library/output/IAR/da14585_586.a

LDFLAGS := $(CPUFLAGS) -T $(LDS) --specs=nano.specs --specs=nosys.specs \
           -L$(BUILD_DIR) -Wl,-Map=$(BUILD_DIR)/$(TARGET).map,--cref -Wl,--gc-sections

SRCS := sdk/platform/arch/boot/system_DA14585_586.c \
        sdk/platform/arch/main/hardfault_handler.c \
        sdk/platform/arch/main/nmi_handler.c \
        sdk/platform/core_modules/arch_console/arch_console.c \
        sdk/platform/core_modules/nvds/src/nvds.c \
        sdk/platform/arch/main/arch_main.c \
        sdk/platform/arch/main/jump_table.c \
        sdk/platform/arch/main/arch_sleep.c \
        sdk/platform/arch/main/arch_system.c \
        sdk/platform/arch/main/arch_hibernation.c \
        sdk/platform/arch/main/arch_rom.c \
        third_party/rand/chacha20.c \
        third_party/hash/hash.c \
        sdk/platform/utilities/otp_cs/otp_cs.c \
        sdk/platform/utilities/otp_hdr/otp_hdr.c \
        sdk/platform/driver/syscntl/syscntl.c \
        sdk/platform/driver/gpio/gpio.c \
        sdk/platform/driver/wkupct_quadec/wkupct_quadec.c \
        sdk/platform/driver/battery/battery.c \
        sdk/platform/driver/adc/adc_58x.c \
        sdk/platform/driver/spi/spi_58x.c \
        sdk/platform/driver/spi_flash/spi_flash.c \
        sdk/platform/driver/i2c/i2c.c \
        sdk/platform/driver/i2c_eeprom/i2c_eeprom.c \
        sdk/platform/driver/hw_otpc/hw_otpc_58x.c \
        sdk/platform/driver/uart/uart.c \
        sdk/platform/driver/trng/trng.c \
        sdk/platform/driver/dma/dma.c \
        sdk/ble_stack/rwble/rwble.c \
        sdk/platform/core_modules/rwip/src/rwip.c \
        sdk/platform/core_modules/rf/src/rf_585.c \
        sdk/platform/core_modules/rf/src/ble_arp.c \
        sdk/ble_stack/host/att/attm/attm_db_128.c \
        sdk/ble_stack/profiles/prf_utils.c \
        sdk/ble_stack/profiles/custom/custom_common.c \
        sdk/ble_stack/profiles/dis/diss/src/diss.c \
        sdk/ble_stack/profiles/dis/diss/src/diss_task.c \
        sdk/ble_stack/profiles/custom/custs/src/custs1.c \
        sdk/ble_stack/profiles/custom/custs/src/custs1_task.c \
        sdk/ble_stack/profiles/prf.c \
        sdk/app_modules/src/app_default_hnd/app_default_handlers.c \
        sdk/app_modules/src/app_common/app.c \
        sdk/app_modules/src/app_common/app_task.c \
        sdk/app_modules/src/app_sec/app_security.c \
        sdk/app_modules/src/app_sec/app_security_task.c \
        sdk/app_modules/src/app_bass/app_bass.c \
        sdk/app_modules/src/app_bass/app_bass_task.c \
        sdk/app_modules/src/app_findme/app_findme.c \
        sdk/app_modules/src/app_findme/app_findme_task.c \
        sdk/app_modules/src/app_proxr/app_proxr.c \
        sdk/app_modules/src/app_proxr/app_proxr_task.c \
        sdk/app_modules/src/app_diss/app_diss.c \
        sdk/app_modules/src/app_diss/app_diss_task.c \
        sdk/app_modules/src/app_suotar/app_suotar.c \
        sdk/app_modules/src/app_suotar/app_suotar_task.c \
        sdk/app_modules/src/app_entry/app_entry_point.c \
        sdk/app_modules/src/app_common/app_msg_utils.c \
        sdk/app_modules/src/app_easy/app_easy_msg_utils.c \
        sdk/app_modules/src/app_easy/app_easy_security.c \
        sdk/app_modules/src/app_easy/app_easy_timer.c \
        sdk/app_modules/src/app_custs/app_customs.c \
        sdk/app_modules/src/app_custs/app_customs_task.c \
        sdk/app_modules/src/app_custs/app_customs_common.c \
        sdk/app_modules/src/app_bond_db/app_bond_db.c \
        sdk/app_modules/src/app_common/app_utils.c \
        sdk/app_modules/src/app_easy/app_easy_whitelist.c \
        src/custom_profile/user_custs_config.c \
        src/custom_profile/user_custs1_def.c \
        src/platform/user_periph_setup.c \
        src/user_custs1_impl.c \
        src/user_peripheral.c \
        src/epd/epd.c \
        src/epd/epd_gui.c \
        src/epd/epd_hw.c \
        src/epd/spi_flash.c
ASMS := sdk/platform/arch/boot/GCC/startup_DA14585_586.S \
        sdk/platform/arch/boot/GCC/ivtable_DA14585_586.S
OBJS := $(addprefix $(BUILD_DIR)/,$(SRCS:.c=.o) $(ASMS:.S=.o))
DEPS := $(OBJS:.o=.d)

.PHONY: all clean
all: $(BUILD_DIR)/$(TARGET).bin

$(LDS): $(LDS_SRC)
	@mkdir -p $(dir $@)
	$(LDS_CPP) $< -o $@
	@cp sdk/common_project_files/misc/da14585_symbols.lds $(BUILD_DIR)/
	@python3 finalize_lds.py $@ region_table.inc

$(BUILD_DIR)/%.o: %.c $(LDS)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/%.o: %.S $(LDS)
	@mkdir -p $(dir $@)
	$(AS) $(AFLAGS) -c $< -o $@

$(BUILD_DIR)/$(TARGET).elf: $(OBJS) $(LDS) $(SYSLIB)
	$(LD) $(OBJS) $(SYSLIB) $(LDFLAGS) -o $@
	$(SIZE) $@

$(BUILD_DIR)/$(TARGET).bin: $(BUILD_DIR)/$(TARGET).elf
	$(OBJCOPY) -O binary $< $@

clean:
	rm -rf $(BUILD_DIR)

# 头文件依赖（-MMD 生成的 .d）
-include $(DEPS)
