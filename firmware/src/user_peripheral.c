/**
 ****************************************************************************************
 *
 * @file user_peripheral.c
 *
 * @brief 外设项目源代码文件，主要实现BLE外设功能、时钟管理、EPD屏幕显示及OTP数据读取等功能
 *
 * Copyright (C) 2015-2023 Renesas Electronics Corporation and/or its affiliates.
 * All rights reserved. Confidential Information.
 *
 *
 ****************************************************************************************
 */

/**
 ****************************************************************************************
 * @addtogroup APP
 * @{
 ****************************************************************************************
 */

/*
 * 包含头文件
 ****************************************************************************************
 */

#include "rwip_config.h"             // 软件配置
#include "gattc_task.h"              // GATT客户端任务相关定义
#include "gap.h"                     // GAP层相关定义
#include "app_easy_timer.h"          // 应用层定时器功能
#include "app_easy_gap.h"            // 广播启动/停止（含 advertise_with_timeout_stop）
#include "user_peripheral.h"         // 本文件接口声明
#include "user_custs1_impl.h"        // 自定义服务1实现
#include "user_custs1_def.h"         // 自定义服务1定义
#include "co_bt.h"                   // 蓝牙协议协议相关定义
#include "hw_otpc.h"                 // OTP控制器硬件接口

#include "epd.h"                     // EPD电子纸屏幕驱动

/*
 * 类型定义
 ****************************************************************************************
 */


/*
 * 全局变量定义
 ****************************************************************************************
 */

int app_connection_idx                          __SECTION_ZERO("retention_mem_area0"); // 连接索引，使用 retention 内存区域保存
timer_hnd app_clock_timer_used                  __SECTION_ZERO("retention_mem_area0"); // 时钟定时器句柄，retention内存保存
timer_hnd app_param_update_request_timer_used   __SECTION_ZERO("retention_mem_area0"); // 参数更新请求定时器句柄，retention内存保存

int adv_state = 0;                          // 广播状态：0-未广播，1-正在广播
static int otp_btaddr[2];                      // 从OTP读取的蓝牙地址
static int otp_boot;                           // 从OTP读取的启动相关数据
static char adv_name[20];                      // 广播名称缓冲区
char *bt_id = adv_name+12;                     // 蓝牙ID在广播名称中的起始位置
int clock_interval;                            // 时钟更新间隔（秒）
int clock_fixup_value;                         // 时钟修正值
int clock_fixup_count;                         // 时钟修正计数器
static int first_timer_trigger = 0;            // 标志：是否为第一次定时器触发（用于整分钟对齐）
static int first_update_seconds = 0;           // 第一次触发时需要更新的秒数
static int low_batt_cnt = 0;                   // 连续低电量次数（去抖，连续 3 次才判低电量）

// EPD版本信息（volatile确保不被优化，用于版本检测）
const volatile u32 epd_version[3] = {0xF9A51379, ~0xF9A51379, EPD_VERSION};

extern int year,month; // 当前时间变量
extern int second; // 当前秒数，用于计算到整分钟的剩余时间
extern int pic_mode;   // 1 = 图片模式（画面归图片所有）
extern int pair_mode;  // 1 = 配对页模式（保持广播 + 每 30 秒重刷二维码）
extern int clock_synced; // 1 = 已经对过时（收到过 0x91）

/* 配对页模式下二维码重刷周期（秒）。
 * 30 秒太密：墨水屏全刷一次约 2 秒，屏幕会规律性闪一下，太吵。
 * 300 秒（5 分钟）够用 —— 二维码本来就是静态的，重刷只是给个「还活着」的反馈 + 清残影。 */
#define QR_REFRESH_SECONDS  300
#define QR_REFRESH_TICKS    (QR_REFRESH_SECONDS*100)   /* app_easy_timer 单位 10ms，上限 65535 → 655 秒 */

/* 时钟是否还没对过时。必须用 clock_synced，不能用 year ——
 * year 的初值就是 2025，上电即「像已对时」，会导致二维码只闪一次就变 0:00 时钟 */
#define CLOCK_UNSET()  (!clock_synced)

/* 调试探针：
 * g_adv_start   = 广播真正启动的次数（user_app_adv_start 里真正下发 GAPM 才加）
 * g_adv_restart = 广播窗口正常超时的次数（30 秒一轮）
 * g_qr_refresh  = 配对页模式下二维码重刷的次数（应每 5 分钟 +1）
 * 都卡住不动 = 状态机卡死了；g_adv_start 在涨 = 广播确实起来了 */
volatile int g_adv_start   = 0;
volatile int g_adv_restart = 0;
volatile int g_qr_refresh  = 0;

/* ---------------------------------------------------------------------------
 * 事件环形日志：板子没串口，用这个还原「点配对页 → 断开 → 搜不到」的完整时序。
 * 每条 = (事件码 << 24) | 参数，32 条循环覆盖。J-Link 读 g_evt_log 即可。
 * ------------------------------------------------------------------------ */
