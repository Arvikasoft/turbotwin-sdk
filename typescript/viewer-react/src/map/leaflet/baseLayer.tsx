/**
 * The base layer a `TurboTwinMap` shows right now, for the layers inside it: a relationship line or a
 * selection ring drawn over dark imagery (Satellite) takes a pale colour, over the light map tiles
 * (Street, Terrain) a dark one. It follows the map's `layer`, and with `layerControl` the switcher too.
 */
import { createContext, useContext, useEffect, useState, type ReactNode } from 'react';
import { useMap } from 'react-leaflet';
import type { LayersControlEvent } from 'leaflet';
import { tileLayerByLabel, type TileLayerId } from '../tileLayers';

const BaseLayerContext = createContext<TileLayerId>('satellite');

/** The base layer the map shows: `TurboTwinMap`'s `layer`, or the one picked in its switcher. Outside a
 *  `TurboTwinMap` or a `BaseLayerProvider`, Satellite, `TurboTwinMap`'s default. `tileLayerFor(id).dark`
 *  says whether it is dark imagery. */
export function useBaseLayer(): TileLayerId {
  return useContext(BaseLayerContext);
}

/**
 * Gives the layers inside it `useBaseLayer`. `TurboTwinMap` puts one around its children; a map of
 * your own (a react-leaflet `MapContainer` with your own tile layer) wraps its layers in one with the
 * layer it shows. `switcher`: the map has a Leaflet base-layer control whose base layers are named by
 * their `TILE_LAYERS` label; a pick there wins over `layer` until `layer` or `switcher` changes.
 */
export function BaseLayerProvider({
  layer,
  switcher = false,
  children,
}: {
  layer: TileLayerId;
  switcher?: boolean;
  children?: ReactNode;
}) {
  const map = useMap();
  const [picked, setPicked] = useState<TileLayerId | null>(null);
  // A new `layer` or `switcher` drops the pick: the map then shows `layer` (react-leaflet switches to it).
  const [given, setGiven] = useState({ layer, switcher });
  if (given.layer !== layer || given.switcher !== switcher) {
    setGiven({ layer, switcher });
    setPicked(null);
  }
  // One listener for the map's life. The control fires `baselayerchange` for a click and for a base
  // layer react-leaflet adds when `layer` changes; a listener attached again on every render would
  // miss the second (React detaches it before the control's effects run).
  useEffect(() => {
    const onPick = (e: LayersControlEvent) => {
      const shown = tileLayerByLabel(e.name);
      if (shown) setPicked(shown.id);
    };
    map.on('baselayerchange', onPick);
    return () => {
      map.off('baselayerchange', onPick);
    };
  }, [map]);
  const shown = switcher && picked ? picked : layer;
  return <BaseLayerContext.Provider value={shown}>{children}</BaseLayerContext.Provider>;
}
