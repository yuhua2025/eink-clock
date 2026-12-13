/**
 ****************************************************************************************
 *
 * @file user_custs1_impl.c
 *
 * @brief Peripheral project Custom1 Server implementation source code.
 *
 * Copyright (C) 2015-2023 Renesas Electronics Corporation and/or its affiliates.
 * All rights reserved. Confidential Information.
 *
 * This software ("Software") is supplied by Renesas Electronics Corporation and/or its
 * affiliates ("Renesas"). Renesas grants you a personal, non-exclusive, non-transferable,
 * revocable, non-sub-licensable right and license to use the Software, solely if used in
 * or together with Renesas products. You may make copies of this Software, provided this
 * copyright notice and disclaimer ("Notice") is included in all such copies. Renesas
 * reserves the right to change or discontinue the Software at any time without notice.
 *
 * THE SOFTWARE IS PROVIDED "AS IS". RENESAS DISCLAIMS ALL WARRANTIES OF ANY KIND,
 * WHETHER EXPRESS, IMPLIED, OR STATUTORY, INCLUDING BUT NOT LIMITED TO THE WARRANTIES
 * OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NON-INFRINGEMENT. TO THE
 * MAXIMUM EXTENT PERMITTED UNDER LAW, IN NO EVENT SHALL RENESAS BE LIABLE FOR ANY DIRECT,
 * INDIRECT, SPECIAL, INCIDENTAL OR CONSEQUENTIAL DAMAGES ARISING FROM, OUT OF OR IN
 * CONNECTION WITH THE SOFTWARE, EVEN IF RENESAS HAS BEEN ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGES. USE OF THIS SOFTWARE MAY BE SUBJECT TO TERMS AND CONDITIONS CONTAINED IN
 * AN ADDITIONAL AGREEMENT BETWEEN YOU AND RENESAS. IN CASE OF CONFLICT BETWEEN THE TERMS
 * OF THIS NOTICE AND ANY SUCH ADDITIONAL LICENSE AGREEMENT, THE TERMS OF THE AGREEMENT
 * SHALL TAKE PRECEDENCE. BY CONTINUING TO USE THIS SOFTWARE, YOU AGREE TO THE TERMS OF
 * THIS NOTICE.IF YOU DO NOT AGREE TO THESE TERMS, YOU ARE NOT PERMITTED TO USE THIS
 * SOFTWARE.
 *
 ****************************************************************************************
 */

/*
 * INCLUDE FILES
 ****************************************************************************************
 */

#include "gpio.h"               // GPIO控制相关头文件
#include "app_api.h"            // 应用程序API
#include "app.h"                // 应用程序核心功能
#include "prf_utils.h"          // BLE配置文件工具
#include "custs1.h"             // 自定义服务1
#include "custs1_task.h"        // 自定义服务1任务
#include "user_custs1_def.h"    // 自定义服务1定义
#include "user_custs1_impl.h"   // 自定义服务1实现
#include "user_peripheral.h"    // 用户外设相关
#include "user_periph_setup.h"  // 用户外设设置
#include "adc.h"                // ADC(模数转换)相关

#include "epd.h"                // 电子墨水屏驱动

/*
 * 全局变量定义
 * 这些变量使用__SECTION_ZERO("retention_mem_area0")属性放置在掉电保持内存区域
 ****************************************************************************************
 */

// 定时器ID，用于系统定时任务
ke_msg_id_t timer_used      __SECTION_ZERO("retention_mem_area0"); //@RETENTION MEMORY
// 指示计数器，用于BLE通知计数
uint16_t indication_counter __SECTION_ZERO("retention_mem_area0"); //@RETENTION MEMORY
// 非数据库值计数器
uint16_t non_db_val_counter __SECTION_ZERO("retention_mem_area0"); //@RETENTION MEMORY
// ADC采样值，用于电池电量检测
int adcval;

static uint8_t h24_format = 1; // 24小时制标志
static int tempreture = 25;

static void get_holiday(void);

extern int adv_state;
/*
 * FUNCTION DEFINITIONS
 ****************************************************************************************
 */


/**
 * @brief 更新ADC采样值并通过BLE发送电池电压数据
 * 
 * 该函数执行以下操作：
 * 1. 校准ADC偏移量
 * 2. 获取电池电压采样值
 * 3. 将采样值转换为实际电压值
 * 4. 通过BLE发送电压值给连接的设备
 * 
 * @return 返回计算后的电压值
 */
int adc1_update(void)
{
    // 校准ADC偏移，使用单端输入模式
    adc_offset_calibrate(ADC_INPUT_MODE_SINGLE_ENDED);
    // 获取电池电压采样值
    adcval = adc_get_vbat_sample(false);
    // 将ADC值转换为实际电压值 (单位: mV)
    int volt = (adcval*225)>>7;

    // 分配内存并构造BLE消息
    struct custs1_val_set_req *req = KE_MSG_ALLOC_DYN(CUSTS1_VAL_SET_REQ, 
                                                      prf_get_task_from_id(TASK_ID_CUSTS1), 
                                                      TASK_APP, 
                                                      custs1_val_set_req, 
                                                      DEF_SVC1_ADC_VAL_1_CHAR_LEN);
    // 设置连接索引
    req->conidx = app_env->conidx;
    // 设置特征值句柄
    req->handle = SVC1_IDX_ADC_VAL_1_VAL;
    // 设置数据长度
    req->length = DEF_SVC1_ADC_VAL_1_CHAR_LEN;
    // 设置电压值（16位，低字节在前）
    req->value[0] = volt&0xff;
    req->value[1] = volt>>8;
    // 发送BLE消息
    KE_MSG_SEND(req);
    
    return volt;
}


/****************************************************************************************/

/**
 * 农历年份数据表（2020-2051年）
 * 每个16位数据包含以下信息：
 * - 高4位(bit 15-12): 闰月月份，0表示当年无闰月
 * - 低12位(bit 11-0): 每个月的大小月标记，1表示大月(30天)，0表示小月(29天)
 * 例如：0x07954
 * - 0: 无闰月
 * - 7954: 从正月到十二月的大小月情况
 */
static const uint16_t lunar_year_info[32] =
{
    0x07954, 0x06aa0, 0x0ad50, 0x05b52, 0x04b60, 0x0a6e6, 0x0a4e0, 0x0d260, 0x0ea65, 0x0d530, //2020-2029
    0x05aa0, 0x076a3, 0x096d0, 0x04afb, 0x04ad0, 0x0a4d0, 0x0d0b6, 0x0d250, 0x0d520, 0x0dd45, //2030-2039
    0x0b5a0, 0x056d0, 0x055b2, 0x049b0, 0x0a577, 0x0a4b0, 0x0aa50, 0x0b255, 0x06d20, 0x0ada0, //2040-2049
    0x04b63, 0x09370,                                                                         //2050-2051
};

// 额外的农历年份信息，用于标记特殊年份的闰月情况
static const uint32_t lunar_year_info2 = 0x48010000;