#define EVT_LOG_N   32
volatile u32 g_evt_log[EVT_LOG_N];
volatile u32 g_evt_idx = 0;

#define EVT(code, arg) do{ \
	g_evt_log[g_evt_idx % EVT_LOG_N] = (((u32)(code))<<24) | (((u32)(arg)) & 0xFFFFFFu); \
	g_evt_idx++; \
}while(0)

#define EVT_CTRL      0x01   /* 收到 0xFF03，arg = value[0] */
#define EVT_DISCONN   0x02   /* 断开连接，arg = reason */
#define EVT_CONN      0x03   /* 连接建立，arg = conn_idx */
#define EVT_ADV_BLOCK 0x04   /* user_app_adv_start 被 adv_state 挡掉，arg = adv_state */
#define EVT_ADV_SEND  0x05   /* user_app_adv_start 真正下发，arg = pair_mode */
#define EVT_ADV_DONE  0x06   /* undirect_complete，arg = status */
#define EVT_QR_TICK   0x07   /* 二维码定时器触发 */
#define EVT_DBINIT    0x08   /* db_init_complete，arg = pair_mode */
#define EVT_ADV_RETRY 0x09   /* 延迟重试启动广播，arg = 当时 adv_state */
#define EVT_ADV_DRIVE 0x0A   /* 广播驱动定时器强制刷新，arg = 0 */

/* 供其它文件（user_custs1_impl.c）写事件日志用 */
void evt_log(u32 code, u32 arg)
{
	EVT(code, arg);
}

/* 二维码周期刷新定时器 */
static timer_hnd qr_timer_used = EASY_TIMER_INVALID_TIMER;

/* 广播延迟重启定时器。断开连接 / 广播异常结束后不要立刻重发 GAPM_START_ADVERTISE：
 * 内核还在收尾上一个事件，立刻发会被丢掉，adv_state 就卡在 1 再也广播不出去。
 * 这正是「点配对页 → 断开 → 搜不到」的根因。 */
static timer_hnd adv_retry_used = EASY_TIMER_INVALID_TIMER;

/* ---------------------------------------------------------------------------
 * 广播驱动定时器（配对页模式专用）
 *
 * 为什么需要它：实测「永久广播」会在一两分钟后**静默停止** —— GAPM 不再发广播，
 * 但既不调 undirect_complete 也不置任何标志，adv_state 还是 1，设备就再也搜不到。
 * 靠回调链自愈是不可能的（根本没有回调）。
 *
 * 所以这里用一个独立的 kernel timer 每 15 秒无脑重发一次 START_ADVERTISE：
 *   - GAPM 正在广播 → 返回 GAP_ERR_COMMAND_DISALLOWED，无副作用，广播保持
 *   - GAPM 已静默停止 → 重新启动，设备恢复可被搜到
 * 这个操作是幂等的，所以可以无脑刷。
 * ------------------------------------------------------------------------ */
#define ADV_DRIVE_TICKS  1500      /* 15 秒（app_easy_timer 单位 10ms） */
static timer_hnd adv_drive_used = EASY_TIMER_INVALID_TIMER;

void qr_timer_stop(void)
{
	if(qr_timer_used != EASY_TIMER_INVALID_TIMER){
		app_easy_timer_cancel(qr_timer_used);
		qr_timer_used = EASY_TIMER_INVALID_TIMER;
	}
}

static void qr_timer_cb(void)
{
	qr_timer_used = EASY_TIMER_INVALID_TIMER;
	if(!pair_mode)
		return;					/* 已经退出配对页，不再续期 */

	EVT(EVT_QR_TICK, 0);
	g_qr_refresh++;
	QR_draw();					/* 整屏重画二维码（全刷，顺便清残影） */
	qr_timer_used = app_easy_timer(QR_REFRESH_TICKS, qr_timer_cb);
}

void qr_timer_start(void)
{
	qr_timer_stop();
	qr_timer_used = app_easy_timer(QR_REFRESH_TICKS, qr_timer_cb);
}

/* 100ms 后启动广播：给 GAPM 留出处理断开/取消的时间 */
static void adv_retry_cb(void)
{
	adv_retry_used = EASY_TIMER_INVALID_TIMER;
	EVT(EVT_ADV_RETRY, adv_state);
	adv_state = 0;				/* 强制清掉，否则会被「已在广播中」挡住 */
	user_app_adv_start();
}

void adv_start_delayed(void)
{
	if(adv_retry_used != EASY_TIMER_INVALID_TIMER)
		app_easy_timer_cancel(adv_retry_used);
	adv_retry_used = app_easy_timer(10, adv_retry_cb);	/* 10 × 10ms = 100ms */
}

