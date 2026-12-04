#include "testpat.h"
#include "video.h"
#include "frt.h"

int line_owner(const split_params *p, int y)
{
    if (p->mode == SPLIT_BAND)
        return y < (int)p->band ? CPU_MASTER : CPU_SLAVE;
    u32 period = p->il_m + p->il_s;
    return ((u32)y % period) < p->il_m ? CPU_MASTER : CPU_SLAVE;
}

static int line_weight(u32 profile, int y)
{
    if (profile == 1)
        return y >= IMG_H / 2 ? 4 : 1;
    if (profile == 2)
        return y < IMG_H / 2 ? 4 : 1;
    return 1;
}

/* ---- K5..K12 ------------------------------------------------------------ */

static int is_solo(u32 kind)
{
    return kind >= TP_SOLO32 && kind <= TP_DMAFILL;
}

/* 32X VDP auto fill (ares md/m32x/vdp.cpp M32X::VDP::fill and io-internal.cpp,
 * register addresses as d32xr 32x.h:67-69, FEN = FBCTL bit 1 as 32x.h:92):
 *   FILLEN = words - 1 (8 bits: up to 256 words), FILADR = word address,
 *   writing FILDAT starts the fill; only the low 8 bits of the address count
 *   up, so one fill stays inside a 256-word block. FEN = 1 while it runs; the
 *   SH2 must not touch the frame buffer then. The image starts at word 0x100
 *   and is 32000 words = 125 blocks of 256. */
#define MARS_VDP_FILLEN  MARS_REG16(0x104)
#define MARS_VDP_FILADR  MARS_REG16(0x106)
#define MARS_VDP_FILDAT  MARS_REG16(0x108)
#define MARS_VDP_FEN     0x0002

static void vdp_fill_image(u8 c)
{
    for (u32 b = 0; b < IMG_W * IMG_H / 512; b++) {
        while (MARS_VDP_FBCTL & MARS_VDP_FEN) ;
        MARS_VDP_FILLEN = 255;
        MARS_VDP_FILADR = (u16)((IMG_BYTE >> 1) + b * 256);
        MARS_VDP_FILDAT = (u16)(c << 8 | c);
    }
    while (MARS_VDP_FBCTL & MARS_VDP_FEN) ;
}

/* SH7604 DMAC channel 0 (the master's own; the slave's channel 1 feeds the
 * PWM). CHCR: DM bits 15-14, SM 13-12, TS 11-10 (10 = long), AR bit 9
 * (auto request), TB bit 4 (0 = cycle steal), TE bit 1, DE bit 0
 * (same layout as the 0x18E5 explained in d32xr marssound.c:1211). */
#define SH2_DMA_SAR0   (*(volatile u32 *)0xFFFFFF80)
#define SH2_DMA_DAR0   (*(volatile u32 *)0xFFFFFF84)
#define SH2_DMA_TCR0   (*(volatile u32 *)0xFFFFFF88)
#define SH2_DMA_CHCR0  (*(volatile u32 *)0xFFFFFF8C)
#define SH2_DMA_DRCR0  (*(volatile u8 *)0xFFFFFE71)
#define CHCR_COPY      0x5A01   /* dest +, src +, long, auto request, enable */
#define CHCR_FILL      0x4A01   /* dest +, src fixed, long, auto request, enable */
#define WORK_LOOPS     20000

static u32 dma_src[IMG_W * IMG_H / 4];      /* K8 source image (SDRAM) */
static u32 dma_fill_word;
static u32 work_dma, work_base;

void testpat_dma_work(u32 *wd, u32 *wb)
{
    *wd = work_dma;
    *wb = work_base;
}

/* register-only loop: no memory access once the code is in the cache */
static u32 __attribute__((noipa)) cpu_work(u32 a)   /* noipa: no reuse of the first call */
{
    for (u32 i = 0; i < WORK_LOOPS; i++)
        a = a * 3 + i;
    return a;
}

static volatile u32 work_sink;

/* returns the DMA time (FRT ticks, start to TE) */
static u32 dma_image(int copy, u32 c)
{
    static int src_ready;
    u16 t0 = frt_read();
    work_sink = cpu_work(c);
    work_base = (u16)(frt_read() - t0);

    if (copy && !src_ready) {           /* source: diagonal stripes, once */
        volatile u8 *s = (volatile u8 *)CACHE_THROUGH(dma_src);
        for (int y = 0; y < IMG_H; y++)
            for (int x = 0; x < IMG_W; x++)
                s[y * IMG_W + x] = (u8)(PAL_MASTER + ((x + y) & 31));
        src_ready = 1;
    }
    *(volatile u32 *)CACHE_THROUGH(&dma_fill_word) = c * 0x01010101u;
    SH2_DMA_DMAOR = 1;
    SH2_DMA_CHCR0 = 0;
    SH2_DMA_DRCR0 = 0;
    SH2_DMA_SAR0 = (u32)CACHE_THROUGH(copy ? (void *)dma_src : (void *)&dma_fill_word);
    SH2_DMA_DAR0 = (u32)(IMG_LINE(0));
    SH2_DMA_TCR0 = IMG_W * IMG_H / 4;
    t0 = frt_read();
    SH2_DMA_CHCR0 = copy ? CHCR_COPY : CHCR_FILL;
    work_sink = cpu_work(c);
    work_dma = (u16)(frt_read() - t0);
    while (!(SH2_DMA_CHCR0 & 2)) ;
    u32 dt = (u16)(frt_read() - t0);
    SH2_DMA_CHCR0 = 0;
    return dt;
}

