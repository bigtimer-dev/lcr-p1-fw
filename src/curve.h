/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef CURVE_H
#define CURVE_H
#include <stdint.h>

/* transfer curve Id(Vgs) of an n-channel enhancement MOSFET */
struct cpoint { uint16_t mv, ua; };                 /* Vgs, Id */

int curve_run(void);                                /* after a FET was found, probes free; number of points */
int curve_points(const struct cpoint **p);          /* points of the last test, sorted by Vgs; 0 = no curve */
uint16_t curve_vgs_at(uint16_t ua);                 /* interpolated Vgs (mV), 0 = not reached */

#endif
