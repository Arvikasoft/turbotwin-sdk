/**
 * The "a twin drag is in flight, this surface takes it" frame: a dashed
 * highlight over the whole surface and a chip that says what a drop does.
 * `ViewerPage` mounts it as the drop catcher above its iframe; a host's own
 * graph or map mounts it as a passive frame over a container that already
 * handles the drop (`pointerEvents: 'none'`, the default).
 */
import React from 'react';
import { Box, type SxProps, type Theme } from '@mui/material';

export interface DropHintOverlayProps {
  /** The words after "Drop", e.g. `to stage a new twin`. */
  hint: React.ReactNode;
  /** The surface's own drop handlers, when this overlay IS the drop target.
   *  Passing either turns pointer events on. */
  onDragOver?: React.DragEventHandler;
  onDrop?: React.DragEventHandler;
  /** Stacking against the host's other overlays. */
  zIndex?: number;
  sx?: SxProps<Theme>;
}

const DropHintOverlay: React.FC<DropHintOverlayProps> = ({
  hint,
  onDragOver,
  onDrop,
  zIndex = 4,
  sx,
}) => (
  <Box
    onDragOver={onDragOver}
    onDrop={onDrop}
    sx={{
      position: 'absolute',
      inset: 6,
      zIndex,
      pointerEvents: onDragOver || onDrop ? 'auto' : 'none',
      border: '2px dashed',
      borderColor: 'primary.main',
      borderRadius: 2,
      bgcolor: 'rgba(224,112,18,0.06)',
      boxShadow: '0 0 0 1px rgba(224,112,18,0.5), inset 0 0 40px rgba(224,112,18,0.10)',
      display: 'flex',
      alignItems: 'flex-start',
      justifyContent: 'center',
      pt: 3,
      ...sx,
    }}
  >
    <Box
      sx={{
        display: 'flex',
        alignItems: 'center',
        gap: 1,
        px: 1.75,
        py: 0.875,
        borderRadius: 2,
        bgcolor: 'background.paper',
        border: '1px solid',
        borderColor: 'primary.main',
        boxShadow: '0 10px 30px rgba(0,0,0,0.5)',
        fontSize: '0.8125rem',
        fontWeight: 600,
      }}
    >
      <Box component="span" sx={{ color: 'primary.light' }}>
        Drop
      </Box>
      {hint}
    </Box>
  </Box>
);

export default DropHintOverlay;
