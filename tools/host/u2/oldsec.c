static const u16 *afd;                  /* afilldiv (in the work area) */
/* the job (written by the master before split_post) */
static const vctx *job_c[2];
static const u8 *job_bg;                /* the gaps: from this picture */
static u32 job_clear;                   /* or this colour + 1 (0: none) */
static u32 job_kind;                    /* 0 fill units, 1 objects */
static void (*unit_p)(u32 u, u32 cpu);

/* The fill of a unit (4 rows) goes near to far: the unit's polygons are
 * taken last first, and each row keeps the x ranges already drawn
 * (cov: sorted, apart). A polygon's row writes only the pixels left out
 * so far; at the end the pixels left get the background (U2A
 * vid_clearbg) or the clear colour (U2E vid_clear255). Each polygon's
 * row is one x range (flat: drawfill_nrm, gouraud: drawfill_grd writes
 * every pixel left..right once), so every pixel gets the value of the
 * last polygon over it, as the original's drawing in order over the
 * cleared screen. Too many polygons or ranges for the unit's tables: the
 * unit is done in order instead (background, then every polygon). */
#define COV_N  48               /* ranges a row */
#define RECS_N 256              /* polygons a unit */
typedef struct {
    s16 n, full;
    s16 s[COV_N], e[COV_N];
} cov_row;
typedef struct {
    const u16 *rec[RECS_N];
    cov_row cov[UNIT_ROWS];
    int ovf;
} unit_work;

/* flat span [a, b] (drawfill_nrm :121-176, a <= b): bytes to a 4-byte
 * boundary, then 32-bit words */
HOTIN void span_flat(volatile u8 *row, int a, int b, u8 c)
{
    volatile u8 *p = row + a, *e = row + b + 1;
    while (((u32)p & 3) && p < e)
        *p++ = c;
    u32 w = c * 0x01010101u;
    while (p + 4 <= e) {
        *(volatile u32 *)p = w;
        p += 4;
    }
    while (p < e)
        *p++ = c;
}

/* the background's bytes [a, b] of the row (U2A) */
HOTIN void span_copy(volatile u8 *row, const u8 *src, int a, int b)
{
    volatile u8 *p = row + a, *e = row + b + 1;
    const u8 *s = src + a;
    while (((u32)p & 3) && p < e)
        *p++ = *s++;
    while (p + 4 <= e) {
        *(volatile u32 *)p = *(const u32 *)s;
        p += 4;
        s += 4;
    }
    while (p < e)
        *p++ = *s++;
}

/* the pixels [xa, xb] of one gouraud row (drawfill_grd :240-522; l, r =
 * edge x, lc, rc colours): the right end pixel (right even), the left end
 * pixel (left odd) and the 2-pixel blocks between, each with the value
 * the original writes there; 1 pixel a write (2026-12-08 hardware, U2E
 * p18diag: 4 pixels a 32-bit write averaged 21730 against 18191) */
HOTIN void row_grd(volatile u8 *row, s16 l, s16 r, u16 lc, u16 rc, int xa, int xb)
{
    s16 ax = r, dx = l;
    u16 bx = lc, cx = rc;
    if (!(ax < dx)) {
        u16 t = bx; bx = cx; cx = t;
        s16 s = ax; ax = dx; dx = s;
    }
    dx--;
    u16 color1 = cx, color2 = bx;
    s16 left = ax, right = dx;
    if (!(right & 1) && right >= xa && right <= xb)
        row[right] = (u8)(color2 >> 8);
    if ((left & 1) && left >= xa && left <= xb)
        row[left] = (u8)(color1 >> 8);
    u16 lefts = (u16)(left + 1) >> 1;
    u16 dxr = (u16)(right - 1) >> 1;
    s16 blocks = (s16)(dxr - lefts + 1);
    if (blocks <= 0)
        return;
    u16 diff = (u16)(color1 - color2);
    s16 adder;
    if ((s16)diff >= 0)
        adder = (s16)(u16)(((u32)diff * afd[blocks]) >> 16);
    else {
        u16 t = (u16)(((u32)(u16)-diff * afd[blocks]) >> 16);
        adder = (s16)(u16)-t;
    }
    int x0 = 2 * lefts, k = 2 * blocks;
    int j0 = xa - x0, j1 = xb - x0;
    if (j0 < 0) j0 = 0;
    if (j1 > k - 1) j1 = k - 1;
    if (j0 > j1)
        return;
    volatile u8 *p = row + x0;
    if (adder >= 128 || adder <= -128) {
        if (adder >= 400 || adder <= -400) {
            /* gouraud1 (:333-389): 1 pixel steps of adder / 2; pixel
             * x0 + j: color2 + (k - 1 - j) d */
            s16 d = adder >> 1;
            u16 v = (u16)(color2 + (u16)((k - 1 - j0) * d));
            for (int j = j0; j <= j1; j++) {
                p[j] = (u8)(v >> 8);
                v = (u16)(v - d);
            }
            return;
        }
    } else if (blocks >= 4) {
        /* gouraud4 (:450-512): 4 pixel steps of adder * 2; the list
         * starts one step before color2 and has blocks / 2 + 1 values
         * (value g: color2 - d4 + (m - 1 - g) d4), pixel x0 + j has
         * value (j + sh) >> 2 */
        s16 d4 = (s16)(adder << 1);
        int m = (blocks >> 1) + 1;
        int sh = (lefts & 1) ? 2 : 0;
        int g = (j0 + sh) >> 2;
        u16 v = (u16)(color2 - d4 + (u16)((m - 1 - g) * d4));
        for (int j = j0; j <= j1; j++) {
            if (j > j0 && !((j + sh) & 3))
                v = (u16)(v - d4);
            p[j] = (u8)(v >> 8);
        }
        return;
    }
    /* gouraud2 (:393-446): 2 pixel steps of adder; pixels x0 + 2b, + 1:
     * color2 + (blocks - 1 - b) adder */
    u16 v = (u16)(color2 + (u16)((blocks - 1 - (j0 >> 1)) * adder));
    for (int j = j0; j <= j1; j++) {
        p[j] = (u8)(v >> 8);
        if (j & 1)
            v = (u16)(v - adder);
    }
}

