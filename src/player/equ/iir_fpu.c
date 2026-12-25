/*
 *   PCM time-domain equalizer
 *
 *   Copyright (C) 2002-2006  Felipe Rivera <liebremx at users.sourceforge.net>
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

void eq_iir(float* data, size_t frames, size_t channels,
    const sIIRCoefficients* coefficients, const double* gains, sIIRChannel* history)
{
    size_t active_bands[EQ_BAND_COUNT];
    size_t active_count = 0;
    for (size_t band = 0; band < EQ_BAND_COUNT; ++band) {
        if (gains[band] != 0.0 && coefficients[band].alpha != 0.0) {
            active_bands[active_count++] = band;
        }
    }
    if (active_count == 0) {
        return;
    }

    for (size_t frame = 0; frame < frames; ++frame) {
        for (size_t channel = 0; channel < channels; ++channel, ++data) {
            const double sample = *data;
            double output = sample;
            for (size_t active = 0; active < active_count; ++active) {
                const size_t band = active_bands[active];
                const sIIRCoefficients* coefficient = &coefficients[band];
                sXYData* delay = &history[channel].bands[band];
                /* Original IIR recurrence; all bands operate on the dry sample. */
                const double filtered = coefficient->alpha * (sample - delay->x2)
                    + coefficient->gamma * delay->y1 - coefficient->beta * delay->y2;
                delay->x2 = delay->x1;
                delay->x1 = sample;
                delay->y2 = delay->y1;
                delay->y1 = filtered;
                output += filtered * gains[band];
            }
            *data = (float)output;
        }
    }
}
