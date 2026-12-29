/* SPDX-License-Identifier: EUPL-1.2
 * Curves taken with the probe network alone.
 *
 * Transfer curve Id(Vgs) of an enhancement MOSFET (n-channel shown, p-channel mirrored):
 *
 *     Vcc -- RiH -- Rl (680) -- drain    gate -- Rh (470k) -- Vcc, in pulses    source -- RiL -- Gnd
 *
 * The gate is charged in small steps through Rh. Between the steps it floats, so gate and drain are read at
 * rest and small gates (2N7000: some 10 pF) work as well as large ones (nF); a free-running charge would be
 * over within a few ADC conversions. The pulse length adapts to the step seen: about 20 mV of Vgs or 1/20 of
 * the full current, whichever comes first (Miller plateau: the drain moves, the gate hardly does).
 * Id follows from the drop over Rl, so it ends at Vcc / (Rl + RiH + RiL), about 7 mA: this shows the region
 * around the threshold. Vds is not constant, it falls from Vcc along the 680 Ohm load line.
 *
 * I(V) of a diode: the network has only fixed resistors, so three currents are measured (about 10 uA via Rh,
 * 3 mA via 2 x Rl, 6 mA via Rl) and joined by V = a log I + b I + c, the diode law with series resistance.
 */
#include "config.h"
#include "common.h"
#include "variables.h"
#include "functions.h"
#include "curve.h"
#include "uart.h"
extern volatile uint32_t g_ms;               /* board.h (its KEY_* names clash with common.h) */
void wdt_feed(void);

#define MAX_POINTS 120
#define MAX_DIODE  64
#define TICKS_MIN  4u                        /* pulse length, 48 MHz ticks */
#define TICKS_MAX  60000u
#define TIMEOUT_MS 600u

static struct cpoint pt[MAX_POINTS], pt2[MAX_DIODE], ref[MAX_POINTS], mark[2][3];
static uint8_t npt, npt2, nref, kind, ref_kind, ref_self;

int curve_kind(void) { return npt ? kind : CURVE_NONE; }
uint16_t curve_key_ua(void) { return kind == CURVE_DIODE ? 1000 : 250; }
const struct cpoint *curve_marks(int which) { return mark[which == C_SECOND]; }

int curve_points(int which, const struct cpoint **p)
{
    *p = which == C_REF ? ref : which == C_SECOND ? pt2 : pt;
    if (which == C_REF)                      /* not against itself or another kind of part */
        return npt && ref_kind == kind && !ref_self ? nref : 0;
    return which == C_SECOND ? npt2 : npt;
}

uint16_t curve_at(int which, uint16_t ua)
{
    const struct cpoint *p;
    int n = curve_points(which, &p);
    for (int i = 1; i < n; i++)
        if (p[i].ua >= ua && p[i - 1].ua < ua)
            return (uint16_t)(p[i - 1].mv + (int32_t)(p[i].mv - p[i - 1].mv) * (ua - p[i - 1].ua)
                                            / (p[i].ua - p[i - 1].ua));
    return 0;
}

int curve_ref_toggle(void)
{
    if (ref_self) {                          /* the curve shown is the reference */
        nref = 0, ref_self = 0;
        return 0;
    }
    memcpy(ref, pt, sizeof ref);
    nref = npt, ref_kind = kind, ref_self = 1;
    return 1;
}

static int32_t read_mv(uint8_t probe)
{
    return (int32_t)(ct_adc_read(probe, 8) * ct_adc_fs_mv / (4096u * 8));
}

/* end of a curve: all three probes pulled low via Rl, then released */
static void rest(void)
{
    R_DDR_set(0);
    R_PORT_set(0);
    ADC_DDR_set(0);
    ADC_PORT_set(0);
    R_DDR_set(1u << R_RL_1 | 1u << R_RL_2 | 1u << R_RL_3);
    MilliSleep(2);
    R_DDR_set(0);
}

