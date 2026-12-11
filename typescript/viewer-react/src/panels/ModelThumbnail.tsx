import React from 'react';
import { Box, Typography } from '@mui/material';

interface ModelThumbnailProps {
  /** Thumbnail URL for the model's associated 3D asset, if the host has one. */
  url?: string;
  /** Square edge length in px (default 40). */
  size?: number;
}

/**
 * Square thumbnail for a model's associated 3D asset, with a "3D" placeholder
 * when none is available. Colours come from the MUI theme, so a host restyles
 * it with its own `ThemeProvider` like everything else here.
 */
export const ModelThumbnail: React.FC<ModelThumbnailProps> = ({ url, size = 40 }) => {
  const box = {
    width: size,
    height: size,
    flexShrink: 0,
    borderRadius: 0.5,
    bgcolor: 'action.hover',
  } as const;
  return url ? (
    <Box component="img" src={url} alt="" sx={{ ...box, objectFit: 'cover' }} />
  ) : (
    <Box sx={{ ...box, display: 'flex', alignItems: 'center', justifyContent: 'center' }}>
      <Typography variant="caption" sx={{ fontSize: '0.6rem', color: 'text.disabled' }}>
        3D
      </Typography>
    </Box>
  );
};
