/**
 * Ground height from Terrarium DEM tiles.
 *
 * Which DEM to read is the app's choice (a `TerrainSource`); this file only
 * fetches, decodes and samples it. Sampled from the DEM the 3D viewer draws its
 * terrain from, a height is orthometric like twin rows, so it can be written as
 * a twin's elevation unchanged. Every failure (network, CORS, an undecodable
 * tile) is `null`, never a throw.
 */

/** Terrarium RGB to metres (the public formula, the same one the 3D viewer decodes with). */
export const terrariumHeight = (r: number, g: number, b: number): number =>
  r * 256 + g + b / 256 - 32768;

/** Bilinear blend of the four corner heights; fx, fy in [0, 1] from h00 (top left). */
export const bilinear = (
  h00: number,
  h10: number,
  h01: number,
  h11: number,
  fx: number,
  fy: number,
): number => h00 * (1 - fx) * (1 - fy) + h10 * fx * (1 - fy) + h01 * (1 - fx) * fy + h11 * fx * fy;

/** A decoded tile: `size`×`size` heights, row-major. */
export interface HeightTile {
  size: number;
  heights: Float32Array;
}

/** Decode RGBA pixels (canvas `ImageData.data`) to Terrarium heights. */
export function decodeTerrarium(rgba: Uint8ClampedArray | Uint8Array, size: number): HeightTile {
  const heights = new Float32Array(size * size);
  for (let i = 0; i < heights.length; i++) {
    heights[i] = terrariumHeight(rgba[i * 4], rgba[i * 4 + 1], rgba[i * 4 + 2]);
  }
  return { size, heights };
}

/** Slippy tile + fractional position inside it (0..1) for a WGS84 point. */
export function tileAt(lat: number, lon: number, zoom: number) {
  const n = 2 ** zoom;
  const la = (Math.max(-85.0511, Math.min(85.0511, lat)) * Math.PI) / 180;
  const xf = ((lon + 180) / 360) * n;
  const yf = ((1 - Math.log(Math.tan(la) + 1 / Math.cos(la)) / Math.PI) / 2) * n;
  const x = Math.min(n - 1, Math.max(0, Math.floor(xf)));
  const y = Math.min(n - 1, Math.max(0, Math.floor(yf)));
  return { x, y, u: xf - x, v: yf - y };
}

/** Bilinear sample at (u, v) in [0, 1] over pixel centres.
 *  Clamps at the tile edge instead of reading the neighbour tile. The error is
 *  under half a pixel, about 5 m of position at z15, which a ground-height
 *  sample can take. */
export function sampleTile(tile: HeightTile, u: number, v: number): number {
  const { size, heights } = tile;
  const px = u * size - 0.5;
  const py = v * size - 0.5;
  const x0 = Math.min(size - 2, Math.max(0, Math.floor(px)));
  const y0 = Math.min(size - 2, Math.max(0, Math.floor(py)));
  const fx = Math.min(1, Math.max(0, px - x0));
  const fy = Math.min(1, Math.max(0, py - y0));
  const at = (x: number, y: number) => heights[y * size + x];
  return bilinear(at(x0, y0), at(x0 + 1, y0), at(x0, y0 + 1), at(x0 + 1, y0 + 1), fx, fy);
}

/** The DEM to sample: an XYZ tile template and the zoom to read it at. */
export interface TerrainSource {
  /** XYZ template with `{z}`, `{x}`, `{y}`; any API key already substituted. */
  template: string;
  zoom: number;
}

// Session cache, one promise per tile URL. A failed fetch is evicted so a
// later action retries it.
const tileCache = new Map<string, Promise<HeightTile | null>>();

async function fetchTile(url: string): Promise<HeightTile | null> {
  // fetch + createImageBitmap: a CORS refusal rejects the fetch, so there is
  // never a tainted canvas to throw on read.
  const res = await fetch(url, { mode: 'cors', credentials: 'omit' });
  if (!res.ok) throw new Error(`HTTP ${res.status}`);
  const bitmap = await createImageBitmap(await res.blob(), {
    colorSpaceConversion: 'none',
    premultiplyAlpha: 'none',
  });
  const size = bitmap.width;
  if (size < 2 || bitmap.height !== size) return null;
  const ctx = new OffscreenCanvas(size, size).getContext('2d');
  if (!ctx) return null;
  ctx.drawImage(bitmap, 0, 0);
  bitmap.close();
  return decodeTerrarium(ctx.getImageData(0, 0, size, size).data, size);
}

/** Ground height in metres at (lat, lon) from `source`, or `null` when it
 *  cannot be read. */
export async function sampleTerrainHeight(
  source: TerrainSource,
  lat: number,
  lon: number,
): Promise<number | null> {
  try {
    if (!Number.isFinite(lat) || !Number.isFinite(lon)) return null;
    const { x, y, u, v } = tileAt(lat, lon, source.zoom);
    const url = source.template
      .replace('{z}', String(source.zoom))
      .replace('{x}', String(x))
      .replace('{y}', String(y));
    let tile = tileCache.get(url);
    if (!tile) {
      tile = fetchTile(url).catch(() => {
        tileCache.delete(url);
        return null;
      });
      tileCache.set(url, tile);
    }
    const decoded = await tile;
    if (!decoded) return null;
    const h = sampleTile(decoded, u, v);
    return Number.isFinite(h) ? h : null;
  } catch {
    return null;
  }
}