/* 广播驱动：每 15 秒确认一次广播真的在跑，不在就拉起来 */
static void adv_drive_cb(void)
{
	adv_drive_used = EASY_TIMER_INVALID_TIMER;

	/* 已退出配对页：**必须停掉，不能再续期**。
	 * 早先这里是无条件自我续期的，退出配对页后定时器就永远空转：
	 *   - 每 15 秒唤醒一次 CPU（白白费电）
	 *   - 永久占着 app_easy_timer 的 1 个槽（整个池子只有 10 个）
	 * 所以现在只要不是配对页模式就直接退出，不再续期。 */
	if(!pair_mode)
		return;

	if(app_connection_idx == -1){
		EVT(EVT_ADV_DRIVE, 0);
		adv_state = 0;			/* 不信任这个标志，直接重发 */
		user_app_adv_start();
	}

	adv_drive_used = app_easy_timer(ADV_DRIVE_TICKS, adv_drive_cb);
}

void adv_drive_start(void)
{
	if(adv_drive_used != EASY_TIMER_INVALID_TIMER){
		app_easy_timer_cancel(adv_drive_used);
		adv_drive_used = EASY_TIMER_INVALID_TIMER;
	}
	adv_drive_used = app_easy_timer(ADV_DRIVE_TICKS, adv_drive_cb);
}

/* 退出配对页（对时 / 切制式 / 传图 / 恢复时钟 / OTA）时必须调用，
 * 否则驱动定时器会一直空转占槽。 */
void adv_drive_stop(void)
{
	if(adv_drive_used != EASY_TIMER_INVALID_TIMER){
		app_easy_timer_cancel(adv_drive_used);
		adv_drive_used = EASY_TIMER_INVALID_TIMER;
	}
}

/*
 * 函数定义
 ****************************************************************************************
*/


/**
 ****************************************************************************************
 * @brief 在GAPM_START_ADVERTISE_CMD参数结构的广播或扫描响应数据中添加AD结构
 * @param[in] cmd               GAPM_START_ADVERTISE_CMD参数结构
 * @param[in] ad_struct_data    AD结构数据缓冲区
 * @param[in] ad_struct_len     AD结构长度
 * @param[in] adv_connectable   是否为可连接广播事件，控制广播数据最大长度（可连接时28字节，否则31字节）
 ****************************************************************************************
 */
static void app_add_ad_struct(struct gapm_start_advertise_cmd *cmd, void *ad_struct_data, uint8_t ad_struct_len, uint8_t adv_connectable)
{
    // 根据是否可连接确定广播数据最大长度
    uint8_t adv_data_max_size = (adv_connectable) ? (ADV_DATA_LEN - 3) : (ADV_DATA_LEN);

    // 优先添加到广播数据
    if ((adv_data_max_size - cmd->info.host.adv_data_len) >= ad_struct_len)
    {
        memcpy(&cmd->info.host.adv_data[cmd->info.host.adv_data_len], ad_struct_data, ad_struct_len);
        cmd->info.host.adv_data_len += ad_struct_len;
    }
    // 广播数据空间不足时添加到扫描响应数据
    else if ((SCAN_RSP_DATA_LEN - cmd->info.host.scan_rsp_data_len) >= ad_struct_len)
    {
        memcpy(&cmd->info.host.scan_rsp_data[cmd->info.host.scan_rsp_data_len], ad_struct_data, ad_struct_len);
        cmd->info.host.scan_rsp_data_len += ad_struct_len;
    }
    // 空间不足时触发断言警告
    else
    {
        ASSERT_WARNING(0);
    }
}


/**
 ****************************************************************************************
 * @brief 参数更新请求定时器回调函数
 *        当定时器超时，发起连接参数更新请求
 ****************************************************************************************
*/
static void param_update_request_timer_cb()
{
    app_easy_gap_param_update_start(app_connection_idx);  // 发起参数更新
    app_param_update_request_timer_used = EASY_TIMER_INVALID_TIMER;  // 重置定时器句柄
}


/**
 ****************************************************************************************
 * @brief 读取OTP（一次性可编程）存储器中的值
 *        主要读取蓝牙地址和启动信息，并生成广播名称
 ****************************************************************************************
 */
static void read_otp_value(void)
{
	hw_otpc_init();               // 初始化OTP控制器
	hw_otpc_manual_read_on(false); // 关闭手动读取模式
	
	// 从OTP特定地址读取数据
	otp_boot = *(u32*)(0x07f8fe00);    // 读取启动相关数据
	otp_btaddr[0] = *(u32*)(0x07f8ffa8); // 读取蓝牙地址低32位
	otp_btaddr[1] = *(u32*)(0x07f8ffac); // 读取蓝牙地址高32位
	
	hw_otpc_disable();            // 禁用OTP控制器

	// 处理蓝牙地址，生成设备唯一标识
	u32 ba0 = otp_btaddr[0];
	u32 ba1 = otp_btaddr[1];

	ba1 = (ba1<<8)|(ba0>>24);
	ba0 &= 0x00ffffff;
	ba0 ^= ba1;

	// 生成广播名称（格式：DLG-CLOCK-XXYYZZ，XXYYZZ为蓝牙地址后三段）
	u8 *ba = (u8*)&ba0;
	sprintf(adv_name+2, "DLG-CLOCK-%02x%02x%02x", ba[2], ba[1], ba[0]);
	int name_len = strlen(adv_name+2);
	
	// 如果设备名称未设置，则使用生成的名称
	if(device_info.dev_name.length==0){
		device_info.dev_name.length = name_len;
		memcpy(device_info.dev_name.name, adv_name+2, name_len);
	}

	// 构造AD结构：第一个字节为长度，第二个字节为AD类型（完整名称）
	adv_name[0] = name_len+1;
	adv_name[1] = GAP_AD_TYPE_COMPLETE_NAME;
}

