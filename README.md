### Discrete Wavelet Transform (DWT) Based Lossless Image Compression with Bitstream Truncation Support

Try the live demo in your browser: [xdsopl.github.io/dwt](https://xdsopl.github.io/dwt/)

Quick start:

Build and run the self test:

```
make check
```

Decode the [rick.dwt](rick.dwt) file into the [PNM](https://en.wikipedia.org/wiki/Netpbm) picture file ```rick.pnm```:

```
./decode rick.dwt rick.pnm
```

View the ```rick.pnm``` picture file in [feh](https://feh.finalrewind.org/):

```
feh rick.pnm
```

Encode the ```rick.pnm``` picture file into ```encoded.dwt```, which is identical to ```rick.dwt```, as the compression is lossless:

```
./encode rick.pnm encoded.dwt
```

Image width and height must be between ```8``` and ```16384``` pixels, with at most ```33554432``` (2^25) pixels in total, for example ```8192``` x ```4096```.

### Limited Storage Capacity: Bitstream Truncation

Allocate a maximum of ```65536``` bytes of space for compression. If necessary, the encoder will discard quality bytes to ensure the output stays below ```65536``` bytes.
The capacity must at least hold the header and the root image, the smallest scale of the image, which the decoder needs complete:

```
./encode rick.pnm encoded.dwt 65536
```

### WebAssembly

Build ```dwt.wasm``` with clang, no C library or Emscripten needed:

```
make wasm
```

Use it from the browser or from Node through the [dwt.js](dwt.js) wrapper, with RGBA pixels as in ```ImageData```:

```
import { load } from './dwt.js';
const dwt = await load();
const bytes = dwt.encode(imageData, { capacity: 65536 });
const image = dwt.decode(bytes, { maxPixels: 4800 });
```

Try the [live demo](https://xdsopl.github.io/dwt/) in the browser, or serve the [index.html](index.html) page locally, for example with:

```
python3 -m http.server
```

```make check``` also verifies with Node that ```dwt.wasm``` produces the same results as the native encoder and decoder.

### References

* Run-length encodings  
by Solomon W. Golomb - 1966
* Image coding using wavelet transform  
by M. Antonini, M. Barlaud, P. Mathieu and I. Daubechies - 1992
* Factoring wavelet transforms into lifting steps  
by Ingrid Daubechies and Wim Sweldens - 1996
* Wavelet transforms that map integers to integers  
by A. R. Calderbank, I. Daubechies, W. Sweldens, and B.-L. Yeo - 1996