/**
 * 24节气时间数据表
 * 存储了一年中24个节气相对于"小寒"的时间间隔（以秒为单位）
 * 
 * 节气顺序：
 * 1-6月：小寒、大寒、立春、雨水、惊蛰、春分
 * 7-12月：清明、谷雨、立夏、小满、芒种、夏至
 * 13-18月：小暑、大暑、立秋、处暑、白露、秋分
 * 19-24月：寒露、霜降、立冬、小雪、大雪、冬至
 */
static int jieqi_info[] =
{
    0,        1272283,  2547462,  3828568,  5117483,  6416376,  // 小寒到春分
    7726093,  9047327,  10379235, 11721860, 13072410, 14428379, // 清明到夏至
    15787551, 17145937, 18501082, 19850188, 21190911, 22520708, // 小暑到秋分
    23839844, 25146961, 26443845, 27730671, 29010666, 30284551, // 寒露到冬至
};

/**
 * 2020年"小寒"节气的基准时间
 * 相对于2020年1月1日的秒数
 * 用于计算其他年份的节气时间
 */
#define xiaohan_2020  451804


/**
 * 全局时间变量定义
 * 公历日期相关变量：
 * year: 年份，如2025
 * month: 月份，0-11表示1-12月
 * date: 日期，0-30表示1-31日
 * wday: 星期，0-6表示星期日到星期六
 * 
 * 农历日期相关变量：
 * l_year: 农历年在lunar_year_info数组中的索引，如4表示2024年
 * l_month: 农历月份，0-11表示正月到腊月，最高位1表示闰月
 * l_date: 农历日期，0-29表示初一到三十
 * 
 * 时间相关变量：
 * hour: 小时，0-23
 * minute: 分钟，0-59
 * second: 秒，0-59
 */
int year=2025, month=0, date=0, wday=3;
int l_year=4, l_month=11, l_date=1;
int hour=0, minute=0, second=0;
// 上次对时后，经过的分钟数
int cal_minute=-1;

/* 是否已经对过时。DA14585 的 RTC 掉电就丢，所以每次上电都得重新对时。
 * 注意：不能用 year 判断！year 的初值就是 2025，上电即「像已对时」，
 * 之前用 CLOCK_UNSET() = (year<2024) 做判据，结果上电只闪一次二维码就变 0:00 时钟。
 * 这个标志在 clock_set()（0x91）里置 1，掉电自然回 0 → 上电一直停在二维码页。 */
int clock_synced = 0;

/* 配对页模式标志：1 = 画面归二维码所有，保持广播 + 每 30 秒重刷一次二维码。
 * 进入：上电未对时（clock_synced==0）、网页点「显示配对页」(0xFF03:0x01)
 * 退出：对时 0x91、切制式 0x90、传图 0xA4、恢复时钟 0xFF03:0x02 */
int pair_mode = 0;

/* 二维码周期刷新定时器（5 分钟一轮）与广播驱动定时器，定义在 user_peripheral.c */
extern void qr_timer_stop(void);
extern void qr_timer_start(void);
extern void adv_drive_start(void);
extern void adv_drive_stop(void);
extern int  app_connection_idx;
extern void user_app_adv_start(void);
extern void evt_log(u32 code, u32 arg);

/* 退出配对页的统一收尾：停二维码定时器 + 停广播驱动定时器。
 * 早先只停 qr_timer，adv_drive 会一直空转（每 15 秒唤醒 + 永久占一个
 * app_easy_timer 槽），2026-12-13 修。 */
static void leave_pair_mode(void)
{
	pair_mode = 0;
	qr_timer_stop();
	adv_drive_stop();
}


//GUIQRLB
// 来自 pic.py 自动生成的 C 数组
const unsigned char QR_31x31[31][4] = {
    {0x00, 0x00, 0x00, 0x00},
    {0x7F, 0x0C, 0xE5, 0xFC},
    {0x41, 0x33, 0x55, 0x04},
    {0x5D, 0x06, 0x85, 0x74},
    {0x5D, 0x44, 0x71, 0x74},
    {0x5D, 0x60, 0xC9, 0x74},
    {0x41, 0x0C, 0xA5, 0x04},
    {0x7F, 0x55, 0x55, 0xFC},
    {0x00, 0x19, 0xD0, 0x00},
    {0x63, 0xA8, 0x74, 0x60},
    {0x0A, 0xE6, 0x4C, 0x58},
    {0x31, 0x13, 0xE5, 0xC0},
    {0x54, 0x26, 0x16, 0x60},
    {0x5B, 0xAE, 0xD9, 0x84},
    {0x14, 0xE0, 0x79, 0xCC},
    {0x33, 0x8C, 0x22, 0xF0},
    {0x50, 0x68, 0x9A, 0x94},
    {0x27, 0xC8, 0x68, 0x30},
    {0x72, 0x27, 0x29, 0xDC},
    {0x6D, 0x48, 0xB8, 0x64},
    {0x4A, 0xF6, 0x18, 0xC0},
    {0x5B, 0xE5, 0xAF, 0xDC},
    {0x00, 0x61, 0x24, 0x60},
    {0x7F, 0x4C, 0x1D, 0x70},
    {0x41, 0x79, 0xCC, 0x48},
    {0x5D, 0x23, 0x4F, 0xE0},
    {0x5D, 0x07, 0x2E, 0x38},
    {0x5D, 0x23, 0xB3, 0xF8},
    {0x41, 0x57, 0x52, 0x74},
    {0x7F, 0x65, 0x99, 0x10},
    {0x00, 0x00, 0x00, 0x00},
};

const unsigned char LB_31x31[31][4] = {
    {0x00, 0x00, 0x00, 0x00},
    {0x00, 0x00, 0x00, 0x00},
    {0x00, 0x07, 0xC0, 0x00},
    {0x00, 0x04, 0x40, 0x00},
    {0x00, 0xFF, 0xFE, 0x00},
    {0x00, 0x80, 0x02, 0x00},
    {0x01, 0x80, 0x03, 0x00},
    {0x01, 0x00, 0x01, 0x00},
    {0x01, 0x00, 0x01, 0x00},
    {0x01, 0x03, 0x81, 0x00},
    {0x01, 0x03, 0x81, 0x00},
    {0x01, 0x03, 0x81, 0x00},
    {0x01, 0x03, 0x81, 0x00},
    {0x01, 0x03, 0x81, 0x00},
    {0x01, 0x03, 0x81, 0x00},
    {0x01, 0x03, 0x81, 0x00},
    {0x01, 0x03, 0x81, 0x00},
    {0x01, 0x03, 0x81, 0x00},
    {0x01, 0x00, 0x01, 0x00},
    {0x01, 0x00, 0x01, 0x00},
    {0x01, 0x03, 0x81, 0x00},
    {0x01, 0x03, 0x81, 0x00},
    {0x01, 0x03, 0x81, 0x00},
    {0x01, 0x00, 0x01, 0x00},
    {0x01, 0x00, 0x01, 0x00},
    {0x01, 0xC0, 0x07, 0x00},
    {0x00, 0x40, 0x04, 0x00},
    {0x00, 0x7F, 0xFC, 0x00},
    {0x00, 0x00, 0x00, 0x00},
    {0x00, 0x00, 0x00, 0x00},
    {0x00, 0x00, 0x00, 0x00},
};