// 外部声明的区域表基地址（用于内存相关操作）
extern int Region$$Table$$Base;

/**
 ****************************************************************************************
 * @brief 应用初始化函数
 *        初始化OTP数据、定时器、屏幕、蓝牙等模块
 ****************************************************************************************
 */
void user_app_init(void)
{
	read_otp_value();  // 读取OTP数据，初始化广播名称

	printk("\n\nuser_app_init! %s %08x\n", __TIME__, epd_version[2]);
    app_param_update_request_timer_used = EASY_TIMER_INVALID_TIMER;  // 初始化参数更新定时器
	app_clock_timer_used = EASY_TIMER_INVALID_TIMER;                 // 初始化时钟定时器

	clock_interval = 60; // 时钟更新间隔设置为60秒
	clock_fixup_value = 0; // 初始化时钟修正值
	clock_fixup_count = 0; // 初始化时钟修正计数器

	first_timer_trigger = 0; // 初始化第一次触发标志

	adv_state = 0; // 初始化为未广播状态
	fspi_config(0x00030605); // 配置FSPI接口

	selflash(0x1234a5a5); // 强制走 OTP 分支：新批次板 OTP 未烧 0x1234a5a5 标志，
	                      // 不强制则 selfflash 永不触发；已刷板版本相同会自动跳过，无副作用

	// 初始化EPD屏幕（2.13黑白屏，6个测试点）
	epd_hw_init(0x23200700, 0x05210006, detect_w, detect_h, detect_mode | ROTATE_3);
	if(epd_detect()==0){  // 如果检测不到屏幕，尝试另一种配置（5个测试点）
		epd_hw_init(0x23111000, 0x07210120, detect_w, detect_h, detect_mode | ROTATE_3);
		epd_detect();
	}

	app_connection_idx = -1; // 初始化连接索引为无效值
    default_app_on_init();   // 执行默认应用初始化
}


/**
 ****************************************************************************************
 * @brief 时钟快慢修正函数
 * @param[in] diff_sec  自上次对时后的误差秒数（正数表示快了，负数表示慢了）
 * @param[in] minutes   自上次对时后经过的分钟数
 * @note 计算并累积时钟修正值，用于调整定时器间隔，补偿时钟误差
 ****************************************************************************************
 */
void clock_fixup_set(int diff_sec, int minutes)
{
	// 计算新的修正值（基于4096精度的分数计算）
	int new_fixup_value = diff_sec*100*4096/minutes;
	clock_fixup_value += new_fixup_value; // 累积修正值
}


/**
 ****************************************************************************************
 * @brief 应用时钟修正值
 * @return 本次需要调整的毫秒数
 * @note 从累积的修正计数器中提取整数部分作为本次调整值，保留余数
 ****************************************************************************************
 */
static int clock_fixup(void)
{
	int value;

	clock_fixup_count += clock_fixup_value; // 累积修正计数

	value = clock_fixup_count>>12; // 右移12位（除以4096）得到整数部分
	clock_fixup_count &= 0xfff;    // 保留低12位作为余数

	return value; // 返回本次调整的毫秒数
}

extern int adcval;  // ADC电压值变量
/**
 ****************************************************************************************
 * @brief 应用时钟定时器回调函数
 *        定时更新时钟、推送时钟数据、处理屏幕显示，并根据需要重启广播
 ****************************************************************************************
 */