/* CCR (0xFFFFFE92): CP 0x10, TW 0x08, CE 0x01 (sh/start.s CacheControl).
 * TW: two ways stay cache, the other two become 2 KB RAM at 0xC0000000.
 * Each CPU has its own cache and its own on-chip RAM. */
#define SH2_CCR        (*(volatile u8 *)0xFFFFFE92)
#define ONCHIP_RAM     ((u8 *)0xC0000000)
static u32 cache_onchip[2][4];      /* per CPU, separate 16-byte lines */

static void cache_mode(int cpu, int onchip)
{
    if (cache_onchip[cpu][0] == (u32)onchip)
        return;
    SH2_CCR = 0x10;                         /* purge, cache off */
    SH2_CCR = onchip ? 0x09 : 0x01;         /* (TW +) CE */
    cache_onchip[cpu][0] = (u32)onchip;
}

static u8 line_sd[IMG_W] __attribute__((aligned(16)));
static u8 line_sd_s[IMG_W] __attribute__((aligned(16)));

static void pixel_line(int cpu, volatile u32 *d, u32 base, u32 v, u32 kind)
{
    if (kind == TP_PIX8) {
        volatile u8 *b = (volatile u8 *)d;
        for (int x = 0; x < IMG_W; x++)
            b[x] = (u8)(base + ((x + v) & 31));
        return;
    }
    u8 *buf = kind == TP_PIXOC ? ONCHIP_RAM : (cpu == CPU_MASTER ? line_sd : line_sd_s);
    for (int x = 0; x < IMG_W; x++)
        buf[x] = (u8)(base + ((x + v) & 31));
    const u32 *w = (const u32 *)buf;
    for (int i = 0; i < IMG_W / 4; i++)
        d[i] = w[i];
}

static u32 render_solo(const split_params *p)
{
    u32 total = 0;
    for (u32 k = 0; k < p->work; k++) {
        u32 c = (p->kind == TP_SLAVE32 ? PAL_SLAVE : PAL_MASTER) + ((p->phase + k) & 31);
        u32 w = c * 0x01010101u;
        if (p->kind == TP_DMACOPY || p->kind == TP_DMAFILL) {
            total += dma_image(p->kind == TP_DMACOPY, c);   /* DMA time only */
            continue;
        }
        u16 prev = frt_read();
        if (p->kind == TP_VDPFILL) {
            vdp_fill_image((u8)c);
        } else {
            for (int y = 0; y < IMG_H; y++) {
                volatile u32 *d = (volatile u32 *)IMG_LINE(y);
                if (p->kind == TP_SOLO32 || p->kind == TP_SLAVE32) {
                    for (int i = 0; i < IMG_W / 4; i++)
                        d[i] = w;
                } else {
                    for (int i = 0; i < IMG_W / 32; i++, d += 8) {
                        d[0] = w; d[1] = w; d[2] = w; d[3] = w;
                        d[4] = w; d[5] = w; d[6] = w; d[7] = w;
                    }
                }
            }
        }
        total += (u16)(frt_read() - prev);
    }
    return total;
}

u32 testpat_render(int cpu, const split_params *p)
{
    u32 base = cpu == CPU_MASTER ? PAL_MASTER : PAL_SLAVE;
    u32 total = 0;

    cache_mode(cpu, p->kind == TP_PIXOC);
    if (is_solo(p->kind))
        return cpu == CPU_MASTER ? render_solo(p) : 0;
    if (p->kind == TP_SLAVE32)
        return cpu == CPU_SLAVE ? render_solo(p) : 0;

    u16 prev = frt_read();
    for (int y = 0; y < IMG_H; y++) {
        if (line_owner(p, y) != cpu)
            continue;
        volatile u32 *d = (volatile u32 *)IMG_LINE(y);
        int passes = (int)p->work * line_weight(p->profile, y);
        for (int k = 0; k < passes; k++) {
            u32 v = (u32)y + p->phase + (u32)k;
            if (p->kind >= TP_PIX8) {
                pixel_line(cpu, d, base, v, p->kind);
            } else if (p->kind == TP_PATTERN) {
                /* diagonal stripes, 32 colours per CPU */
                for (int x = 0; x < IMG_W; x += 4) {
                    u32 c0 = base + ((x + v) & 31);
                    u32 c1 = base + ((x + 1 + v) & 31);
                    u32 c2 = base + ((x + 2 + v) & 31);
                    u32 c3 = base + ((x + 3 + v) & 31);
                    d[x >> 2] = (c0 << 24) | (c1 << 16) | (c2 << 8) | c3;
                }
            } else {
                u32 c = base + (v & 31);
                u32 w = c * 0x01010101u;
                if (p->kind == TP_FILL32) {
                    for (int i = 0; i < IMG_W / 4; i++)
                        d[i] = w;
                } else if (p->kind == TP_FILL32U) {
                    volatile u32 *q = d;
                    for (int i = 0; i < IMG_W / 32; i++, q += 8) {
                        q[0] = w; q[1] = w; q[2] = w; q[3] = w;
                        q[4] = w; q[5] = w; q[6] = w; q[7] = w;
                    }
                } else if (p->kind == TP_FILL16) {
                    volatile u16 *h = (volatile u16 *)d;
                    u16 hw = (u16)w;
                    for (int i = 0; i < IMG_W / 2; i++)
                        h[i] = hw;
                } else {
                    volatile u8 *b = (volatile u8 *)d;
                    for (int i = 0; i < IMG_W; i++)
                        b[i] = (u8)c;
                }
            }
        }
        u16 now = frt_read();
        total += (u16)(now - prev);
        prev = now;
    }
    u16 now = frt_read();
    return total + (u16)(now - prev);
}