static void run_fet(int n_ch)
{
    uint8_t g = Semi.A, d = Semi.B, s = Semi.C;
    uint8_t rl_d = (uint8_t)(1u << 2 * d), rl_g = (uint8_t)(1u << 2 * g), src = (uint8_t)(1u << s);
    int32_t vcc = Cfg.Vcc, vth = Semi.U_2 < 0 ? -Semi.U_2 : Semi.U_2;
    uint32_t r_d = R_LOW * 10u + (n_ch ? NV.RiH : NV.RiL);  /* drain resistor with its pin, 0.1 Ohm */
    int32_t r_s = n_ch ? NV.RiL : NV.RiH;                   /* source pin */
    int32_t imax = (int32_t)((uint32_t)vcc * 10000u / (r_d + (uint32_t)r_s));    /* uA, FET fully on */
    if (vth == 0)
        vth = 2000;

    R_DDR_set(0);
    ADC_PORT_set(n_ch ? 0 : src);
    ADC_DDR_set(src);                                       /* source to its rail */
    R_PORT_set(n_ch ? rl_d : rl_g);
    R_DDR_set(rl_d | rl_g);                                 /* drain to the other rail, gate to the source's */
    MilliSleep(10);
    R_DDR_set(rl_d);                                        /* gate floats */
    ct_pulse_init();

    int32_t last_u = 0, last_id = 0, kept_v = 0, kept_i = 0, id = 0;
    uint32_t ticks = 48, t0 = g_ms;
    for (int step = 0; g_ms - t0 < TIMEOUT_MS && npt < MAX_POINTS; step++) {
        /* gate first: connecting the ADC shifts a small gate's charge a little; the drain (680 Ohm) then
           shows the current that belongs to the gate voltage just read. u, v: from the source's rail */
        int32_t u = read_mv(g), v = read_mv(d);
        if (!n_ch)
            u = vcc - u;
        else
            v = vcc - v;                                    /* now the drop over the drain resistor */
        id = v > 0 ? (int32_t)((uint32_t)v * 10000u / r_d) : 0;
        int32_t vgs = u - id * r_s / 10000;                 /* the source sits on its pin's resistance */
        if (vgs < 0)
            vgs = 0;
        int32_t kv = vgs - kept_v, ki = id - kept_i;
        if (!step || kv >= 5 || kv <= -5 || ki >= imax / 64 || ki <= -imax / 64) {
            pt[npt].mv = (uint16_t)vgs, pt[npt].ua = (uint16_t)id;
            npt++;
            kept_v = vgs, kept_i = id;
        }
        if (id > imax * 96 / 100 || u + 150 > vcc)
            break;
        if (step) {
            int32_t du = u - last_u, di = id - last_id, want = vgs + 500 < vth ? 100 : 20;
            if (du > want || di > imax / 20)
                ticks = ticks / 2 < TICKS_MIN ? TICKS_MIN : ticks / 2;
            else if (du < want / 2 && di < imax / 50)
                ticks = ticks * 2 > TICKS_MAX ? TICKS_MAX : ticks * 2;
        }
        last_u = u, last_id = id;
        ct_gate_pulse(g, n_ch, (uint16_t)ticks);
        wdt_feed();
    }
    ct_pulse_end();
    rest();

    if (npt < 8 || id < imax / 2)                           /* never switched on: nothing to show */
        npt = 0;
    for (int i = 1; i < npt; i++)                           /* noise may swap neighbours: sort by Vgs */
        for (int j = i; j > 0 && (pt[j - 1].mv > pt[j].mv || (pt[j - 1].mv == pt[j].mv && pt[j - 1].ua > pt[j].ua)); j--) {
            struct cpoint t = pt[j]; pt[j] = pt[j - 1]; pt[j - 1] = t;
        }
}

int diode_pair(uint8_t *i, uint8_t *j)
{
    *i = *j = 0;
    if (Check.Diodes == 1)
        return PAIR_SINGLE;
    if (Check.Diodes == 2) {
        *j = 1;
        const Diode_Type *a = &Diodes[0], *b = &Diodes[1];
        return a->C == b->C ? PAIR_CC : a->A == b->A ? PAIR_CA
               : a->A == b->C && a->C == b->A ? PAIR_ANTI : PAIR_NONE;
    }
    if (Check.Diodes == 3)                                  /* two in series show a third one over both */
        for (uint8_t n = 0; n < 3; n++)
            for (uint8_t m = 0; m < 3; m++)
                if (n != m && Diodes[n].C == Diodes[m].A && Diodes[n].A != Diodes[m].C) {
                    *i = n, *j = m;
                    return PAIR_SERIES;
                }
    return PAIR_NONE;
}

static int32_t log2_q10(uint32_t x)                         /* log2(x) * 1024, x < 65536 */
{
    int32_t r = 0;
    int e = 0;
    while (x >> (e + 1))
        e++;
    x <<= 15 - e;                                           /* 1.0 .. 2.0 as 2^15 .. 2^16 */
    for (int k = 512; k; k >>= 1) {
        x = x * x >> 15;
        if (x >= 65536)
            x >>= 1, r += k;
    }
    return e * 1024 + r;
}