static void app_clock_timer_cb(void)
{
	int adj = clock_fixup(); // 获取时钟修正值
	int update_seconds;
	
	if(first_timer_trigger) {
		first_timer_trigger = 0;
		update_seconds = first_update_seconds;
		printk("First trigger: second=%d, update_seconds=%d\n", second, update_seconds);
	} else {
		update_seconds = clock_interval;
	}
	
	// 重启定时器，应用修正后的间隔（单位：10ms，故乘以100）
	app_clock_timer_used = app_easy_timer(clock_interval*100+adj, app_clock_timer_cb);

	// 确定屏幕更新标志（根据时钟状态）
	int flags = UPDATE_FLY; // 默认快速更新
	// 更新时钟并打印
	int stat = clock_update(update_seconds);
	clock_print();

	// 如果已连接，则推送时钟数据
	if(app_connection_idx!=-1){
		clock_push();
	}
	
	/* 配对页模式（点了「显示配对页」，或者这块板还没对过时）：
	 * 像刚刷完固件那样——保持广播，并每 30 秒重刷一次二维码。
	 * 画面归二维码所有，这里直接返回，不画时钟。
	 * 注意：二维码重刷由独立的 30 秒定时器 qr_timer 负责，这里只做兜底，
	 * 防止某些路径下定时器没起来（比如刚上电还没进过 0xFF03）。 */
	if(pair_mode || CLOCK_UNSET()){
		pair_mode = 1;
		if(qr_timer_used == EASY_TIMER_INVALID_TIMER){
			qr_timer_start();
			QR_draw();
		}
		user_app_adv_start();
		return;
	}

	/* ★ 每分钟采样一次电池电压 ★
	 * 原版这里写的是 if(flags==4)，但 flags 在这一行恒为 UPDATE_FLY(=2)，
	 * 条件永远不成立 —— 于是 adcval 只在 user_app_on_db_init_complete() 里
	 * 被采过一次，之后再也不更新。后果：
	 *   1. 电池图标永远显示「开机那一刻」的电量，看着像卡住了；
	 *   2. 低电量保护（LB_draw + 停时钟）从来没执行过，电池耗尽直接掉电。
	 * 2026-12-13 静态审查发现（上游遗留 bug）。 */
	adc1_update();

	/* 低电量判定要连续 3 次（3 分钟）都低才动手：
	 * 墨水屏刷新瞬间电流很大，单次采样容易被拉低，一次误判就会把时钟
	 * 永久停掉（要重启才能恢复），所以加个连续计数去抖。 */
	if(adcval < 1360){
		if(++low_batt_cnt >= 3){
			low_batt_cnt = 0;
			LB_draw();				/* 绘制低电量二维码 */
			clock_timer_stop();		/* 停时钟，等充电/换电池 */
			return;
		}
	}else{
		low_batt_cnt = 0;
	}

	if(stat>=3){
		flags = DRAW_BT | UPDATE_FULL; // 需要蓝牙图标+全量更新
	}else if(stat>=2){
		flags = DRAW_BT | UPDATE_FAST; // 需要蓝牙图标+快速更新
	}

	// 如果需要显示蓝牙图标，启动广播
	if(flags&DRAW_BT){
		user_app_adv_start();
	}

	// 根据状态或标志更新屏幕显示
	if(stat>0 || flags&DRAW_BT){
		clock_draw(flags);
	}
}


/**
 ****************************************************************************************
 * @brief 重启应用时钟定时器
 *        计算到下一个整分钟的剩余秒数，设置定时器使其在整分钟时触发
 ****************************************************************************************
 */
/* 停掉时钟定时器。
 * 注意：取消后必须把句柄置 INVALID —— app_easy_timer 的槽位是「从 0 号开始
 * 找第一个空位」复用的，留着旧句柄不置空，等槽位被别的定时器（qr_timer /
 * adv_drive / epd_wait）拿走以后，这个「野句柄」就会指向别人，再 cancel 一次
 * 就把别人的定时器静默杀掉 —— 症状是「莫名其妙又不广播了 / 二维码不刷了」。 */
void clock_timer_stop(void)
{
	if(app_clock_timer_used != EASY_TIMER_INVALID_TIMER){
		app_easy_timer_cancel(app_clock_timer_used);
		app_clock_timer_used = EASY_TIMER_INVALID_TIMER;
	}
}

void app_clock_timer_restart(void)
{
	clock_timer_stop();		// 取消当前定时器（含句柄置空，避免野句柄）
	
	// 计算到下一个整分钟的剩余秒数
	int remaining_seconds = (second == 0) ? 60 : (60 - second);
	
	// 保存第一次触发时需要更新的秒数（使时钟进位到整分钟）
	first_update_seconds = remaining_seconds;
	
	// 标记为第一次触发，用于在回调中正确处理时钟更新
	first_timer_trigger = 1;
	
	// 第一次在整分钟触发，之后每60秒触发一次
	app_clock_timer_used = app_easy_timer(remaining_seconds*100, app_clock_timer_cb);
}


/**
 ****************************************************************************************
 * @brief 数据库初始化完成回调函数
 *        当GATT数据库初始化完成后调用，初始化ADC、显示时钟并启动广播
 ****************************************************************************************
 */
void user_app_on_db_init_complete( void )
{
	printk("\nuser_app_on_db_init_complete!\n");

	// 更新ADC值并打印电压
	int adcval = adc1_update();
	printk("Voltage: %d\n", adcval);

	// 打印并推送时钟数据
	clock_print();
	clock_push();

	// 绘制时钟（带蓝牙图标+全量更新）并启动广播
	//clock_draw(DRAW_BT|UPDATE_FULL);
	/* 上电必进配对页模式（clock_synced 掉电回 0）：一直显示二维码 + 保持广播 +
	 * 每 5 分钟重刷一次，直到用户对时（0x91）。对过时后才会画时钟。 */
	if(CLOCK_UNSET()){
		pair_mode = 1;
	}
	EVT(EVT_DBINIT, pair_mode);
	QR_draw();
	user_app_adv_start();
	if(pair_mode){
		qr_timer_start();
		adv_drive_start();		/* 每 15 秒确认广播还活着 */
	}

	// 启动时钟定时器，对齐到整分钟
	app_clock_timer_restart();
}