/**
 * 获取农历月份的天数
 * 
 * @param mon 月份编号，最高位为1表示闰月
 * @param yinfo_out 输出参数，用于返回年份信息
 * @return 返回该月的天数（29或30）
 */
static int get_lunar_mdays(int mon, int *yinfo_out)
{
    // 获取闰月标志（最高位）
    int lflag = mon&0x80;
    // 获取实际月份（去除闰月标志）
    mon &= 0x7f;

	// 取得当年的信息
	int yinfo = lunar_year_info[l_year];
	if(lunar_year_info2&(1<<l_year))
		yinfo |= 0x10000;

	// 取得当月的天数
	int mdays = 29;
	if(lflag){
		if(yinfo&0x10000) mdays += 1;
	}else{
		if(yinfo&(0x8000>>mon))	mdays += 1;
	}

	if(yinfo_out)
		*yinfo_out = yinfo;
	return mdays;
}


// 农历增加一天
void ldate_inc(void)
{
	int lflag = l_month&0x80;
	int mon = l_month&0x7f;
	int yinfo;

	int mdays = get_lunar_mdays(l_month, &yinfo);

	l_date += 1;
	if(l_date==mdays){
		l_date = 0;
		mon += 1;
		if(lflag==0 && mon==(yinfo&0x0f)){
			lflag = 0x80;
			mon -= 1;
		}else{
			lflag = 0;
		}
		if(mon==12){
			mon = 0;
			l_year += 1;
		}
		l_month = lflag|mon;
	}
}


// 给出年月日，返回是否是节气日
int jieqi(int year, int month, int date)
{
	uint8_t d2m[12] = {31,28,31,30,31,30,31,31,30,31,30,31};
	int is_leap = (year%4)? 0 : (year%100)? 1: (year%400)? 0: 1;
	d2m[1] += is_leap;

	// 计算当前日期是本年第几天
	int i, d=0;
	for(i=0; i<month; i++){
		d += d2m[i];
	}
	d += date;

	// 计算闰年的天数。因为只考虑2020-2052年，这里做了简化。
	int Y = year-2020;
	int L = (Y)? (Y-1)/4+1 : 0;
	// 计算当年小寒的秒数
	int xiaohan_sec = xiaohan_2020 + 20950*Y - L*86400;
	//    20926是一个回归年(365.2422)不足一天的秒数(.2422*86400).
	//    直接用有明显的误差。这里稍微增大了一点(20926+24)。

	for(i=0; i<24; i++){
		int sec = xiaohan_sec + jieqi_info[i];
		int day = sec/86400;
		if(day==d)
			return i;
	}

	return -1;
}


/****************************************************************************************/


static int get_month_day(int mon)
{
	uint8_t d2m[12] = {31,28,31,30,31,30,31,31,30,31,30,31};
	int is_leap = (year%4)? 0 : (year%100)? 1: (year%400)? 0: 1;
	d2m[1] += is_leap;

	return d2m[month];
}


// 增加1天
void date_inc(void)
{
	wday += 1;
	if(wday>=7)
		wday = 0;
	
	date += 1;
	if(date==get_month_day(month)){
		date = 0;
		month += 1;
		if(month>=12){
			month = 0;
			year += 1;
		}
	}
}

// 0: 状态不变
// 1: 分钟改变
// 2: 分钟改变10分钟
// 3: 小时改变
// 4: 天数改变

int clock_update(int inc)
{
	int retv = 0;

	second += inc;
	if(second<60)
		return retv;
	second -= 60;

	minute += 1;
	retv = 1;
	if((minute%10)==0)
		retv = 2;

	if(cal_minute>=0)
		cal_minute += 1;

	if(minute>=60){
		minute = 0;
		hour += 1;
		retv = 3;
		if(hour>=24){
			hour = 0;
			date_inc();
			ldate_inc();
			get_holiday();
			retv = 4;
		}
	}

	return retv;
}

void clock_set(uint8_t *buf)
{
	int lm;

	year   = buf[1] + buf[2]*256;
	month  = buf[3];
	date   = buf[4]-1;
	hour   = buf[5];
	minute = buf[6];
	second = buf[7];
	wday   = buf[8];
	l_year = buf[9];
	l_month= buf[10];
	l_date = buf[11]-1;

	/* ★ 范围钳制：BLE 写进来的数据一律不可信 ★
	 * clock_draw() 里这几项都是**数组下标**：
	 *     wday_str[wday]        7 项   （0..6）
	 *     lday_str_lo[l_month&0x7f]  13 项（0..12，0x80 位是闰月标志）
	 *     lday_str_hi[l_date/10]     5 项（0..4）
	 *     lday_str_lo[l_date%10]     10 项
	 * 这些是 char* 数组，越界读到的是野指针，sprintf 一解引用就是
	 * HardFault（Cortex-M0 没有 MPU，越界读直接跑飞，表现为死机/花屏）。
	 * 正常网页发的数据没问题，但缓存的老网页、第三方 BLE 工具、
	 * 或协议字段错位都会踩到，所以这里一律夹到合法区间。
	 * 2026-12-13 静态审查发现。 */
	if(year   < 2020 || year   > 2099) year   = 2025;
	if(month  < 0    || month  > 11)   month  = 0;
	if(date   < 0    || date   > 30)   date   = 0;
	if(hour   < 0    || hour   > 23)   hour   = 0;
	if(minute < 0    || minute > 59)   minute = 0;
	if(second < 0    || second > 59)   second = 0;
	if(wday   < 0    || wday   > 6)    wday   = 0;
	if(l_year < 0    || l_year > 99)   l_year = 0;
	if(l_date < 0    || l_date > 29)   l_date = 0;

	/* 农历月：低 7 位是月号（0..11），最高位是闰月标志，要保留 */
	lm = l_month & 0x7f;
	if(lm > 11) lm = 0;
	l_month = (l_month & 0x80) | lm;

	get_holiday();

	cal_minute = 0;

	/* 对过时了：退出配对页模式，停掉二维码周期刷新 + 广播驱动定时器 */
	clock_synced = 1;
	leave_pair_mode();

	app_clock_timer_restart();
}


void clock_push(void)
{
	/* 13 字节对时数据 + 4 字节面板逻辑尺寸（u16 LE x2）
	 * 网页据此决定图片通道的行字节数与页数：212x104 → 27B/行 22 页，250x122 → 32B/行 31 页
	 * 老固件只回 13 字节，网页按 212x104 兜底
	 * 版式表定义在本文件后半，这里直接用 scr_h/scr_w（ROTATE_3 下逻辑宽=scr_h、逻辑高=scr_w） */
	int lw = scr_h, lh = scr_w;
	struct custs1_val_set_req *req = KE_MSG_ALLOC_DYN(CUSTS1_VAL_SET_REQ, prf_get_task_from_id(TASK_ID_CUSTS1), TASK_APP, custs1_val_set_req, 17);

	req->conidx = app_env->conidx;
	req->handle = SVC1_IDX_LONG_VALUE_VAL;
	req->length = 17;
	req->value[0] = year&0xff;
	req->value[1] = year>>8;
	req->value[2] = month;
	req->value[3] = date+1;
	req->value[4] = hour;
	req->value[5] = minute;
	req->value[6] = second;
	req->value[7] = (cal_minute&0xff);
	req->value[8] = (cal_minute>>8 )&0xff;
	req->value[9] = (cal_minute>>16)&0xff;
	req->value[10]= (cal_minute>>24)&0xff;
	req->value[11] = (clock_fixup_value&0xff);
	req->value[12] = (clock_fixup_value>>8 )&0xff;
	req->value[13] = (lw & 0xff);
	req->value[14] = ((lw>>8) & 0xff);
	req->value[15] = (lh & 0xff);
	req->value[16] = ((lh>>8) & 0xff);
	KE_MSG_SEND(req);
}


