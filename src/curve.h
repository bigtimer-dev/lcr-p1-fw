/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef CURVE_H
#define CURVE_H
#include <stdint.h>

/* curves of the part just tested: Id(Vgs) of an enhancement MOSFET, or I(V) of one or two diodes */
struct cpoint { uint16_t mv, ua; };                 /* p-channel: -Vgs */
enum { CURVE_NONE, CURVE_NFET, CURVE_PFET, CURVE_DIODE };
enum { C_MAIN, C_SECOND, C_REF };                   /* this part, its second diode, the stored reference */

int curve_run(void);                                /* after a test, probes free; returns the kind */
int curve_kind(void);
int curve_points(int which, const struct cpoint **p);   /* sorted by voltage; 0 = none (or other kind of part) */
const struct cpoint *curve_marks(int which);        /* diodes: the 3 measured points (C_MAIN, C_SECOND) */
uint16_t curve_at(int which, uint16_t ua);          /* interpolated voltage (mV), 0 = not reached */
uint16_t curve_key_ua(void);                        /* current of the figure shown: 250 uA, diodes 1 mA */
int curve_ref_toggle(void);                         /* store this curve as reference (1) or forget it (0) */

/* how the diodes found are connected; *i, *j: the two real ones in Diodes[] (*j = *i for a single one) */
enum { PAIR_NONE, PAIR_SINGLE, PAIR_CC, PAIR_CA, PAIR_SERIES, PAIR_ANTI };
int diode_pair(uint8_t *i, uint8_t *j);

#endif
