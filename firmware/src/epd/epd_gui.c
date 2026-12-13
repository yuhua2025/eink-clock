

#include "epd.h"


/******************************************************************************/


// FB参数
int fb_w;
int fb_h;

// FB_SIZE = 最大面板的物理字节数：122x250（line_bytes 16）→ 250*16 = 4000
// 104x212 只用 2756，多出来的不用，够大即可
#define FB_SIZE 4000
u8 fb_bw[FB_SIZE];
#if EPD_SUPPORT_BWR
u8 fb_rr[FB_SIZE];
#else
// 本工程两块面板都是黑白屏，第二缓冲（红）不占 RAM：省 4KB 给字库
// 所有写入点均已用 scr_mode&EPD_BWR 保护，见 draw_pixel / epd_screen_update / clock_draw
u8 fb_rr[8];
#endif

/******************************************************************************/


void draw_pixel(int x, int y, int color)
{
	int nx, ny;
	int rmode = scr_mode&0x03;
	
	if(rmode==0){
		nx = x;
		ny = y;
	}else if(rmode==1){
		nx = scr_w-1-y;
		ny = x;
	}else if(rmode==2){
		nx = scr_w-1-x;
		ny = scr_h-1-y;
	}else if(rmode==3){
		nx = y;
		ny = scr_h-1-x;
	}
	if(scr_mode&MIRROR_H){
		nx += scr_padding;
	}

	int byte_pos = ny*line_bytes+(nx>>3);
	int bit_mask = 0x80>>(nx&7);

	if(color!=WHITE){
		fb_bw[byte_pos] &= ~bit_mask;
	}
	if(scr_mode&EPD_BWR && color==RED){
		fb_rr[byte_pos] |=  bit_mask;
	}
}


void draw_hline(int y, int x1, int x2, int color)
{
	int x;
	if(x1>x2){
		x = x1;
		x1 = x2;
		x2 = x;
	}
	
	for(x=x1; x<=x2; x+=1){
		draw_pixel(x, y, color);
	}
}


void draw_vline(int x, int y1, int y2, int color)
{
	int y;
	if(y1>y2){
		x = y1;
		y1 = y2;
		y2 = x;
	}
	
	for(y=y1; y<=y2; y+=1){
		draw_pixel(x, y, color);
	}
}


void draw_rect(int x1, int y1, int x2, int y2, int color)
{
	draw_hline(y1, x1, x2, color);
	draw_hline(y2, x1, x2, color);
	draw_vline(x1, y1, y2, color);
	draw_vline(x2, y1, y2, color);
}


void draw_box(int x1, int y1, int x2, int y2, int color)
{
	int y;
	
	for(y=y1; y<=y2; y++){
		draw_hline(y, x1, x2, color);
	}
}



/**
 * 绘制二维码到墨水屏
 *
 * @param start_x   绘制起始X位置
 * @param start_y   绘制起始Y位置
 * @param pix_size  每个二维码像素点的宽高（单位像素）
 * @param img       二维码C数组，尺寸31x4，每行4字节
 */
void draw_qr_code(
    int start_x,
    int start_y,
    int pix_size,
    const unsigned char img[31][4]
) {
    for (int y = 0; y < 31; y++) {
        for (int x = 0; x < 31; x++) {

            int byte_idx = x / 8;       // 每4字节一行，8bit一个字节
            int bit_idx = 7 - (x % 8);  // 图像从高位到低位存储
            int bit = (img[y][byte_idx] >> bit_idx) & 1;
            int color = (bit == 0) ? WHITE : BLACK;

            // 放大绘制
            int x1 = start_x + x * pix_size;
            int y1 = start_y + y * pix_size;
            int x2 = x1 + pix_size - 1;
            int y2 = y1 + pix_size - 1;

            draw_box(x1, y1, x2, y2, color);
        }
    }
}

/******************************************************************************/


#include "sfont.h"
#include "font_bigtime.h"
#include "font_bigtime62.h"
#include "font_label14.h"
#include "font_small16.h"
#include "font_bigtime84.h"
#include "font_label16.h"

// 本工程支持两种面板，各用四套字：
//   104x212（逻辑 212x104）：sfont 14px / 71px(24制) / 62px(12制) / 角标 14px
//   122x250（逻辑 250x122）：F_SMALL16 16px / 84px(24制) / 72px(12制) / 角标 16px
// 两套字号按 250/212 = 1.18 等比设计，保证两种屏上物理观感一致
const u8 *font_list[8] = {
	sfont,          // 0 小字 14px（中文/数字/ASCII/℃）
	F_BIGTIME,      // 1 超大时间 71px（24 小时制）
	F_BIGTIME62,    // 2 大时间 62px（12 小时制，留右侧放角标）
	F_LABEL14,      // 3 角标 14px：上午/下午/晚上
	F_SMALL16,      // 4 小字 16px（122x250 屏）
	F_BIGTIME84,    // 5 超大时间 84px（24 制，122x250 屏）
	F_BIGTIME,      // 6 71px（12 制，122x250 屏：84px 加角标会顶出 250 宽）
	F_LABEL16,      // 7 角标 16px（122x250 屏）
};