void clock_print(void)
{
	printk("\n%04d-%02d-%02d %02d:%02d:%02d  L: %d-%d\n", year, month+1, date+1, hour, minute, second, l_month+1, l_date+1);
}


/****************************************************************************************/

static char *jieqi_name[] = {
	"小寒", "大寒", "立春", "雨水", "惊蛰", "春分",
	"清明", "谷雨", "立夏", "小满", "芒种", "夏至",
	"小暑", "大暑", "立秋", "处暑", "白露", "秋分",
	"寒露", "霜降", "立冬", "小雪", "大雪", "冬至",
};
static char *gan_name[] = {"甲", "乙", "丙", "丁", "戊", "己", "庚", "辛", "壬", "癸"};
static char *zhi_name[] = {"子", "丑", "寅", "卯", "辰", "巳", "午", "未", "申", "酉", "戌", "亥"};
static char *sheng_name[] = {"鼠", "牛", "虎", "兔", "龙", "蛇", "马", "羊", "猴", "鸡", "狗", "猪"};


/**
 * 下一个节气：返回节气索引，*days 得到还有多少天（>=1）
 */
static int jieqi_next(int *days)
{
	uint8_t d2m[12] = {31,28,31,30,31,30,31,31,30,31,30,31};
	int is_leap = (year%4)? 0 : (year%100)? 1: (year%400)? 0: 1;
	d2m[1] += is_leap;

	int i, d = 0, ydays = 0;
	for(i=0; i<12; i++){
		if(month > i)
			d += d2m[i];
		ydays += d2m[i];
	}
	d += date;

	int Y = year-2020;
	int L = (Y)? (Y-1)/4+1 : 0;
	int xh_sec = xiaohan_2020 + 20950*Y - L*86400;

	int best = -1, bestday = 0;
	for(i=0; i<24; i++){
		int day = (xh_sec + jieqi_info[i])/86400;
		if(day > d && (best < 0 || day < bestday)){
			best = i;
			bestday = day;
		}
	}

	if(best < 0){
		// 本年节气已过完，取下一年小寒
		Y += 1;
		L = (Y)? (Y-1)/4+1 : 0;
		xh_sec = xiaohan_2020 + 20950*Y - L*86400;
		best = 0;
		bestday = ydays + xh_sec/86400;
	}

	*days = bestday - d;
	return best;
}
static char *wday_str[] = {"日", "一", "二", "三", "四", "五", "六"};
static char *lday_str_lo[] = {"一", "二", "三", "四", "五", "六", "七", "八", "九", "十", "冬", "腊", "正"};
static char *lday_str_hi[] = {"初", "十", "廿", "二", "三"};

static int epd_wait_state;
static timer_hnd epd_wait_hnd;

/* ---------------------------------------------------------------------------
 * 画屏互斥：一帧还没刷完时，把新的绘制请求挂起，等这一帧收尾后再画。
 *
 * 原来每次画屏都直接覆盖 epd_wait_hnd —— 上一帧的 epd_wait_timer 还在排队，
 * 句柄却丢了，于是两条等待链并行，各自都会执行
 *     epd_temp() + epd_cmd1(0x10,0x01) + epd_power(0) + epd_hw_close()
 * 而且新的一帧会在屏幕还在 busy 的时候硬发 epd_init()/epd_screen_update()，
 * 结果是花屏 / 半屏 / 残影。
 *
 * 典型触发场景（都不罕见）：
 *   - 点「显示配对页」正好赶上整分钟的时钟刷新（屏幕要刷约 2 秒）
 *   - 二维码 5 分钟定时器与 BLE 侧画屏撞上
 *   - 对时(0x91) 时上一次刷新还没结束
 *
 * 这里改成「挂起 + 等空闲再画」，只保留一条链，2026-12-13 修。
 * ------------------------------------------------------------------------ */
#define DRAW_PEND_NONE   0
#define DRAW_PEND_QR     1
#define DRAW_PEND_CLOCK  2
#define DRAW_PEND_LB     3
static int draw_pending = DRAW_PEND_NONE;
static int draw_pending_flags = 0;      /* clock_draw 的参数 */

/* 供 epd_wait_timer 延迟重绘用（定义在本文件后面） */
void QR_draw(void);
void LB_draw(void);
void clock_draw(int flags);

/* 屏幕是否正忙（上一帧还没收尾） */
static int epd_drawing(void)
{
	return (epd_wait_hnd != EASY_TIMER_INVALID_TIMER);
}

typedef struct {
    char *name;
    uint8_t mon;
    uint8_t day;
}HOLIDAY_INFO;

HOLIDAY_INFO hday_info[] = {
    // 农历传统节日（0x80 表示农历日期，0xc0 表示月末）
    {"腊八",     0x80|12,  8},   // 农历腊月初八
    {"小年",     0x80|12, 23},   // 农历腊月廿三
    {"除夕",     0xc0|12, 30},   // 农历腊月最后一天
    {"春节",     0x80| 1,  1},   // 农历正月初一
    {"元宵节",   0x80| 1, 15},   // 农历正月十五
    {"龙抬头",   0x80| 2,  2},   // 农历二月初二
    {"寒食节",   0x80| 3,  3},   // 农历三月初三
    {"端午节",   0x80| 5,  5},   // 农历五月初五
    {"七夕节",   0x80| 7,  7},   // 农历七月初七
    {"中元节",   0x80| 7, 15},   // 农历七月十五
    {"中秋节",   0x80| 8, 15},   // 农历八月十五
    {"重阳节",   0x80| 9,  9},   // 农历九月初九
    {"下元节",   0x80|10, 15},   // 农历十月十五

    // 阳历法定节假日和纪念日
    {"元旦",         1,  1},
    {"湿地日",       2,  2},
    {"情人节",       2, 14},
    {"妇女节",       3,  8},
    {"植树节",       3, 12},
    {"权益日",       3, 15},
    {"愚人节",       4,  1},
    {"读书日",       4, 23},
    {"航天日",       4, 24},
    {"劳动节",       5,  1},
    {"青年节",       5,  4},
    {"护士节",       5, 12},
    {"儿童节",       6,  1},
    {"环境日",       6,  5},
    {"遗产日",       6,  8},
    {"建党节",       7,  1},
    {"建军节",       8,  1},
    {"抗战日",       9,  3},
    {"教师节",       9, 10},
    {"安全日",       9, 15},
    {"烈士日",       9, 30},
    {"国庆节",      10,  1},
	{"程序员节",    10, 24},
	{"万圣节",      10, 31},
    {"消防日",      11,  9},
    {"记者节",      11,  8},
	{"光棍节",      11, 11},
    {"宪法日",      12,  4},
    {"志愿日",      12,  5},
    {"公祭日",      12, 13},
	{"圣诞节",      12, 25},

    // 特殊周期性节日
    {"母亲节",       5, 0x97},  // 5月第二个周日
    {"父亲节",       6, 0xa7},  // 6月第三个周日
    {"感恩节",      11, 0xa4},  // 11月第四个周四

    {"",             0,  0}     // 结束标记
};