/* one row's span [a, b] (0..319) of a polygon: its pixels not drawn yet
 * (cv: 0, all), then the span joins the drawn ranges; 0 when the table
 * is full (w->ovf) */
#define SPAN_OUT(xa, xb) do {                                           \
    if (grd)                                                            \
        row_grd(row, l, rr, lcv, rcv, (xa), (xb));                      \
    else                                                                \
        span_flat(row, (xa), (xb), color);                              \
} while (0)

/* one polygon (record r), rows b0..b1-1 only; w: the unit's ranges (0:
 * in order, every pixel) */
HOTIN void fill_poly(const u16 *r, int b0, int b1, unit_work *w)
{
    int n = r[0];
    int grd = r[2];
    const s16 *X = (const s16 *)r + R_HEAD + 1 +
                   (((s16)r[5] - 1) >> UNIT_SH) - ((s16)r[4] >> UNIT_SH);
    const s16 *Y = X + n;
    const u16 *GR = (const u16 *)(Y + n);
    const u16 *SX = (const u16 *)(Y + n) + (grd ? n : 0);
    const s16 *SG = (const s16 *)SX + 2 * n;
    int omax = n - 1;
    int si = r[3], di = r[3];
    s16 cury = (s16)r[4];
    u8 color = (u8)r[1];
    s16 lhig = 0, rhig = 0;
    s32 lx = 0, la = 0, rx = 0, ra = 0;
    u16 lc = 0, lca = 0, rc = 0, rca = 0;
    int y = cury;
    for (;;) {
        if (Y[si] == cury) {            /* left side reload */
            int b;
            u16 h;
            for (;;) {
                b = si - 1;
                if (b < 0) b = omax;
                if ((u16)Y[b] < (u16)Y[si])
                    return;             /* turned upwards: end */
                h = (u16)(Y[b] - Y[si]);
                if (h)
                    break;
                si = b;
            }
            lhig = (s16)h;
            if (grd) {
                lc = GR[si];
                lca = (u16)SG[b];       /* edge b: b .. si */
            }
            lx = (s32)((u32)X[si] << 16 | 0x8000);
            la = (s32)((u32)SX[2 * b] << 16 | SX[2 * b + 1]);
            si = b;
        }
        if (Y[di] == cury) {            /* right side reload */
            int b;
            u16 h;
            for (;;) {
                b = di + 1;
                if (b > omax) b = 0;
                if ((u16)Y[b] < (u16)Y[di])
                    return;
                h = (u16)(Y[b] - Y[di]);
                if (h)
                    break;
                di = b;
            }
            rhig = (s16)h;
            if (grd) {
                rc = GR[di];
                rca = (u16)SG[di];      /* edge di: di .. b */
            }
            rx = (s32)((u32)X[di] << 16 | 0x8000);
            ra = (s32)((u32)SX[2 * di] << 16 | SX[2 * di + 1]);
            di = b;
        }
        s16 cnt = lhig < rhig ? lhig : rhig;
        lhig -= cnt;
        rhig -= cnt;
        cury += cnt;
        if (y >= b1)
            return;
        if (y + cnt <= b0) {            /* above the unit: the same sums */
            lx += (s32)((u32)la * (u32)cnt);
            rx += (s32)((u32)ra * (u32)cnt);
            lc = (u16)(lc + lca * cnt);
            rc = (u16)(rc + rca * cnt);
            y += cnt;
            continue;
        }
        if (y < b0) {
            int k = b0 - y;
            lx += (s32)((u32)la * (u32)k);
            rx += (s32)((u32)ra * (u32)k);
            lc = (u16)(lc + lca * k);
            rc = (u16)(rc + rca * k);
            cnt -= k;
            y = b0;
        }
        volatile u8 *row = visu_fb + (s32)y * 320;
        for (; cnt > 0; cnt--, y++, row += 320) {
            if (y >= b1)
                return;
            lx += la;
            rx += ra;
            lc += lca;
            rc += rca;
            s16 l = (s16)(lx >> 16), rr = (s16)(rx >> 16);
            u16 lcv = lc, rcv = rc;
            if (l == rr)
                continue;
            int a = rr < l ? rr : l, b = (rr < l ? l : rr) - 1;
            if (a < 0) a = 0;
            if (b > 319) b = 319;
            if (a > b)
                continue;
            if (!w) {
                SPAN_OUT(a, b);
                continue;
            }
            cov_row *cv = &w->cov[y - b0];
            if (cv->full)
                continue;
            /* the drawn ranges up to a, the gaps in [a, b], the merge */
            int cn = cv->n, i = 0;
            s16 *S = cv->s, *E = cv->e;
            while (i < cn && E[i] < a - 1)
                i++;
            int j = i, xx = a;
            while (j < cn && S[j] <= b + 1) {
                if (S[j] > xx && xx <= b)
                    SPAN_OUT(xx, S[j] - 1 > b ? b : S[j] - 1);
                if (E[j] + 1 > xx)
                    xx = E[j] + 1;
                j++;
            }
            if (xx <= b)
                SPAN_OUT(xx, b);
            /* ranges i..j-1 touch or overlap [a, b]: one range */
            int ns = a, ne = b;
            if (j > i) {
                if (S[i] < ns) ns = S[i];
                if (E[j - 1] > ne) ne = E[j - 1];
            }
            int d = 1 - (j - i);        /* change of the count */
            if (cn + d > COV_N) {
                w->ovf = 1;
                return;
            }
            if (d > 0)
                for (int t = cn - 1; t >= j; t--) {
                    S[t + 1] = S[t];
                    E[t + 1] = E[t];
                }
            else if (d < 0)
                for (int t = j; t < cn; t++) {
                    S[t + d] = S[t];
                    E[t + d] = E[t];
                }
            S[i] = (s16)ns;
            E[i] = (s16)ne;
            cv->n = (s16)(cn + d);
            if (cv->n == 1 && ns == 0 && ne == 319)
                cv->full = 1;
        }
    }
}
#undef SPAN_OUT

