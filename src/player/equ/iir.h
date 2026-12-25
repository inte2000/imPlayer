/*
 *   PCM time-domain equalizer
 *
 *   Copyright (C) 2002-2005  Felipe Rivera <liebremx at users.sourceforge.net>
 *
 *   This program is free software; you can redistribute it and/or modify
 *   it under the terms of the GNU General Public License as published by
 *   the Free Software Foundation; either version 2 of the License, or
 *   (at your option) any later version.
 *
 *   This program is distributed in the hope that it will be useful,
 *   but WITHOUT ANY WARRANTY; without even the implied warranty of
 *   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *   GNU General Public License for more details.
 *
 *   You should have received a copy of the GNU General Public License
 *   along with this program; if not, write to the Free Software
 *   Foundation, Inc., 675 Mass Ave, Cambridge, MA 02139, USA.
 */

#ifndef IIR_H
#define IIR_H

#include <stddef.h>

#include "iir_cfs.h"
#include "iir_fpu.h"

#define EQ_BAND_COUNT 10

typedef struct
{
    sXYData bands[EQ_BAND_COUNT];
} sIIRChannel;

#ifdef __cplusplus
extern "C" {
#endif

void eq_init_iir(sIIRCoefficients* coefficients, unsigned int sample_rate);
void eq_iir(float* data, size_t frames, size_t channels,
    const sIIRCoefficients* coefficients, const double* gains, sIIRChannel* history);

#ifdef __cplusplus
}
#endif

#endif