static char *jieqi_str = "小寒";
static char *holiday_str = "元旦";

static void ldate_str(char *buf)
{
	char *lflag = (l_month&0x80)? "闰" : "";
	int lm = l_month&0x7f;
	if(lm==0){
		lm = 12;
	}

	int hi = l_date/10;
	int lo = l_date%10;
	
	if(lo==9){
		if(hi==1)
			hi = 3;
		else if(hi==2)
			hi = 4;
	}
	
	sprintf(buf, "%s%s月%s%s", lflag, lday_str_lo[lm], lday_str_hi[hi], lday_str_lo[lo]);
}


static void set_holiday(int index)
{
	if(holiday_str==NULL){
		holiday_str = hday_info[index].name;
	}else if(jieqi_str==NULL){
		// 已经有一个农历节日了，将其转移到节气位置。
		jieqi_str = holiday_str;
		holiday_str = hday_info[index].name;
	}else{
		// printf("OOPS! 节日溢出!\n");
	}
}

void get_holiday(void)
{
	int i;

	jieqi_str = NULL;
	holiday_str = NULL;

	i = jieqi(year, month, date);
	if(i>=0){
		jieqi_str = jieqi_name[i];
	}

	i = 0;
	while(hday_info[i].mon){
		int mon = hday_info[i].mon;
		int day = hday_info[i].day;
		int mflag = mon&0xc0;
		int dflag = day;
		mon = (mon&0x0f)-1;
		day = (day&0x1f)-1;
		if(mflag&0x80){
			// 农历节日
			if(mflag&0x40){
				// 当月最后一天
				int mdays = get_lunar_mdays(l_month, NULL);
				day = mdays-1;
			}
			if(l_month==mon && l_date==day){
				set_holiday(i);
			}
		}else{
			// 公历节日
			if(dflag&0x80){
				// 第几个周天
				int wc = date/7;
				int hwc = (dflag>>4)&0x03;
				day &= 0x07;
				if(month==mon && wc==hwc && wday==day){
					set_holiday(i);
				}
			}else if(month==mon && date==day){
				set_holiday(i);
			}
		}
		i += 1;
	}

	return;
}


/****************************************************************************************/


static uint8_t batt_cal(uint16_t adc_sample)
{
    uint8_t batt_lvl;

    if (adc_sample > 1705)
        batt_lvl = 100;
    else if (adc_sample <= 1705 && adc_sample > 1584)
        batt_lvl = 28 + (uint8_t)(( ( ((adc_sample - 1584) << 16) / (1705 - 1584) ) * 72 ) >> 16) ;
    else if (adc_sample <= 1584 && adc_sample > 1360)
        batt_lvl = 4 + (uint8_t)(( ( ((adc_sample - 1360) << 16) / (1584 - 1360) ) * 24 ) >> 16) ;
    else if (adc_sample <= 1360 && adc_sample > 1136)
        batt_lvl = (uint8_t)(( ( ((adc_sample - 1136) << 16) / (1360 - 1136) ) * 4 ) >> 16) ;
    else
        batt_lvl = 0;

    return batt_lvl;
}


/**
 * 绘制电池电量图标
 * 
 * @param x 图标左上角的x坐标
 * @param y 图标中心的y坐标
 * 
 * 图标说明：
 * - 外框大小：16x8像素
 * - 电量显示：根据实际电量百分比填充内部
 * - 电池正极：2x2像素
 */
static void draw_batt(int x, int y)
{
	// y 为电池图标顶部；横置电池 12x8 + 右侧正极 2x4，总宽 14
	int p = batt_cal(adcval);	// 0..100
	int w;

	draw_rect(x, y, x+11, y+7, BLACK);			// 外框
	draw_box(x+12, y+2, x+13, y+5, BLACK);		// 正极凸起

	// 内部电量填充：内区 10x6
	w = (10*p + 99)/100;
	if(w > 10) w = 10;
	if(w > 0){
		draw_box(x+11-w, y+1, x+10, y+6, BLACK);
	}
}


const u8 font_bt[] = {
	0x08, 0x08, 0x0f, 0x00, 0x00,
	0x10, 0x18, 0x14, 0x92, 0x51, 0x32, 0x14, 0x18,
	0x14, 0x32, 0x51, 0x92, 0x14, 0x18, 0x10,
};

/**
 * 绘制蓝牙图标
 * 
 * @param x 图标中心的x坐标
 * @param y 图标中心的y坐标
 * 
 * 图标说明: 一个8x15的字符
 */
static void draw_bt(int x, int y)
{
	fb_draw_font_info(x, y, font_bt, BLACK);
}


/****************************************************************************************/

typedef struct {
	int xres, yres;
	int font_char;
	int font_dseg;
	int font_dseg12;	/* 12 制大字（比 24 制小一档，右侧留角标位） */
	int font_label;		/* 上午/下午/晚上角标 */
	u16 x[8];
	int y[8];		/* 有符号：大字放大后笔位可能为负 */
}LAYOUT;

// 坐标0: 公历日期
// 坐标1: 蓝牙图标
// 坐标2: 电池图标
// 坐标3: 时间（24 制大字笔位）
// 坐标4: 农历日期
// 坐标5: 时间（12 制大字笔位，字号小一档，墨迹中心与 24 制对齐）
// 坐标6: 节日（预留）
// 坐标7: 上午/下午/晚上角标笔位

LAYOUT layouts[2] = {
	// 212x104 三行版式（比例照参考样张量测）
	// 各行均按整行居中绘制；y[] 存的是笔位（比墨迹顶部再减去字形 by 偏移）
	// y[0] 顶行笔位   y[3] 大时间笔位(Arial Black 71px, by=27)   y[4] 底行笔位
	// 实测墨迹：顶行 2..15、大时间 25..77、底行 88..101（屏高 104）
	{212, 104, 0, 1, 2, 3,
		{  0,   0,   0,   0,   0,   0,   0,   0},
		{  1,   0,   0,  -2,  87,   5,   0,  44},
	},
	// 250x122 高分屏三行版式（122x250 物理，ROTATE_3 后逻辑 250 宽 x 122 高）
	// 字号按 250/212 等比放大：小字 16px、大字 84px（by=32）、12 制 71px（by=27）
	// 实测墨迹：顶行 5..20、大时间 28..90、底行 99..114，上下留白 5/7，行距 8/8
	// 12 制："12:35" adv 207 + 间隙 6 + 角标 32 = 245 <= 250，所以沿用 71px 字库
	{250, 122, 4, 5, 1, 7,
		{  0,   0,   0,   0,   0,   0,   0,   0},
		{  4,   0,   0,  -4,  99,   6,   0,  48},
	},
};

