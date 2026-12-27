// Convert the verified pack's own RGBA8 portrait to an Explorer icon at build
// time. Keep all sizes in one ICO, without an image editor or native npm add-on.
import { readFileSync, writeFileSync } from 'node:fs';
import { inflateSync } from 'node:zlib';

const png = readFileSync(process.argv[2]);
const side = png.readUInt32BE(16);
if (png.toString('hex', 0, 8) !== '89504e470d0a1a0a' || side !== png.readUInt32BE(20) ||
    side < 256 || side > 4096 || png[24] !== 8 || png[25] !== 6 || png[28] !== 0) {
    throw new Error('Expected the square RGBA8 starmoon portrait');
}
const chunks = [];
for (let i = 8; i + 12 <= png.length;) {
    const length = png.readUInt32BE(i);
    if (png.toString('ascii', i + 4, i + 8) === 'IDAT') chunks.push(png.subarray(i + 8, i + 8 + length));
    i += length + 12;
}
const stride = 4 * side + 1;
const rgba = inflateSync(Buffer.concat(chunks), { maxOutputLength: stride * side });
if (rgba.length !== stride * side) throw new Error('Invalid starmoon portrait');
for (let y = 0; y < side; ++y) {
    const line = y * stride;
    const filter = rgba[line];
    if (filter > 4) throw new Error('Invalid PNG filter');
    for (let i = line + 1; i < line + stride; ++i) {
        const a = i > line + 4 ? rgba[i - 4] : 0;
        const b = y ? rgba[i - stride] : 0;
        const c = y && i > line + 4 ? rgba[i - stride - 4] : 0;
        const pa = Math.abs(b - c), pb = Math.abs(a - c), pc = Math.abs(a + b - 2 * c);
        const paeth = pa <= pb && pa <= pc ? a : pb <= pc ? b : c;
        rgba[i] += filter === 0 ? 0 : filter === 1 ? a : filter === 2 ? b :
                   filter === 3 ? (a + b) >> 1 : paeth;
    }
}

function bitmap(size) {
    const maskStride = Math.ceil(size / 32) * 4;
    const mask = 40 + size * size * 4;
    const data = Buffer.alloc(mask + maskStride * size);
    data.writeUInt32LE(40);
    data.writeInt32LE(size, 4);
    data.writeInt32LE(size * 2, 8);
    data.writeUInt16LE(1, 12);
    data.writeUInt16LE(32, 14);
    const edge = i => Math.round(i * side / size);
    for (let y = 0; y < size; ++y) {
        for (let x = 0; x < size; ++x) {
            const row = size - 1 - y;
            const dst = 40 + 4 * (row * size + x);
            let alpha = 0, red = 0, green = 0, blue = 0, samples = 0;
            for (let j = edge(y); j < edge(y + 1); ++j) {
                for (let i = edge(x); i < edge(x + 1); ++i) {
                    const src = j * stride + 1 + i * 4;
                    const a = rgba[src + 3];
                    red += rgba[src] * a;
                    green += rgba[src + 1] * a;
                    blue += rgba[src + 2] * a;
                    alpha += a;
                    ++samples;
                }
            }
            data[dst + 3] = Math.round(alpha / samples);
            if (data[dst + 3]) {
                data[dst] = Math.round(blue / alpha);
                data[dst + 1] = Math.round(green / alpha);
                data[dst + 2] = Math.round(red / alpha);
            } else {
                data[mask + row * maskStride + (x >> 3)] |= 128 >> (x % 8);
            }
        }
    }
    return data;
}

const sizes = [16, 32, 48, 64, 128, 256];
const header = Buffer.alloc(6 + sizes.length * 16);
header.writeUInt16LE(1, 2);
header.writeUInt16LE(sizes.length, 4);
let offset = header.length;
const icons = sizes.map((size, index) => {
    const image = bitmap(size);
    const pos = 6 + index * 16;
    header[pos] = header[pos + 1] = size & 255;
    header.writeUInt16LE(1, pos + 4);
    header.writeUInt16LE(32, pos + 6);
    header.writeUInt32LE(image.length, pos + 8);
    header.writeUInt32LE(offset, pos + 12);
    offset += image.length;
    return image;
});
writeFileSync(process.argv[3], Buffer.concat([header, ...icons]));
