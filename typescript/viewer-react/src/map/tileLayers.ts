// The map types (base layers), ordered like the 3D viewer's map-type control. maxNativeZoom caps the highest tile-request zoom per
// provider. Beyond it, Leaflet upsamples the deepest available tile (pixelated
// but visible) instead of requesting non-existent tiles and showing a blank
// background. `dark`: the imagery is mostly dark (Satellite), so what the map draws over it takes a
// pale colour and a selection ring a light halo; over the light map tiles (Street, Terrain) a line
// takes a dark colour (`relationshipLineStyle`).
export const TILE_LAYERS = [
  {
    id: 'street',
    label: 'Street',
    url: 'https://{s}.tile.openstreetmap.org/{z}/{x}/{y}.png',
    attribution: '&copy; <a href="https://www.openstreetmap.org/copyright">OpenStreetMap</a>',
    maxNativeZoom: 19,
    dark: false,
  },
  {
    id: 'terrain',
    label: 'Terrain',
    url: 'https://{s}.tile.opentopomap.org/{z}/{x}/{y}.png',
    attribution:
      '&copy; <a href="https://opentopomap.org">OpenTopoMap</a>, &copy; OpenStreetMap contributors',
    maxNativeZoom: 17,
    dark: false,
  },
  {
    id: 'satellite',
    label: 'Satellite',
    url: 'https://server.arcgisonline.com/ArcGIS/rest/services/World_Imagery/MapServer/tile/{z}/{y}/{x}',
    attribution: '&copy; <a href="https://www.esri.com/">Esri</a>, Maxar, Earthstar Geographics',
    maxNativeZoom: 18,
    dark: true,
  },
] as const;

export type TileLayerId = (typeof TILE_LAYERS)[number]['id'];

/** The base layer with this id; an unknown id (say, a stale saved choice) gets Satellite. */
export function tileLayerFor(id: string): (typeof TILE_LAYERS)[number] {
  return TILE_LAYERS.find((l) => l.id === id) ?? TILE_LAYERS[2];
}

/** The base layer with this label, the name a Leaflet base-layer control gives it (`TurboTwinMap`'s
 *  switcher names each by its label); none for any other name. */
export function tileLayerByLabel(label: string): (typeof TILE_LAYERS)[number] | undefined {
  return TILE_LAYERS.find((l) => l.label === label);
}