int current_layout = 0;

void select_layout(int xres, int yres)
{
	int i;

	for(i=0; i<2; i++){
		if(layouts[i].xres==xres && layouts[i].yres==yres){
			current_layout = i;
			return;
		}
	}

	/* 没有匹配的版式时保持上一次（默认 0），不要乱跳 */
}


/**
 * 电子墨水屏更新等待定时器
 * 
 * 功能说明：
 * - 检查电子墨水屏是否处于忙状态
 * - 如果忙，则40ms后再次检查
 * - 如果空闲，则完成更新流程并进入省电模式
 * 
 * 电子墨水屏更新完成后的处理：
 * 1. 发送深度睡眠命令(0x10, 0x01)
 * 2. 关闭电源
 * 3. 关闭硬件接口
 * 4. 设置系统进入扩展睡眠模式
 */
static void epd_wait_timer(void)
{
    if(epd_busy()){
        // 屏幕仍在忙，40ms后再次检查
        epd_wait_hnd = app_easy_timer(40, epd_wait_timer);
    }else{
        // 屏幕更新完成
        epd_wait_hnd = EASY_TIMER_INVALID_TIMER;
		// 读取温度值
		tempreture = epd_temp();
        // 发送深度睡眠命令
        epd_cmd1(0x10, 0x01);
        // 关闭电源
        epd_power(0);
        // 关闭硬件接口
        epd_hw_close();
        // 设置系统进入扩展睡眠模式
        arch_set_sleep_mode(ARCH_EXT_SLEEP_ON);

        /* 这一帧收尾了，看看有没有被挂起的绘制请求。
         * 此时 epd_wait_hnd 已经是 INVALID，各 draw 函数不会再被自己挡住。 */
        if(draw_pending != DRAW_PEND_NONE){
            int what = draw_pending;
            draw_pending = DRAW_PEND_NONE;
            if(what == DRAW_PEND_QR){
                QR_draw();
            }else if(what == DRAW_PEND_CLOCK){
                clock_draw(draw_pending_flags);
            }else if(what == DRAW_PEND_LB){
                LB_draw();
            }
        }
    }
}


void QR_draw()
{
	/* 上一帧还没刷完 → 挂起，等 epd_wait_timer 收尾后再画（避免花屏） */
	if(epd_drawing()){
		draw_pending = DRAW_PEND_QR;
		return;
	}

	// 此处添加QR码绘制逻辑
	epd_hw_open();

	epd_update_mode(UPDATE_FULL);

	memset(fb_bw, 0xff, scr_h*line_bytes);
	if(scr_mode&EPD_BWR) memset(fb_rr, 0x00, scr_h*line_bytes);	

	/* 二维码 + 文字整组居中：二维码 31 模块 x 3px = 93，两种面板通用
	 * 212x104 落在 (15,5)，250x122 落在 (?,14)，都不再靠左贴边 */
	{
		LAYOUT *lt = &layouts[current_layout];
		int lw = lt->xres, lh = lt->yres;
		int qw = 93;
		int qy = (lh - qw)/2;
		int tw, t;
		int tx;

		if(qy < 0)
			qy = 0;

		select_font(lt->font_char);
		tw = text_width("Scan QR code");
		t = text_width("DLG-CLOCK");
		if(t > tw) tw = t;
		t = text_width(bt_id);
		if(t > tw) tw = t;

		tx = (lw - (qw + 8 + tw))/2 + qw + 8;
		if(tx < qw + 2)
			tx = qw + 2;

		draw_qr_code(tx - qw - 8, qy, 3, QR_31x31);
		draw_text(tx,  qy-1, "Bluetooth", BLACK);
		draw_text(tx, qy+14, "DLG-CLOCK", BLACK);
		draw_text(tx, qy+29, bt_id, BLACK);
		draw_text(tx, qy+53, "Scan QR code", BLACK);
		draw_text(tx, qy+68, "in browser", BLACK);
	}	// 墨水屏更新显示
	epd_init();
	epd_screen_update();
	epd_update();
	// 更新时如果深度休眠，会花屏。 这里暂时关闭休眠。
	arch_set_sleep_mode(ARCH_SLEEP_OFF);
	epd_wait_hnd = app_easy_timer(40, epd_wait_timer);
}

void LB_draw()
{
	/* 上一帧还没刷完 → 挂起，等 epd_wait_timer 收尾后再画（避免花屏） */
	if(epd_drawing()){
		draw_pending = DRAW_PEND_LB;
		return;
	}

	// 此处添加低电压码的绘制逻辑
	epd_hw_open();

	epd_update_mode(UPDATE_FULL);

	memset(fb_bw, 0xff, scr_h*line_bytes);
	if(scr_mode&EPD_BWR) memset(fb_rr, 0x00, scr_h*line_bytes);	

	draw_qr_code(60, 10, 4, LB_31x31);

	// 墨水屏更新显示
	epd_init();
	epd_screen_update();
	epd_update();
	// 更新时如果深度休眠，会花屏。 这里暂时关闭休眠。
	arch_set_sleep_mode(ARCH_SLEEP_OFF);
	epd_wait_hnd = app_easy_timer(40, epd_wait_timer);
}

/**
 * 绘制时钟界面
 * 
 * @param flags 显示控制标志
 *             bit0-1: 更新模式（快速/正常）
 *             bit2: 是否显示蓝牙图标
 * 
 * 显示内容包括：
 * - 电池电量图标
 * - 蓝牙连接状态图标（可选）
 * - 大字号时间显示
 * - 公历日期和星期
 * - 农历日期
 * - 节气和节日信息
 */
/****************************************************************************************/
/* 图片模式：网页按“逻辑画面”212x104 行优先推 128 字节/页，直接由固件搬进显存。
 * 包格式 [0xA4][页号][最多 128 字节]，位约定同 draw_pixel：bit=1 白、bit=0 黑
 *
 * 【必须做坐标变换，不能 memcpy】
 * fb_bw 是“面板原生”坐标：scr_w=104 宽、scr_h=212 高、line_bytes=13，而且逻辑坐标
 * 要经 scr_mode(ROTATE_3) 映射：nx = y, ny = scr_h-1-x。网页发来的是逻辑行优先
 * （27 字节/行 × 104 行 = 2808 字节），两者既不转置也不同长——早期直接 memcpy 进
 * fb_bw，画面上就是满屏竖条纹乱码（实测照片见 图片通道_乱码原因与修复.png）。
 * 所以这里逐位搬运，映射与 draw_pixel() 完全一致。
 */
int pic_mode = 0;		/* 1 = 处于图片模式，时钟定时刷新不再覆盖画面 */
int pic_pages = 0;		/* 已接收页数，供网页显示进度 */

