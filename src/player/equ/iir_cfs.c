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

#include <math.h>

#include "iir_cfs.h"

sIIRCoefficients eq_calc_coeffs(unsigned int sample_rate, double center_frequency)
{
    sIIRCoefficients coefficients = {0};
    if (center_frequency >= sample_rate / 2.0) {
        return coefficients;
    }

    const double center = 2.0 * acos(-1.0) * center_frequency / sample_rate;
    const double cutoff = center / sqrt(2.0);

    /* Smaller root of the original beta quadratic, with the factor of two
       folded into the coefficients. The sine product is cos(cutoff) -
       cos(center), evaluated without cancellation for low bands. */
    const double cos_difference = 2.0 * sin((center + cutoff) / 2.0) * sin((center - cutoff) / 2.0);
    const double damping = cos_difference / sin(cutoff);
    coefficients.beta = (1.0 - damping) / (1.0 + damping);
    coefficients.alpha = damping / (1.0 + damping);
    coefficients.gamma = (1.0 + coefficients.beta) * cos(center);
    return coefficients;
}
