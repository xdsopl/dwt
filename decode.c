/*
Decoder for lossless image compression based on the discrete wavelet transformation

Copyright 2021 Ahmet Inan <xdsopl@gmail.com>
*/

#include "decoder.h"
#include "file.h"
#include "pnm.h"

int main(int argc, char **argv)
{
	if (argc < 3 || argc > 4) {
		fprintf(stderr, "usage: %s input.dwt output.pnm [PIXELS]\n", argv[0]);
		return 1;
	}
	int pixels_max = -1;
	if (argc >= 4)
		pixels_max = atoi(argv[3]);
	int size;
	unsigned char *data = read_file(argv[1], &size);
	if (!data)
		return 1;
	struct image *image = dwt_decode(data, size, pixels_max);
	free(data);
	if (!image)
		return 1;
	int ret = !write_pnm(argv[2], image);
	delete_image(image);
	return ret;
}