/* the pixels left of row y (none drawn: all) from the background or the
 * clear colour */
HOTIN void gaps_row(volatile u8 *row, int y, const cov_row *cv)
{
    int xx = 0;
    for (int i = 0; i <= (cv ? cv->n : 0); i++) {
        int s = cv && i < cv->n ? cv->s[i] : 320;
        if (s > xx) {
            if (job_bg)
                span_copy(row, job_bg + y * 320, xx, s - 1);
            else
                span_flat(row, xx, s - 1, (u8)(job_clear - 1));
        }
        if (cv && i < cv->n)
            xx = cv->e[i] + 1;
    }
}

/* unit u: rows 4u..4u+3 by the SH2 cpu (0 master, 1 slave): the
 * polygons of both lists that reach the unit (the master's list, then
 * the slave's: the original's order), drawn last first */
static void fill_unit(u32 u, u32 cpu)
{
    int b0 = u * UNIT_ROWS, b1 = b0 + UNIT_ROWS;
    int gaps = job_bg || job_clear;
    unit_work *w = (unit_work *)ctx[cpu]->uw;
    int nr = 0;
    w->ovf = 0;
    for (int c = 0; c < 2; c++) {
        const vctx *x = job_c[c];
        if (!x)
            continue;
        const u16 *l0 = x->l0;
        for (u32 o = x->head[u]; o != NOLINK; ) {
            const u16 *r = l0 + o;
            if (nr < RECS_N)
                w->rec[nr] = r;
            nr++;
            o = r[R_HEAD + u - ((s16)r[4] >> UNIT_SH)];
        }
    }
    if (nr <= RECS_N) {
        for (int i = 0; i < UNIT_ROWS; i++)
            w->cov[i].n = w->cov[i].full = 0;
        int full = 0;
        for (int k = nr - 1; k >= 0 && !w->ovf; k--) {
            fill_poly(w->rec[k], b0, b1, w);
            if (!(k & 7)) {             /* every row drawn: the rest hidden */
                full = 1;
                for (int i = 0; i < UNIT_ROWS; i++)
                    full &= w->cov[i].full;
                if (full)
                    break;
            }
        }
        if (!w->ovf) {
            if (gaps)
                for (int i = 0; i < UNIT_ROWS; i++)
                    gaps_row(visu_fb + (b0 + i) * 320, b0 + i, &w->cov[i]);
            return;
        }
    }
    /* in order: the background, then every polygon */
    if (gaps)
        for (int i = 0; i < UNIT_ROWS; i++)
            gaps_row(visu_fb + (b0 + i) * 320, b0 + i, 0);
    for (int c = 0; c < 2; c++) {
        const vctx *x = job_c[c];
        if (!x)
            continue;
        const u16 *l0 = x->l0;
        for (u32 o = x->head[u]; o != NOLINK; ) {
            const u16 *r = l0 + o;
            fill_poly(r, b0, b1, 0);
            o = r[R_HEAD + u - ((s16)r[4] >> UNIT_SH)];
        }
    }
}

