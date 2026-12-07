/*
Check that the WebAssembly module matches the native encoder and decoder

Copyright 2026 Ahmet Inan <xdsopl@gmail.com>

usage: node check.mjs input.pnm encoded.dwt decoded.pnm CAPACITY PIXELS
*/

import { readFileSync } from 'node:fs';
import { load } from './dwt.js';

function readPnm(name) {
	const buf = readFileSync(name);
	let pos = 0;
	const space = () => buf[pos] == 35 || /\s/.test(String.fromCharCode(buf[pos]));
	const token = () => {
		while (space()) {
			if (buf[pos] == 35)
				while (buf[pos] != 10)
					++pos;
			++pos;
		}
		let str = '';
		while (pos < buf.length && !space())
			str += String.fromCharCode(buf[pos++]);
		return str;
	};
	const magic = token(), width = +token(), height = +token();
	token();
	++pos;
	const channels = magic == 'P5' ? 1 : 3;
	const pixels = buf.subarray(pos, pos + channels * width * height);
	const data = new Uint8ClampedArray(4 * width * height);
	for (let i = 0; i < width * height; ++i) {
		for (let c = 0; c < 3; ++c)
			data[4 * i + c] = pixels[channels * i + (channels == 1 ? 0 : c)];
		data[4 * i + 3] = 255;
	}
	return { width, height, channels, data };
}

function fail(message) {
	console.error(message);
	process.exit(1);
}

const [input, encoded, decoded, capacity, pixels] = process.argv.slice(2);
const dwt = await load();

const original = readPnm(input);
const bytes = dwt.encode(original, { capacity: +capacity, gray: original.channels == 1 });
if (Buffer.compare(Buffer.from(bytes), readFileSync(encoded)))
	fail(`wasm encoder output differs from ${encoded}`);

const expected = readPnm(decoded);
const image = dwt.decode(bytes, { maxPixels: +pixels });
if (image.width != expected.width || image.height != expected.height || image.channels != expected.channels)
	fail(`wasm decoder size differs from ${decoded}`);
if (Buffer.compare(Buffer.from(image.data), Buffer.from(expected.data)))
	fail(`wasm decoder output differs from ${decoded}`);
