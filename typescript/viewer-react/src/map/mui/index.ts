/**
 * @turbotwin/viewer-react/map/mui — MUI styling for the `./map` pieces, for a
 * host that already themes its app with MUI. A host without MUI never imports
 * this entry.
 */

// Restyles Leaflet's +/- zoom control to match MUI toolbar buttons. Spread it
// into the `sx` of the box that holds the map.
export { leafletControlSx } from './leafletControlSx';