/* 逻辑像素（网页坐标：x 向右 0..211，y 向下 0..103）写进面板原生显存 */
static void fb_put_pixel(int x, int y, int white)
{
	int nx, ny, bp;
	u8 bm;
	int rmode = scr_mode&0x03;

	if(rmode==0){
		nx = x; ny = y;
	}else if(rmode==1){
		nx = scr_w-1-y; ny = x;
	}else if(rmode==2){
		nx = scr_w-1-x; ny = scr_h-1-y;
	}else{
		nx = y; ny = scr_h-1-x;
	}
	if(scr_mode&MIRROR_H){
		nx += scr_padding;
	}

	bp = ny*line_bytes+(nx>>3);
	bm = 0x80>>(nx&7);

	if(white){
		fb_bw[bp] |=  bm;
	}else{
		fb_bw[bp] &= ~bm;
	}
}

static void pic_show(void)
{
	epd_update_mode(UPDATE_FULL);
	if(scr_mode&EPD_BWR) memset(fb_rr, 0x00, scr_h*line_bytes);
	epd_init();
	epd_screen_update();
	epd_update();
	arch_set_sleep_mode(ARCH_SLEEP_OFF);
	epd_wait_hnd = app_easy_timer(40, epd_wait_timer);
}

int pic_handle(u8 *buf, int len)
{
	LAYOUT *lt = &layouts[current_layout];
	int lw = lt->xres;			/* 逻辑宽 212 */
	int lh = lt->yres;			/* 逻辑高 104 */
	int lbytes = (lw+7)>>3;		/* 逻辑行字节 27 */
	int total = lbytes*lh;		/* 逻辑总量 2808（不能再用 scr_h*line_bytes=2756） */
	int off = buf[1]*128;
	int n = len-2;
	int i;

	if(n > 128)
		n = 128;
	if(off >= total || n <= 0)
		return -1;
	if(off+n > total)
		n = total-off;

	if(buf[1]==0){
		memset(fb_bw, 0xff, scr_h*line_bytes);	/* 新图从白底开始（物理长度 2756） */
		pic_pages = 0;
	}
	/* 收到第一页就进入图片模式，避免上传途中被整分定时器重画擦掉 */
	pic_mode = 1;

	/* 一页 128 字节不落在 27 字节的整行边界上，所以按字节算逻辑坐标 */
	for(i=0; i<n; i++){
		int lo = off+i;
		int y  = lo / lbytes;
		int x  = (lo % lbytes)*8;
		u8  v  = buf[2+i];
		int k;

		for(k=0; k<8; k++){
			if(x+k >= lw)
				break;
			fb_put_pixel(x+k, y, (v & (0x80>>k)) != 0);
		}
	}
	pic_pages = buf[1]+1;

	if(off+n >= total){
		epd_hw_open();
		pic_show();
	}

	return 0;
}

void clock_draw(int flags)
{
	char tbuf[96];
	LAYOUT *lt = &layouts[current_layout];

	if(ota_state){
		return;
	}

	/* 图片模式下画面归用户所有，定时刷新不再覆盖 */
	if(pic_mode){
		return;
	}

	/* 上一帧还没刷完 → 挂起（记住 flags），等 epd_wait_timer 收尾后再画。
	 * 直接覆盖 epd_wait_hnd 会让两条等待链并行，屏幕花屏。 */
	if(epd_drawing()){
		draw_pending = DRAW_PEND_CLOCK;
		draw_pending_flags = flags;
		return;
	}

	epd_hw_open();

	epd_update_mode(flags&3);

	memset(fb_bw, 0xff, scr_h*line_bytes);
	if(scr_mode&EPD_BWR) memset(fb_rr, 0x00, scr_h*line_bytes);

	/* ===== 三行版式（照参考样张量测）=====
	 * 顶行 墨迹 y13..25 : YYYY-MM-DD 星期X 27℃ + 电池
	 * 中间 墨迹 y31..71 : 超大时间 HH:MM（Arial Black 40px）
	 * 底行 墨迹 y79..91 : 干支生肖年 + 农历 + N天后节气
	 * 三行均整行居中
	 */

	/* --- 顶行：日期 + 星期 + 温度 + 电池，作为一组居中 --- */
	select_font(lt->font_char);
	sprintf(tbuf, "%04d-%02d-%02d 星期%s %d℃",
			year, month+1, date+1, wday_str[wday], tempreture);
	{
		int tw = text_width(tbuf);
		int total = tw + 6 + 14;		/* 文字 + 间隙 + 电池图标(12+2) */
		int x0 = (lt->xres - total)/2;

		if(x0 < 0)
			x0 = 0;
		draw_text(x0, lt->y[0], tbuf, BLACK);
		draw_batt(x0 + tw + 6, lt->y[0] + 3);
	}

	/* --- 中间：超大时间 ---
	 * 24 制：71px 满宽居中（advance 207，墨迹 200，左右 8/4px）。
	 * 12 制：右侧要放「上午/下午/晚上」，71px 的 5 个字占 200px 已无空隙，
	 *       所以改用 62px 字库（5 字 advance 180）+ 右侧 14px 角标。 */
	if(h24_format){
		select_font(lt->font_dseg);
		sprintf(tbuf, "%02d:%02d", hour, minute);
		draw_text_center(0, lt->xres, lt->y[3], tbuf, BLACK);
	}else{
		const char *ap = (hour < 12) ? "上午" : (hour < 18) ? "下午" : "晚上";
		int hh = hour % 12;
		int twb, lw, gap, x;

		if(hh == 0)
			hh = 12;			/* 0 点与 12 点都显示 12 */

		select_font(lt->font_dseg12);
		sprintf(tbuf, "%d:%02d", hh, minute);
		twb = text_width(tbuf);

		select_font(lt->font_label);
		lw = text_width((char*)ap);

		/* 字宽随版式变：212 屏 62px+14px 需 208，250 屏 72px+16px 需 249，间隙只能让 */
		gap = (twb + 6 + lw <= lt->xres) ? 6 : 2;
		x = (lt->xres - (twb + gap + lw))/2;
		if(x < 0)
			x = 0;

		select_font(lt->font_dseg12);
		draw_text(x, lt->y[5], tbuf, BLACK);
		select_font(lt->font_label);
		draw_text(x + twb + gap, lt->y[7], (char*)ap, BLACK);
	}

	/* --- 底行：乙巳蛇年四月初四  4天后立夏 --- */
	select_font(lt->font_char);
	{
		char lbuf[32];
		int ly = 2020 + l_year;			/* 农历年，lunar_year_info[0] = 2020 */
		int g = (ly - 4) % 10;			/* 公元4年为甲子年 */
		int z = (ly - 4) % 12;
		int days, jq;

		if(g < 0) g += 10;
		if(z < 0) z += 12;

		ldate_str(lbuf);
		jq = jieqi_next(&days);
		sprintf(tbuf, "%s%s%s年%s  %d天后%s",
				gan_name[g], zhi_name[z], sheng_name[z], lbuf, days, jieqi_name[jq]);
		draw_text_center(0, lt->xres, lt->y[4], tbuf, BLACK);
	}

	// 墨水屏更新显示
	epd_init();
	epd_screen_update();
	epd_update();
	// 更新时如果深度休眠，会花屏。 这里暂时关闭休眠。
	arch_set_sleep_mode(ARCH_SLEEP_OFF);
	epd_wait_hnd = app_easy_timer(40, epd_wait_timer);
}


/****************************************************************************************/


