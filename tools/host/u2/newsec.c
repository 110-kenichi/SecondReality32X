static const u16 *afd;                  /* afilldiv (in the work area) */
/* the job (written by the master before split_post) */
static const vctx *job_c[2];
static const u8 *job_bg;                /* the gaps: from this picture */
static u32 job_clear;                   /* or this colour + 1 (0: none) */
static u32 job_kind;                    /* 0 fill units, 1 objects */
static void (*unit_p)(u32 u, u32 cpu);

/* The fill of a unit (8 rows) goes near to far: the unit's polygons are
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
    int inorder;                /* every pixel, no ranges */
    u32 f_tot, f_wr;            /* U2_DIAG: FRT ticks of units, writes */
} unit_work;

/* flat span [a, b] (drawfill_nrm :121-176, a <= b): bytes to a 4-byte
 * boundary, then 32-bit words */
static HOTFILL void span_flat(volatile u8 *row, int a, int b, u8 c)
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
static HOTFILL void row_grd(volatile u8 *row, s16 l, s16 r, u16 lc, u16 rc, int xa, int xb)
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
#define WT0 do { } while (0)
#define WT1 do { } while (0)
#define SPAN_OUT(xa, xb) do { \
    WT0; \
    if (grd) \
        row_grd(row, l, rr, lcv, rcv, (xa), (xb)); \
    else \
        span_flat(row, (xa), (xb), color); \
    WT1; \
} while (0)

/* A polygon's edge walk (poly_nrm / poly_grd's side reloads, above): the
 * two sides' x (16.16) and colour sums for the rows before cury, their
 * adds, the rows left on each side's edge, the sides' lower vertices */
typedef struct {
    s32 lx, la, rx, ra;
    u16 lc, lca, rc, rca;
    s16 lhig, rhig, cury;
    int si, di;
} edge_st;

/* a record's arrays (list_add's layout) */
typedef struct {
    int n, grd;
    const s16 *X, *Y;
    const u16 *GR, *SX;
    const s16 *SG;
} rec_v;

HOTIN int rec_units(const u16 *r)
{
    return (((s16)r[5] - 1) >> UNIT_SH) - ((s16)r[4] >> UNIT_SH) + 1;
}

HOTIN void rec_view(const u16 *r, rec_v *v)
{
    int n = r[0], nu = rec_units(r);
    v->n = n;
    v->grd = r[2];
    v->X = (const s16 *)r + R_HEAD + nu;
    v->Y = v->X + n;
    v->GR = (const u16 *)(v->Y + n);
    v->SX = v->GR + (v->grd ? n : 0);
    v->SG = (const s16 *)v->SX + 2 * n;
}

/* the walk at the polygon's top vertex (the first reloads come next) */
HOTIN void edge_top(edge_st *e, const u16 *r)
{
    e->si = e->di = r[3];
    e->cury = (s16)r[4];
    e->lhig = e->rhig = 0;
    e->lx = e->la = e->rx = e->ra = 0;
    e->lc = e->lca = e->rc = e->rca = 0;
}

/* the side reloads at cury, then the rows to the next reload (-1: the
 * polygon ends here) */
HOTIN int edge_seg(edge_st *e, const rec_v *v)
{
    const s16 *X = v->X, *Y = v->Y;
    int omax = v->n - 1;
    if (Y[e->si] == e->cury) {          /* left side reload */
        int si = e->si, b;
        u16 h;
        for (;;) {
            b = si - 1;
            if (b < 0) b = omax;
            if ((u16)Y[b] < (u16)Y[si])
                return -1;              /* turned upwards: end */
            h = (u16)(Y[b] - Y[si]);
            if (h)
                break;
            si = b;
        }
        e->lhig = (s16)h;
        if (v->grd) {
            e->lc = v->GR[si];
            e->lca = (u16)v->SG[b];     /* edge b: b .. si */
        }
        e->lx = (s32)((u32)X[si] << 16 | 0x8000);
        e->la = (s32)((u32)v->SX[2 * b] << 16 | v->SX[2 * b + 1]);
        e->si = b;
    }
    if (Y[e->di] == e->cury) {          /* right side reload */
        int di = e->di, b;
        u16 h;
        for (;;) {
            b = di + 1;
            if (b > omax) b = 0;
            if ((u16)Y[b] < (u16)Y[di])
                return -1;
            h = (u16)(Y[b] - Y[di]);
            if (h)
                break;
            di = b;
        }
        e->rhig = (s16)h;
        if (v->grd) {
            e->rc = v->GR[di];
            e->rca = (u16)v->SG[di];    /* edge di: di .. b */
        }
        e->rx = (s32)((u32)X[di] << 16 | 0x8000);
        e->ra = (s32)((u32)v->SX[2 * di] << 16 | v->SX[2 * di + 1]);
        e->di = b;
    }
    return e->lhig < e->rhig ? e->lhig : e->rhig;
}