static int32_t read_uv(uint8_t probe)
{
    return (int32_t)((uint64_t)ct_adc_read(probe, 64) * ct_adc_fs_mv * 1000u / (4096u * 64));
}

/* one diode: 3 measured points m[] and the line through them out[]; returns the number of points */
static int run_diode(uint8_t a, uint8_t c, struct cpoint *m, struct cpoint *out)
{
    int32_t v[3], i[3], l[3], vcc = (int32_t)Cfg.Vcc * 1000;
    uint8_t rl_a = (uint8_t)(1u << 2 * a), rl_c = (uint8_t)(1u << 2 * c);
    for (int k = 0; k < 3; k++) {
        R_DDR_set(0);
        ADC_PORT_set(0);
        ADC_DDR_set(k == 1 ? 0 : (uint8_t)(1u << c));       /* cathode low, or via Rl for the middle point */
        R_PORT_set(k ? rl_a : (uint8_t)(rl_a << 1));        /* anode up via Rh, then Rl */
        R_DDR_set((uint8_t)((k ? rl_a : rl_a << 1) | (k == 1 ? rl_c : 0)));
        MilliSleep(k ? 5 : 20);                             /* junction capacitance on 470k: some nF */
        int32_t va = read_uv(a), vc = read_uv(c);
        v[k] = va - vc;
        i[k] = k == 0 ? (vcc - va) / (int32_t)(R_HIGH / 1000) / 1000
             : k == 1 ? vc * 10 / (int32_t)(R_LOW * 10 + NV.RiL)
             : (vcc - va) * 10 / (int32_t)(R_LOW * 10 + NV.RiH);
        wdt_feed();
        if (v[k] < 0 && !k)                                 /* noise: a large Schottky has some 10 mV here */
            v[k] = 0;
        if (i[k] < 1 || v[k] < 0) {
            uprintf("#V diode %u>%u: point %d implausible, %d uV %d uA\r\n", a + 1, c + 1, k, v[k], i[k]);
            return 0;
        }
        l[k] = log2_q10((uint32_t)i[k]);
        m[k].mv = (uint16_t)(v[k] / 1000), m[k].ua = (uint16_t)i[k];
    }
    if (i[1] <= i[0] || i[2] <= i[1])                       /* e.g. an LED too high for the middle point */
        return 0;
    /* a (uV per octave / 1024) and b (uV per uA), both * 2^10, through the three points */
    int64_t l21 = l[1] - l[0], l32 = l[2] - l[1], v21 = v[1] - v[0], v32 = v[2] - v[1];
    int64_t i21 = i[1] - i[0], i32 = i[2] - i[1], det = l21 * i32 - l32 * i21;
    int64_t qa = 0, qb = -1;
    if (det) {
        qa = (v21 * i32 - v32 * i21) * 1024 / det;
        qb = (l21 * v32 - l32 * v21) * 1024 / det;
    }
    if (qb < 0 || qa < 0)                                   /* noise: no series resistance */
        qb = 0, qa = (v21 + v32) * 1024 / (l21 + l32);
    for (int k = 0; k < MAX_DIODE; k++) {
        /* denser at the bottom, where the voltage changes most */
        int32_t x = i[0] + (i[2] - i[0]) * k / (MAX_DIODE - 1) * k / (MAX_DIODE - 1);
        int64_t y = v[0] + (qa * (log2_q10((uint32_t)x) - l[0]) + qb * (x - i[0])) / 1024;
        out[k].mv = (uint16_t)(y > 0 ? y / 1000 : 0), out[k].ua = (uint16_t)x;
    }
    return MAX_DIODE;
}

int curve_run(void)
{
    npt = npt2 = 0, kind = CURVE_NONE, ref_self = 0;
    if (Check.Found == COMP_FET && Check.Type & TYPE_MOSFET && Check.Type & TYPE_ENHANCEMENT) {
        kind = Check.Type & TYPE_N_CHANNEL ? CURVE_NFET : CURVE_PFET;
        run_fet(kind == CURVE_NFET);
    } else if (Check.Found == COMP_DIODE) {
        uint8_t i, j;
        int pair = diode_pair(&i, &j);
        if (pair != PAIR_NONE) {
            kind = CURVE_DIODE;
            npt = (uint8_t)run_diode(Diodes[i].A, Diodes[i].C, mark[0], pt);
            if (npt && pair != PAIR_SINGLE)
                npt2 = (uint8_t)run_diode(Diodes[j].A, Diodes[j].C, mark[1], pt2);
            rest();
        }
    }
    return curve_kind();
}
