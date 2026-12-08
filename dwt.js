/*
JavaScript wrapper for the dwt WebAssembly module

Copyright 2026 Ahmet Inan <xdsopl@gmail.com>

Usage:

import { load } from './dwt.js';
const dwt = await load();
const bytes = dwt.encode(imageData, { capacity: 65536 });
const image = dwt.decode(bytes, { maxPixels: 4800 });
new ImageData(image.data, image.width, image.height);
*/

async function fetchBytes(source) {
	const url = new URL(source, import.meta.url);
	if (url.protocol == 'file:') {
		const { readFile } = await import('node:fs/promises');
		return readFile(url);
	}
	const response = await fetch(url);
	if (!response.ok)
		throw new Error(`could not fetch ${url}: ${response.status}`);
	return response.arrayBuffer();
}

class Codec {
	constructor(instance) {
		this.exports = instance.exports;
	}

	copyIn(array) {
		const ptr = this.exports.malloc(array.length);
		if (!ptr)
			throw new Error('could not allocate memory');
		new Uint8Array(this.exports.memory.buffer, ptr, array.length).set(array);
		return ptr;
	}

	copyOut(ptr, length) {
		const array = new Uint8Array(this.exports.memory.buffer, ptr, length).slice();
		this.exports.free(ptr);
		return array;
	}

	/*
	Encode an image given as { width, height, data } with RGBA data,
	like ImageData, and return the encoded bytes as Uint8Array.
	The image is encoded as gray if all pixels are gray, unless gray is given.
	A positive capacity truncates the output to that many bytes,
	which fails if capacity is too small for the root image.
	*/
	encode(image, { capacity = 0, gray } = {}) {
		const { width, height, data } = image;
		if (data.length != 4 * width * height)
			throw new Error('expected RGBA data');
		if (width < 8 || height < 8 || width > 16384 || height > 16384 || width * height > 2 ** 25)
			throw new Error(`image size ${width}x${height} not supported, width and height must be between 8 and 16384 with at most ${2 ** 25} pixels`);
		if (gray === undefined) {
			gray = true;
			for (let i = 0; gray && i < data.length; i += 4)
				gray = data[i] == data[i + 1] && data[i] == data[i + 2];
		}
		let pixels = data, channels = 4;
		if (gray) {
			pixels = new Uint8Array(width * height);
			for (let i = 0; i < pixels.length; ++i)
				pixels[i] = data[4 * i];
			channels = 1;
		}
		const input = this.copyIn(pixels);
		const output = this.exports.encode(input, width, height, channels, capacity);
		this.exports.free(input);
		if (!output)
			throw new Error(capacity > 0 ? 'could not encode image, capacity may be too small' : 'could not encode image');
		return this.copyOut(output, this.exports.result_size());
	}

	/*
	Return { width, height, channels } from the header of the given bytes,
	or null if they do not start like a dwt file.
	*/
	info(bytes) {
		if (bytes.length < 6 || bytes[0] != 87 || (bytes[1] != 53 && bytes[1] != 54))
			return null;
		const width = (bytes[2] | bytes[3] << 8) + 1;
		const height = (bytes[4] | bytes[5] << 8) + 1;
		if (width < 8 || height < 8 || width > 16384 || height > 16384 || width * height > 2 ** 25)
			return null;
		return { width, height, channels: bytes[1] == 54 ? 3 : 1 };
	}

	/*
	Decode the given bytes and return { width, height, channels, data }
	with RGBA data, ready for new ImageData(data, width, height).
	channels is 1 for gray and 3 for color images.
	A non-negative maxPixels decodes a smaller preview of at most that many pixels.
	*/
	decode(bytes, { maxPixels = -1 } = {}) {
		const input = this.copyIn(bytes);
		const output = this.exports.decode(input, bytes.length, maxPixels);
		this.exports.free(input);
		if (!output)
			throw new Error('could not decode image');
		const width = this.exports.result_width();
		const height = this.exports.result_height();
		const channels = this.exports.result_channels();
		const data = new Uint8ClampedArray(this.copyOut(output, 4 * width * height).buffer);
		return { width, height, channels, data };
	}
}

/*
Load the module from a URL, path relative to this file, or bytes.
*/
export async function load(source = 'dwt.wasm') {
	if (typeof source == 'string' || source instanceof URL)
		source = await fetchBytes(source);
	const { instance } = await WebAssembly.instantiate(source);
	return new Codec(instance);
}