/**
 ****************************************************************************************
 * @brief 启动应用广播
 *        构造广播数据（包含设备名称和EPD版本），并启动带超时的无向广播
 ****************************************************************************************
 */
void user_app_adv_start(void)
{
	u8 vbuf[4]; // 版本信息AD结构缓冲区

	/* ★★★ 连接状态下绝对不能发 START_ADVERTISE ★★★
	 * 不只是「GAPM 会拒绝」这么简单，更致命的是：
	 * app_easy_gap_undirected_advertise_start() 内部会
	 *     ke_state_set(TASK_APP, APP_CONNECTABLE);
	 * 把 APP task 状态从 APP_CONNECTED 改掉。之后主机真的断开时，
	 * SDK 的 gapc_disconnect_ind_handler 里 `if (state == APP_CONNECTED)` 不成立，
	 * 直接走 else 的 ASSERT_ERROR(0)，**我们的 user_app_disconnect 永远不执行**：
	 *   - app_connection_idx 卡在 0（设备以为自己还连着）
	 *   - app_env[0].connection_active 永远是 true
	 *   - 之后所有广播请求都被「已连接」挡掉，设备彻底搜不到
	 * 这就是「点显示配对页 → 断开连接 → 手机搜不到」的真凶（2026-12-13 定位）。 */
	if(app_connection_idx != -1){
		EVT(EVT_ADV_BLOCK, 0xFFFF);
		return;
	}

	// 如果已在广播状态，直接返回
	if(adv_state){
		EVT(EVT_ADV_BLOCK, adv_state);
		return;
	}
	adv_state = 1; // 标记为正在广播
	EVT(EVT_ADV_SEND, pair_mode);

    // 获取广播命令结构
	struct gapm_start_advertise_cmd* cmd = app_easy_gap_undirected_advertise_get_active();
	// 添加设备名称AD结构
	app_add_ad_struct(cmd, adv_name, adv_name[0]+1, 1);

	// 构造版本信息AD结构（长度+类型+版本号低两位）
	vbuf[0] = 0x03;
	vbuf[1] = GAP_AD_TYPE_MANU_SPECIFIC_DATA;
	vbuf[2] = EPD_VERSION&0xff;
	vbuf[3] = (EPD_VERSION>>8)&0xff;
	app_add_ad_struct(cmd, vbuf, vbuf[0]+1, 1);

	// 启动广播：配对页模式用「永久广播」，其它模式维持原来的 30 秒一轮
	if(pair_mode){
		/* 为什么不用 with_timeout_start 循环重启：
		 * 超时回调里立刻再发 GAPM_START_ADVERTISE，GAPM 内核还在收尾上一个
		 * CANCEL，第二次起广播会被丢掉，adv_state 就永远卡在 1，设备再也
		 * 广播不出去（2026-12-13 实测：g_adv_restart 只涨了 1 就停住）。
		 * 配对页本来就是临时状态，直接永久广播最省事，也最不容易卡。 */

		/* ★ 必须先取消 SDK 的广播超时定时器 ★
		 * 从时钟模式（with_timeout_start，30 秒）切到配对页时，
		 * app_easy_timer 里那个 adv_timer_id 还在排队，而
		 * app_easy_gap_undirected_advertise_start() 只管发广播、**不管取消它**。
		 * 于是最多 30 秒后 app_easy_gap_advertise_stop_handler 会执行
		 *     app_easy_gap_advertise_stop()  →  发 GAPM_CANCEL
		 * 把刚起来的永久广播**强行掐掉**，要等 adv_drive 15 秒后才重新拉起。
		 * 表现就是：点「显示配对页」后短时间内能搜到，过一会儿又搜不到，
		 * 反复如此（每 30 秒被掐一次）。2026-12-13 定位。 */
		app_easy_gap_advertise_with_timeout_stop();
		app_easy_gap_undirected_advertise_start();
	}else{
		app_easy_gap_undirected_advertise_with_timeout_start(user_default_hnd_conf.advertise_period, NULL);
	}
	g_adv_start++;
	printk("\nuser_app_adv_start! %s\n", adv_name+2);
}


/**
 ****************************************************************************************
 * @brief 连接事件回调函数
 *        当收到连接请求时调用，更新连接索引，检查连接参数并在需要时请求参数更新
 * @param[in] connection_idx 连接索引
 * @param[in] param          连接请求参数
 ****************************************************************************************
 */
