/*
 *   PCM time-domain equalizer
 *
 *   Copyright (C) 2002-2005  Felipe Rivera <liebremx at users sourceforge net>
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

#include "iir.h"

void eq_init_iir(sIIRCoefficients* coefficients, unsigned int sample_rate)
{
    static const double center_frequencies[EQ_BAND_COUNT] = {
        31, 62, 125, 250, 500, 1000, 2000, 4000, 8000, 16000
    };
    for (size_t band = 0; band < EQ_BAND_COUNT; ++band) {
        coefficients[band] = eq_calc_coeffs(sample_rate, center_frequencies[band]);
    }
}
