import type { SxProps, Theme } from '@mui/material';

/** Restyles Leaflet's default +/- zoom control to match the MUI map toolbar buttons. */
export const leafletControlSx: SxProps<Theme> = {
  '& .leaflet-bar': { border: 0, boxShadow: 1, borderRadius: 1, overflow: 'hidden' },
  '& .leaflet-bar a': {
    bgcolor: 'background.paper',
    color: 'text.primary',
    borderColor: 'divider',
    '&:hover': { bgcolor: 'action.hover' },
    '&.leaflet-disabled': { color: 'text.disabled', bgcolor: 'background.paper' },
  },
};