void user_app_connection(uint8_t connection_idx, struct gapc_connection_req_ind const *param)
{
	printk("user_app_connection: %d\n", connection_idx);

    // 检查连接是否有效
    if (app_env[connection_idx].conidx != GAP_INVALID_CONIDX)
    {
        app_connection_idx = connection_idx; // 更新连接索引
		EVT(EVT_CONN, connection_idx);

		// 打印连接参数
		printk("  interval: %d\n", param->con_interval);
		printk("  latency : %d\n", param->con_latency);
		printk("  sup_to  : %d\n", param->sup_to);
        
        // 检查连接参数是否符合预期，不符合则调度参数更新请求
        if ((param->con_interval < user_connection_param_conf.intv_min) ||
            (param->con_interval > user_connection_param_conf.intv_max) ||
            (param->con_latency != user_connection_param_conf.latency) ||
            (param->sup_to != user_connection_param_conf.time_out))
        {
            app_param_update_request_timer_used = app_easy_timer(APP_PARAM_UPDATE_REQUEST_TO, param_update_request_timer_cb);
        }
		
		// 推送时钟数据到客户端
		clock_push();
    } else {
		adv_state = 0; // 连接无效时，标记为未广播
    }

    // 执行默认连接处理
    default_app_on_connection(connection_idx, param);
}

/**
 ****************************************************************************************
 * @brief 无向广播完成回调函数
 *        当广播超时或异常结束时调用，更新广播状态并刷新屏幕
 * @param[in] status 广播结束状态码
 ****************************************************************************************
 */
void user_app_adv_undirect_complete(uint8_t status)
{
	printk("user_app_adv_undirect_complete: %02x\n", status);
	g_adv_restart++;		/* 调试探针：广播窗口重启次数，J-Link 可读，用来验证「一直在广播」 */
	EVT(EVT_ADV_DONE, status);

	/* status==0 是「广播时长到了、正常结束」，非 0 才是异常结束（含启动被 GAPM 拒绝）。
	 * 两种情况广播都已经停了，必须无条件清 adv_state —— 否则后面所有
	 * user_app_adv_start() 都会被「已在广播中」挡掉，设备再也广播不出去。
	 * （2026-12-13 实测：点了「显示配对页」再断开连接，30 秒后彻底搜不到设备） */
	adv_state = 0;

	/* 配对页模式：延迟 100ms 再续广播。
	 * 千万不能在这里立刻 user_app_adv_start() —— 如果刚才是「启动被拒」，
	 * 立刻重发会再次被拒，形成 ke_msg 死循环，把 GAPM 彻底堵死。
	 * 只在 status==0（广播窗口正常结束）且未连接时续；status!=0 说明启动被拒
	 * （很可能已经在广播），交给 adv_drive 定时器去确认，不要在这里重试。 */
	if(pair_mode){
		if(status == 0 && app_connection_idx == -1)
			adv_start_delayed();
		return;
	}

	if(status!=0){
		if(CLOCK_UNSET()){
			pair_mode = 1;
			QR_draw();
			if(qr_timer_used == EASY_TIMER_INVALID_TIMER)
				qr_timer_start();
			if(app_connection_idx == -1)
				adv_start_delayed();
		}else{
			clock_draw(UPDATE_FLY);
		}
	}
}


/**
 ****************************************************************************************
 * @brief 断开连接回调函数
 *        当连接断开时调用，清理定时器，更新连接状态，并根据断开原因决定是否重启广播
 * @param[in] param 断开连接参数（包含断开原因）
 ****************************************************************************************
 */
void user_app_disconnect(struct gapc_disconnect_ind const *param)
{
	printk("user_app_disconnect! reason=%02x\n", param->reason);
	EVT(EVT_DISCONN, param->reason);

    // 取消参数更新请求定时器
    if (app_param_update_request_timer_used != EASY_TIMER_INVALID_TIMER)
    {
        app_easy_timer_cancel(app_param_update_request_timer_used);
        app_param_update_request_timer_used = EASY_TIMER_INVALID_TIMER;
    }

	app_connection_idx = -1; // 重置连接索引为无效值
	adv_state = 0; // 标记为未广播

	/* 断开后恢复广播，但**延迟 100ms**：断开事件刚到时 GAPM 还在收尾，
	 * 立刻发 GAPM_START_ADVERTISE 会被丢掉，adv_state 卡在 1 → 再也搜不到。
	 * 这就是「点配对页 → 断开连接 → 手机搜不到」的真正原因。 */
	adv_start_delayed();

	/* 配对页模式下保持二维码（后续由 5 分钟定时器周期刷新），否则按原逻辑刷新画面 */
	if(pair_mode || CLOCK_UNSET()){
		pair_mode = 1;
		QR_draw();
		qr_timer_start();
		adv_drive_start();		/* 断开后靠它保证广播不掉线 */
	}else if(param->reason==CO_ERROR_REMOTE_USER_TERM_CON){
		clock_draw(UPDATE_FLY);
	}
	/* 其余断开原因：已重广播，画面等下一次定时刷新即可 */
}


