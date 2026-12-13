/**
 * Ground controls for the 3D viewer — the Google-Maps-style map-type control.
 *
 * Map type chooses how untextured ground renders: Plain (as shipped), Terrain
 * (hypsometric shading, computed in the viewer), or Satellite (basemap imagery
 * draped onto the ground at runtime — nothing is baked into assets).
 * Positionless — the host page's tool-rail flyout container places it. The
 * show/hide settings (markers, geospatial shapes, relationship lines, grid)
 * live in their own Display flyout (`ViewerVisibilityPanel`).
 *
 * Host-owned (no UI inside the viewer canvas); the choice reaches the
 * viewer over the postMessage bridge (`setTerrainStyle`, protocol v2) and is
 * remembered per browser in localStorage.
 */

import { Paper, ToggleButton, ToggleButtonGroup, Tooltip } from '@mui/material';
import LandscapeIcon from '@mui/icons-material/Landscape';
import SatelliteAltIcon from '@mui/icons-material/SatelliteAlt';
import TonalityIcon from '@mui/icons-material/Tonality';
import type { TerrainStyle } from '../protocol';

// localStorage key: 'tt-terrain-style' (read/written by the host page — kept
// out of this file so it stays component-only for react-refresh).

export default function TerrainStyleToggle({
  value,
  onChange,
}: {
  value: TerrainStyle;
  onChange: (style: TerrainStyle) => void;
}) {
  return (
    <Paper elevation={3} sx={{ borderRadius: 2 }}>
      <ToggleButtonGroup
        exclusive
        size="small"
        value={value}
        onChange={(_e, style: TerrainStyle | null) => {
          if (style) onChange(style);
        }}
      >
        <ToggleButton value="plain" aria-label="Plain ground">
          <Tooltip title="Plain — geometry as shipped">
            <TonalityIcon fontSize="small" />
          </Tooltip>
        </ToggleButton>
        <ToggleButton value="terrain" aria-label="Terrain shading">
          <Tooltip title="Terrain — elevation shading">
            <LandscapeIcon fontSize="small" />
          </Tooltip>
        </ToggleButton>
        <ToggleButton value="satellite" aria-label="Satellite imagery">
          <Tooltip title="Satellite — imagery draped on the terrain">
            <SatelliteAltIcon fontSize="small" />
          </Tooltip>
        </ToggleButton>
      </ToggleButtonGroup>
    </Paper>
  );
}