/* k rows of the walk without drawing (k <= the segment's rows) */
HOTIN void edge_skip(edge_st *e, int k)
{
    e->lx += (s32)((u32)e->la * (u32)k);
    e->rx += (s32)((u32)e->ra * (u32)k);
    e->lc = (u16)(e->lc + e->lca * k);
    e->rc = (u16)(e->rc + e->rca * k);
    e->lhig -= k;
    e->rhig -= k;
    e->cury += k;
}

/* one polygon (record r), rows b0..b1-1 only; w: the unit's ranges
 * (w->inorder: every pixel) */
static HOTFILL void fill_poly(const u16 *r, int b0, int b1, unit_work *w)
{
    rec_v v;
    rec_view(r, &v);
    int grd = v.grd;
    u8 color = (u8)r[1];
    edge_st e;
    edge_top(&e, r);
    for (;;) {
        int y = e.cury;
        if (y >= b1)
            return;
        int cnt = edge_seg(&e, &v);
        if (cnt < 0)
            return;
        if (y + cnt <= b0) {            /* above the unit: the same sums */
            edge_skip(&e, cnt);
            continue;
        }
        if (y < b0) {
            edge_skip(&e, b0 - y);
            cnt -= b0 - y;
            y = b0;
        }
        e.lhig -= cnt;                  /* the segment's rest */
        e.rhig -= cnt;
        e.cury += cnt;
        s32 lx = e.lx, la = e.la, rx = e.rx, ra = e.ra;
        u16 lc = e.lc, lca = e.lca, rc = e.rc, rca = e.rca;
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
            if (w->inorder) {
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
        e.lx = lx;
        e.rx = rx;
        e.lc = lc;
        e.rc = rc;
    }
}
#undef SPAN_OUT

/* the pixels left of row y (none drawn: all) from the background or the
 * clear colour */
static HOTFILL void gaps_row(volatile u8 *row, int y, const cov_row *cv)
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

/* unit u: rows 8u..8u+7 by the SH2 cpu (0 master, 1 slave): the
 * polygons of both lists that reach the unit (the master's list, then
 * the slave's: the original's order), drawn last first */
static HOTFILL void fill_unit(u32 u, u32 cpu)
{
    int b0 = u * UNIT_ROWS, b1 = b0 + UNIT_ROWS;
    int gaps = job_bg || job_clear;
    unit_work *w = (unit_work *)ctx[cpu]->uw;
#ifdef U2_DIAG
    u16 tu = frt_read();
#endif
    int nr = 0;
    w->ovf = 0;
    w->inorder = 0;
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
            if (gaps) {
                WT0;
                for (int i = 0; i < UNIT_ROWS; i++)
                    gaps_row(visu_fb + (b0 + i) * 320, b0 + i, &w->cov[i]);
                WT1;
            }
#ifdef U2_DIAG
            w->f_tot += (u16)(frt_read() - tu);
#endif
            return;
        }
    }
    /* in order: the background, then every polygon */
    w->inorder = 1;
    if (gaps) {
        WT0;
        for (int i = 0; i < UNIT_ROWS; i++)
            gaps_row(visu_fb + (b0 + i) * 320, b0 + i, 0);
        WT1;
    }
    for (int c = 0; c < 2; c++) {
        const vctx *x = job_c[c];
        if (!x)
            continue;
        const u16 *l0 = x->l0;
        for (u32 o = x->head[u]; o != NOLINK; ) {
            const u16 *r = l0 + o;
            fill_poly(r, b0, b1, w);
            o = r[R_HEAD + u - ((s16)r[4] >> UNIT_SH)];
        }
    }
#ifdef U2_DIAG
    w->f_tot += (u16)(frt_read() - tu);
#endif
}