const u8 *current_font = (u8*)sfont;

int select_font(int id)
{
	if(id < 0 || id >= 8)
		id = 0;

	current_font = font_list[id];
	return 0;
}


static const u8 *find_font(const u8 *font, int ucs)
{
	int total = *(u16*)font;
	int i;

	for(i=0; i<total; i++){
		if(*(u16*)(font+2+i*4+0)==ucs){
			int offset = *(u16*)(font+2+i*4+2);
			//printk("  %04x at %04x\n", ucs, offset);
			return font+offset;
		}
	}

	return NULL;
}


int fb_draw_font_info(int x, int y, const u8 *font_data, int color)
{
	int r, c;

	int ft_adv = font_data[0];
	int ft_bw = font_data[1];
	int ft_bh = font_data[2];
	int ft_bx = (signed char)font_data[3];
	int ft_by = (signed char)font_data[4];
	int ft_lsize = (ft_bw+7)/8;
	font_data += 5;

	x += ft_bx;
	y += ft_by;

	for (r=0; r<ft_bh; r++) {
		for (c=0; c<ft_bw; c++) {
			int b = font_data[c>>3];
			int mask = 0x80>>(c%8);
			if(b&mask){
				draw_pixel(x+c, y, color);
			}
			mask >>= 1;
		}
		font_data += ft_lsize;
		y += 1;
	}

	return ft_adv;
}


/* 缺字探针：最近一个没找到的字形（0 = 没缺过）。
   原来这里用 printf 打印，会把 newlib 整套 stdio（__sf 312 字节等）拉进链接，
   RAM 本来就只差几十字节，改成记变量，J-Link 读一下就能看。 */
volatile u16 g_font_miss = 0;

int fb_draw_font(int x, int y, int ucs, int color)
{
	const u8 *font_data = find_font(current_font, ucs);
	if(font_data==NULL){
		g_font_miss = (u16)ucs;
		return -1;
	}

	return fb_draw_font_info(x, y, font_data, color);
}


static int utf8_to_ucs(char **ustr)
{
	u8 *str = (u8*)*ustr;
	int ucs = 0;

	if(*str==0){
		return 0;
	}else if(*str<0x80){
		*ustr = (char*)str+1;
		return *str;
	}else if(*str<0xe0){
		ucs = ((str[0]&0x1f)<<6) | (str[1]&0x3f);
		*ustr = (char*)str+2;
		return ucs;
	}else{
		ucs = ((str[0]&0x0f)<<12) | ((str[1]&0x3f)<<6) | (str[2]&0x3f);
		*ustr = (char*)str+3;
		return ucs;
	}
}


void draw_text(int x, int y, char *str, int color)
{
	int ch;

	while(1){
		ch = utf8_to_ucs(&str);
		if(ch==0)
			break;
		x += fb_draw_font(x, y, ch, color);
	}
}


/* 当前字体下字符串的像素宽度（逐字累加 advance） */
int text_width(char *str)
{
	int ch, w = 0;
	char *p = str;

	while(1){
		ch = utf8_to_ucs(&p);
		if(ch==0)
			break;
		const u8 *fd = find_font(current_font, ch);
		if(fd){
			w += fd[0];
		}
	}

	return w;
}

/* 在 [x0, x0+w) 范围内水平居中绘制 */
void draw_text_center(int x0, int w, int y, char *str, int color)
{
	int tw = text_width(str);
	draw_text(x0 + (w - tw)/2, y, str, color);
}

/* 以 xr 为右边界（不含）右对齐绘制 */
void draw_text_right(int xr, int y, char *str, int color)
{
	int tw = text_width(str);
	draw_text(xr - tw, y, str, color);
}


/******************************************************************************/
#if 0
char *wday_str[] = {
	"一",
	"二",
	"三",
	"四",
	"五",
	"六",
	"日",
};


static int wday = 0;
void fb_test(void)
{
	memset(fb_bw, 0xff, scr_h*line_bytes);
	if(scr_mode&EPD_BWR){
		memset(fb_rr, 0x00, scr_h*line_bytes);
	}

	draw_rect(0, 0, fb_w-1, fb_h-1, BLACK);
	draw_rect(1, 1, fb_w-2, fb_h-2, BLACK);

#if 0
	for(int i=0; i<3; i++){
		int x = 8+i*38;
		int y = 30;
		draw_rect(x, y, x+29, y+29, BLACK);
		//draw_rect(x+1, y+1, x+29-1, y+29-1, BLACK);
		draw_box(x+2, y+2, x+29-2, y+29-2, i);
	}
#endif

	select_font(0);

	char tbuf[64];
	sprintk(tbuf, "%4d年%2d月%2d日 星期%s", 2025, 4, 29, wday_str[wday]);
	draw_text(15, 85, tbuf, BLACK);
	
	wday += 1;
	if(wday==7)
		wday = 0;

	select_font(1);
	sprintk(tbuf, "%02d:%02d", 2+wday, 30+wday);
	draw_text(12, 20, tbuf, BLACK);

	epd_screen_update();
}
#endif

/******************************************************************************/



