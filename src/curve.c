/* SPDX-License-Identifier: EUPL-1.2
 * Transfer curve Id(Vgs) of an n-channel enhancement MOSFET, taken with the probe network alone:
 *
 *     Vcc -- RiH -- Rl (680) -- drain    gate -- Rh (470k) -- Vcc, in pulses    source -- RiL -- Gnd
 *
 * The gate is charged in small steps through Rh. Between the steps it floats, so gate and drain are read at
 * rest and small gates (2N7000: some 10 pF) work as well as large ones (nF); a free-running charge would be
 * over within a few ADC conversions. The pulse length adapts to the step seen: about 20 mV of Vgs or 1/20 of
 * the full current, whichever comes first (Miller plateau: the drain moves, the gate hardly does).
 * Id follows from the drop over Rl, so it ends at Vcc / (Rl + RiH + RiL), about 7 mA: this shows the region
 * around the threshold. Vds is not constant, it falls from Vcc along the 680 Ohm load line.
 */
#include "config.h"
#include "common.h"
#include "variables.h"
#include "functions.h"
#include "curve.h"
extern volatile uint32_t g_ms;               /* board.h (its KEY_* names clash with common.h) */
void wdt_feed(void);

#define MAX_POINTS 120
#define TICKS_MIN  4u                        /* pulse length, 48 MHz ticks */
#define TICKS_MAX  60000u
#define TIMEOUT_MS 600u

static struct cpoint pt[MAX_POINTS];
static uint8_t npt;

int curve_points(const struct cpoint **p)
{
    *p = pt;
    return npt;
}

uint16_t curve_vgs_at(uint16_t ua)
{
    for (int i = 1; i < npt; i++)
        if (pt[i].ua >= ua && pt[i - 1].ua < ua)
            return (uint16_t)(pt[i - 1].mv + (uint32_t)(pt[i].mv - pt[i - 1].mv) * (ua - pt[i - 1].ua)
                                             / (pt[i].ua - pt[i - 1].ua));
    return 0;
}

static int32_t read_mv(uint8_t probe)
{
    return (int32_t)(ct_adc_read(probe, 8) * ct_adc_fs_mv / (4096u * 8));
}

int curve_run(void)
{
    npt = 0;
    if (Check.Found != COMP_FET || !(Check.Type & TYPE_MOSFET) || !(Check.Type & TYPE_ENHANCEMENT)
        || !(Check.Type & TYPE_N_CHANNEL))
        return 0;

    uint8_t g = Semi.A, d = Semi.B, s = Semi.C;
    uint8_t rl_d = (uint8_t)(1u << 2 * d), rl_g = (uint8_t)(1u << 2 * g);
    int32_t vcc = Cfg.Vcc, vth = Semi.U_2 > 0 ? Semi.U_2 : 2000;
    uint32_t r_d = R_LOW * 10u + NV.RiH;                    /* 0.1 Ohm */
    int32_t imax = (int32_t)((uint32_t)vcc * 10000u / (r_d + NV.RiL));      /* uA, FET fully on */

    R_DDR_set(0);
    ADC_PORT_set(0);
    ADC_DDR_set((uint8_t)(1u << s));                        /* source low */
    R_PORT_set(rl_d);
    R_DDR_set(rl_d | rl_g);                                 /* drain up via Rl, gate discharged via Rl */
    MilliSleep(10);
    R_DDR_set(rl_d);                                        /* gate floats */
    ct_pulse_init();

    int32_t last_vg = 0, last_id = 0, kept_v = 0, kept_i = 0, id = 0;
    uint32_t ticks = 48, t0 = g_ms;
    for (int step = 0; g_ms - t0 < TIMEOUT_MS && npt < MAX_POINTS; step++) {
        /* gate first: connecting the ADC shifts a small gate's charge a little; the drain (680 Ohm) then
           shows the current that belongs to the gate voltage just read */
        int32_t vg = read_mv(g), vd = read_mv(d);
        id = vd < vcc ? (int32_t)((uint32_t)(vcc - vd) * 10000u / r_d) : 0;
        int32_t vgs = vg - id * NV.RiL / 10000;             /* the source sits on the pin's RiL */
        if (vgs < 0)
            vgs = 0;
        int32_t kv = vgs - kept_v, ki = id - kept_i;
        if (!step || kv >= 5 || kv <= -5 || ki >= imax / 64 || ki <= -imax / 64) {
            pt[npt].mv = (uint16_t)vgs, pt[npt].ua = (uint16_t)id;
            npt++;
            kept_v = vgs, kept_i = id;
        }
        if (id > imax * 96 / 100 || vg + 150 > vcc)
            break;
        if (step) {
            int32_t dv = vg - last_vg, di = id - last_id, want = vgs + 500 < vth ? 100 : 20;
            if (dv > want || di > imax / 20)
                ticks = ticks / 2 < TICKS_MIN ? TICKS_MIN : ticks / 2;
            else if (dv < want / 2 && di < imax / 50)
                ticks = ticks * 2 > TICKS_MAX ? TICKS_MAX : ticks * 2;
        }
        last_vg = vg, last_id = id;
        ct_gate_pulse(g, (uint16_t)ticks);
        wdt_feed();
    }
    ct_pulse_end();
    R_DDR_set(0);                                           /* drain off, then discharge gate and drain */
    R_PORT_set(0);
    R_DDR_set(rl_g | rl_d);
    MilliSleep(2);
    R_DDR_set(0);
    ADC_DDR_set(0);

    if (npt < 8 || id < imax / 2)                           /* never switched on: nothing to show */
        npt = 0;
    for (int i = 1; i < npt; i++)                           /* noise may swap neighbours: sort by Vgs */
        for (int j = i; j > 0 && (pt[j - 1].mv > pt[j].mv || (pt[j - 1].mv == pt[j].mv && pt[j - 1].ua > pt[j].ua)); j--) {
            struct cpoint t = pt[j]; pt[j] = pt[j - 1]; pt[j - 1] = t;
        }
    return npt;
}
