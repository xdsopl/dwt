/*
Hilbert curve

Code below based on:
https://en.wikipedia.org/wiki/Hilbert_curve

Copyright 2021 Ahmet Inan <xdsopl@gmail.com>
*/

#pragma once

struct position
{
	int x, y;
};

struct position hilbert(int n, int d)
{
	int x = 0, y = 0;
	for (int s = 1; s < n; s *= 2, d /= 4) {
		int rx = (d / 2) & 1;
		int ry = (d ^ rx) & 1;
		if (ry == 0) {
			if (rx == 1) {
				x = s - 1 - x;
				y = s - 1 - y;
			}
			x ^= y;
			y ^= x;
			x ^= y;
		}
		x += s * rx;
		y += s * ry;
	}
	return (struct position) { x, y };
}


/*
Walk the positions of hilbert(n, d) in order of d, but only those
inside the width * height rectangle and outside the inner rectangle.
Same order as filtering hilbert(n, d) for all d, but skips quadrants
without any such positions, instead of visiting all n * n positions.
*/

struct hilbert_frame {
	int ox, oy, a, b, c, d, s, q;
};

struct hilbert_walk {
	struct hilbert_frame stack[32];
	int top, inner_width, inner_height, width, height;
};

void hilbert_begin(struct hilbert_walk *walk, int n, int inner_width, int inner_height, int width, int height)
{
	walk->inner_width = inner_width;
	walk->inner_height = inner_height;
	walk->width = width;
	walk->height = height;
	walk->top = -1;
	if (width > 0 && height > 0 && (n > inner_width || n > inner_height))
		walk->stack[++walk->top] = (struct hilbert_frame) { 0, 0, 1, 0, 0, 1, n, 0 };
}

int hilbert_next(struct hilbert_walk *walk, struct position *pos)
{
	while (walk->top >= 0) {
		struct hilbert_frame *f = walk->stack + walk->top;
		if (f->s == 1) {
			*pos = (struct position) { f->ox, f->oy };
			--walk->top;
			return 1;
		}
		if (f->q == 4) {
			--walk->top;
			continue;
		}
		int q = f->q++, h = f->s / 2;
		// quadrant q maps (x, y) to (p + m11 * x + m12 * y, r + m21 * x + m22 * y)
		int p = 0, r = 0, m11 = 1, m12 = 0, m21 = 0, m22 = 1;
		if (q == 0) {
			m11 = 0; m12 = 1; m21 = 1; m22 = 0;
		} else if (q == 1) {
			r = h;
		} else if (q == 2) {
			p = h; r = h;
		} else {
			p = 2 * h - 1; r = h - 1;
			m11 = 0; m12 = -1; m21 = -1; m22 = 0;
		}
		struct hilbert_frame g = {
			f->ox + f->a * p + f->b * r,
			f->oy + f->c * p + f->d * r,
			f->a * m11 + f->b * m21,
			f->a * m12 + f->b * m22,
			f->c * m11 + f->d * m21,
			f->c * m12 + f->d * m22,
			h, 0
		};
		int x0 = g.ox, x1 = g.ox + (g.a + g.b) * (h - 1);
		int y0 = g.oy, y1 = g.oy + (g.c + g.d) * (h - 1);
		if (x0 > x1) {
			int t = x0; x0 = x1; x1 = t;
		}
		if (y0 > y1) {
			int t = y0; y0 = y1; y1 = t;
		}
		if (x0 >= walk->width || y0 >= walk->height)
			continue;
		if (x1 < walk->inner_width && y1 < walk->inner_height)
			continue;
		walk->stack[++walk->top] = g;
	}
	return 0;
}