/**
 ****************************************************************************************
 * @brief 未处理消息的捕获处理函数
 *        处理各类未被默认处理的消息，包括特征值读写、参数更新、MTU变更等事件
 * @param[in] msgid   消息ID
 * @param[in] param   消息参数
 * @param[in] dest_id 目标任务ID
 * @param[in] src_id  源任务ID
 ****************************************************************************************
 */
void user_catch_rest_hndl(ke_msg_id_t const msgid,
                          void const *param,
                          ke_task_id_t const dest_id,
                          ke_task_id_t const src_id)
{
    switch(msgid)
    {
        // 特征值写入通知（值已写入数据库）
        case CUSTS1_VAL_WRITE_IND:
        {
            struct custs1_val_write_ind const *msg_param = (struct custs1_val_write_ind const *)(param);

            // 根据句柄分发到对应的处理函数
            switch (msg_param->handle)
            {
                case SVC1_IDX_CONTROL_POINT_VAL:
                    user_svc1_ctrl_wr_ind_handler(msgid, msg_param, dest_id, src_id);
                    break;

                case SVC1_IDX_LONG_VALUE_VAL:
                    user_svc1_long_val_wr_ind_handler(msgid, msg_param, dest_id, src_id);
                    break;

                default:
                    break;
            }
        } break;

        // Notification确认（请求已发出）
        case CUSTS1_VAL_NTF_CFM:
        {
        } break;

        // Indication确认（请求已发出）
        case CUSTS1_VAL_IND_CFM:
        {
        } break;

        // 读ATT_INFO请求（需要返回数据）
        case CUSTS1_ATT_INFO_REQ:
        {
            struct custs1_att_info_req const *msg_param = (struct custs1_att_info_req const *)param;

            // 根据属性索引分发处理
            switch (msg_param->att_idx)
            {
                case SVC1_IDX_LONG_VALUE_VAL:
                    user_svc1_long_val_att_info_req_handler(msgid, msg_param, dest_id, src_id);
                    break;

                default:
                    user_svc1_rest_att_info_req_handler(msgid, msg_param, dest_id, src_id);
                    break;
             }
        } break;

        // 连接参数更新通知
        case GAPC_PARAM_UPDATED_IND:
        {
            struct gapc_param_updated_ind const *msg_param = (struct gapc_param_updated_ind const *)(param);
			printk("GAPC_PARAM_UPDATED_IND!\n");
			// 打印更新后的参数
			printk("  interval: %d\n", msg_param->con_interval);
			printk("  latency : %d\n", msg_param->con_latency);
			printk("  sup_to  : %d\n", msg_param->sup_to);

            // 检查更新后的参数是否符合预期
            if ((msg_param->con_interval >= user_connection_param_conf.intv_min) &&
                (msg_param->con_interval <= user_connection_param_conf.intv_max) &&
                (msg_param->con_latency == user_connection_param_conf.latency) &&
                (msg_param->sup_to == user_connection_param_conf.time_out))
            {
				printk("  match!\n");
            }
        } break;

        // 特征值读取请求
        case CUSTS1_VALUE_REQ_IND:
        {
			printk("CUSTS1_VALUE_REQ_IND!\n");
            struct custs1_value_req_ind const *msg_param = (struct custs1_value_req_ind const *) param;

            // 处理未定义的读取请求，返回错误
            switch (msg_param->att_idx)
            {
                default:
                {
                    struct custs1_value_req_rsp *rsp = KE_MSG_ALLOC(CUSTS1_VALUE_REQ_RSP,
                                                                    src_id,
                                                                    dest_id,
                                                                    custs1_value_req_rsp);

                    rsp->conidx  = app_env[msg_param->conidx].conidx;
                    rsp->att_idx = msg_param->att_idx;
                    rsp->length = 0;
                    rsp->status  = ATT_ERR_APP_ERROR;
                    KE_MSG_SEND(rsp);
                } break;
             }
        } break;

        // GATT事件请求指示（确认未处理的指示以避免超时）
        case GATTC_EVENT_REQ_IND:
        {
            struct gattc_event_ind const *ind = (struct gattc_event_ind const *) param;
            struct gattc_event_cfm *cfm = KE_MSG_ALLOC(GATTC_EVENT_CFM, src_id, dest_id, gattc_event_cfm);
            cfm->handle = ind->handle;
            KE_MSG_SEND(cfm);
        } break;
		
		// MTU（最大传输单元）变更指示
		case GATTC_MTU_CHANGED_IND:
		{
			struct gattc_mtu_changed_ind *ind = (struct gattc_mtu_changed_ind *) param;
			printk("GATTC_MTU_CHANGED_IND: %d\n", ind->mtu);
		} break;

        // 未处理的消息
        default:
		{
			printk("Unhandled msgid=%08x\n", msgid);
		} break;
    }
}

/// @} APP