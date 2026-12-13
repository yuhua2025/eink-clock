
/* ===== [GCC 移植适配] Keil Region$$Table$$Base 兼容表 =====
 * HMCLOCK 的 selflash() 读取 (Region$$Table$$Base + 0x10) 作为
 * 固件结束地址，据此计算 firm_size = end - 0x07fc0000。
 * 构造 20 字节表：前 16 字节占位，第 5 个字放 __firmware_end__。
 * __firmware_end__ 定义在本表之后，故 firm_size 覆盖整个镜像（含本表），
 * 下次从 flash 引导后 selflash() 仍能读到该表，行为与 Keil 一致。
 */
.region_table :
{
    __region_table_start__ = .;
    . = . + 16;
    LONG (__firmware_end__);
    . = ALIGN(4);
    __firmware_end__ = .;
} > LR_IROM3
Region$$Table$$Base = __region_table_start__;