/**
 * 控制点写入指示处理函数
 * 
 * @param msgid 消息ID
 * @param param 写入参数
 * @param dest_id 目标任务ID
 * @param src_id 源任务ID
 * 
 * 处理通过BLE接收到的控制命令
 */
void user_svc1_ctrl_wr_ind_handler(ke_msg_id_t const msgid, 
                                  struct custs1_val_write_ind const *param, 
                                  ke_task_id_t const dest_id, 
                                  ke_task_id_t const src_id)
{
    // 打印接收到的控制命令
    printk("Control Point: %02x\n", param->value[0]);

    /* 0x01：呼出配对页（二维码页）并占住画面，时钟定时刷新不再覆盖，
     *       同时进入「配对页模式」：保持广播 + 每 30 秒重刷一次二维码，
     *       直到下一次对时(0x91)、显示图片(0xA4) 或收到 0x02 才恢复时钟 */
    if(param->value[0]==0x01){
        evt_log(0x01, 0x01);	/* 事件日志：收到「显示配对页」 */
        pic_mode  = 1;
        pair_mode = 1;
        QR_draw();
        /* 只有「没连着」时才需要启动广播。
         * 连着的时候 GAPM 不接受 GAPM_START_ADVERTISE，发了会被拒 →
         * undirect_complete(status!=0) → 又重发 → ke_msg 死循环把 GAPM 堵死，
         * 之后断开连接就再也广播不出去。这就是「点配对页→断开→搜不到」的根因。 */
        if(app_connection_idx == -1)
            user_app_adv_start();
        qr_timer_start();		/* 5 分钟一轮重刷二维码 */
        adv_drive_start();		/* 每 15 秒确认广播还活着，掉线自动拉起 */
    }else if(param->value[0]==0x02){
        pic_mode  = 0;
        leave_pair_mode();		/* 停 qr_timer + adv_drive */
        clock_draw(DRAW_BT|UPDATE_FAST);
    }
}

/**
 * 长值特征写入指示处理函数
 * 
 * @param msgid 消息ID
 * @param param 写入参数
 * @param dest_id 目标任务ID
 * @param src_id 源任务ID
 * 
 * 处理命令：
 * - 0x91: 时钟设置命令
 * - 0xA0及以上: OTA升级相关命令
 */
void user_svc1_long_val_wr_ind_handler(ke_msg_id_t const msgid, 
                                      struct custs1_val_write_ind const *param, 
                                      ke_task_id_t const dest_id, 
                                      ke_task_id_t const src_id)
{
	if(param->value[0]==0x91){
		/* 对时包必须满 12 字节（opcode + 11 项），短包直接丢弃，
		 * 否则 clock_set() 会读到未写入的垃圾值 */
		if(param->length < 12){
			printk("Clock set: short packet %d\n", param->length);
			return;
		}
		// 设置时钟
		clock_set((uint8_t*)param->value);
		// 退出图片模式/配对页模式，恢复时钟显示
		pic_mode = 0;
		leave_pair_mode();
		// 更新显示（带蓝牙图标，快速更新模式）
		clock_draw(DRAW_BT|UPDATE_FAST);
		// 打印当前时间信息
		clock_print();
	}else if(param->value[0]==0x90){
		//修改24-12小时制
		h24_format = !h24_format;
		/* 图片模式下周期刷新被暂停，不退出这个模式的话切了也看不见任何变化 */
		pic_mode = 0;
		leave_pair_mode();
		clock_draw(DRAW_BT|UPDATE_FAST);
	}else if(param->value[0]==0x92){
		int diff_sec;
		diff_sec  = param->value[1];
		diff_sec |= param->value[2]<<8;
		diff_sec  = (diff_sec<<16)>>16;
		printk("Calibration: %02x\n", diff_sec);
		clock_fixup_set(diff_sec, cal_minute);
		cal_minute = 0;
	}else if(param->value[0]==0xa4 && param->length > 2){
		/* 图片分页数据。
		 * ★ 必须带 length>2 的判断 ★
		 * 0xa4 同时是 OTA 的「传输结束」命令（单字节，length==1）。
		 * 早先这里只判 value[0]==0xa4 就吃掉，OTA 的结束命令永远到不了
		 * ota_handle()，于是 ota_state 卡在非 0：
		 *   - clock_draw() 里 `if(ota_state) return;` → 时钟永远不刷新
		 *   - arch_set_sleep_mode(ARCH_SLEEP_OFF) 永远生效 → 功耗暴增
		 * 图片包最小也有 2+1=3 字节（末页最短 66 字节），所以 >2 不会误伤。
		 * 2026-12-13 静态审查发现。 */
		leave_pair_mode();		/* 画面归图片所有，别再周期刷二维码 */
		pic_handle((u8*)param->value, param->length);
	}else if(param->value[0]>=0xa0){
		// 处理OTA升级命令（含 0xa4 = 传输结束）
		if(param->value[0]==0xa0){
			/* OTA 期间别让二维码定时器抢屏幕（每 5 分钟一次全刷会拖慢
			 * BLE 分页写入），也把广播驱动停掉省点事 */
			leave_pair_mode();
			pic_mode = 0;
		}
		ota_handle((u8*)param->value);
    }
}

/**
 * 长值特征属性信息请求处理函数
 * 
 * @param msgid 消息ID
 * @param param 请求参数
 * @param dest_id 目标任务ID
 * @param src_id 源任务ID
 * 
 * 响应BLE客户端的属性信息请求
 */
void user_svc1_long_val_att_info_req_handler(ke_msg_id_t const msgid, 
                                            struct custs1_att_info_req const *param, 
                                            ke_task_id_t const dest_id, 
                                            ke_task_id_t const src_id)
{
    // 分配响应消息内存
    struct custs1_att_info_rsp *rsp = KE_MSG_ALLOC(CUSTS1_ATT_INFO_RSP, 
                                                   src_id, 
                                                   dest_id, 
                                                   custs1_att_info_rsp);
    // 设置连接索引
    rsp->conidx  = app_env[param->conidx].conidx;
    // 设置属性索引
    rsp->att_idx = param->att_idx;
    // 设置长度为0
    rsp->length  = 0;
    // 设置状态为无错误
    rsp->status  = ATT_ERR_NO_ERROR;

    // 发送响应消息
    KE_MSG_SEND(rsp);
}

void user_svc1_rest_att_info_req_handler(ke_msg_id_t const msgid,
                                            struct custs1_att_info_req const *param,
                                            ke_task_id_t const dest_id,
                                            ke_task_id_t const src_id)
{
    struct custs1_att_info_rsp *rsp = KE_MSG_ALLOC(CUSTS1_ATT_INFO_RSP,
                                                   src_id,
                                                   dest_id,
                                                   custs1_att_info_rsp);
    // Provide the connection index.
    rsp->conidx  = app_env[param->conidx].conidx;
    // Provide the attribute index.
    rsp->att_idx = param->att_idx;
    // Force current length to zero.
    rsp->length  = 0;
    // Provide the ATT error code.
    rsp->status  = ATT_ERR_WRITE_NOT_PERMITTED;

    KE_MSG_SEND(rsp);
}

