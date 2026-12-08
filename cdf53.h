/*
Reversible integer Cohen–Daubechies–Feauveau 5/3 wavelet

Copyright 2024 Ahmet Inan <xdsopl@gmail.com>
*/

#pragma once

/*
The lifting steps are fused into a single pass:
each detail coefficient is predicted, the even sample before it updated
and both written into their half of out, reading every input only once.
The results are the same as from applying the steps one after another.
*/

static inline void cdf53(int *out, int *in, int N, int SO, int SI, int CH)
{
	int M = N & ~1, H = (N + 1) / 2;
	for (int k = 0; 2 * k < M; ++k) {
		int *x0 = in + 2 * k * SI, *x1 = x0 + SI, *x2 = x1 + SI;
		int *lo = out + k * SO, *hi = out + (H + k) * SO, *hp = hi - SO;
		// predict odd sample from its neighbors
		if (2 * k + 2 < N)
			for (int c = 0; c < CH; ++c)
				hi[c] = x1[c] - (x0[c] + x2[c]) / 2;
		else
			for (int c = 0; c < CH; ++c)
				hi[c] = x1[c] - x0[c];
		// update even sample from the details around it
		if (k)
			for (int c = 0; c < CH; ++c)
				lo[c] = x0[c] + (hp[c] + hi[c]) / 4;
		else
			for (int c = 0; c < CH; ++c)
				lo[c] = x0[c] + hi[c] / 2;
	}
	if (N & 1)
		for (int c = 0; c < CH; ++c)
			out[(N - 1) / 2 * SO + c] = in[(N - 1) * SI + c];
}

static inline void icdf53(int *out, int *in, int N, int SO, int SI, int CH)
{
	int M = N & ~1, H = (N + 1) / 2;
	for (int k = 0; 2 * k < M; ++k) {
		int *lo = in + k * SI, *hi = in + (H + k) * SI, *x0 = out + 2 * k * SO;
		if (!k) {
			for (int c = 0; c < CH; ++c)
				x0[c] = lo[c] - hi[c] / 2;
			continue;
		}
		int *hp = hi - SI, *xp = x0 - SO, *xpp = xp - SO;
		// undo update of even sample
		for (int c = 0; c < CH; ++c)
			x0[c] = lo[c] - (hp[c] + hi[c]) / 4;
		// undo prediction of the odd sample before, now that both its neighbors are known
		for (int c = 0; c < CH; ++c)
			xp[c] = hp[c] + (xpp[c] + x0[c]) / 2;
	}
	int *xl = out + (N - 1) * SO, *xp = xl - SO, *hl = in + (N - 1) * SI;
	if (N & 1) {
		int *xpp = xp - SO;
		for (int c = 0; c < CH; ++c)
			xl[c] = in[(N - 1) / 2 * SI + c];
		for (int c = 0; c < CH; ++c)
			xp[c] = hl[c] + (xpp[c] + xl[c]) / 2;
	} else {
		for (int c = 0; c < CH; ++c)
			xl[c] = hl[c] + xp[c];
	}
}
