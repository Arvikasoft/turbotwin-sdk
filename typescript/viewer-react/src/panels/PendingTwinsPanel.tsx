/**
 * Pending (unsaved) twins panel — the staging area for twins dropped onto the
 * viewer from `AllTwinsPanel`. A dropped twin is held here as a *draft* (no DB
 * write); the user edits its id if desired, then Confirm calls `addTwin` (the
 * actual persistence, owned by `Viewer3DPage`) or Discard throws it away.
 *
 * This keeps the "temporary twin" purely client-side: the read-only Bevy viewer
 * only renders twins that exist in the `digital_twin` subscription, so a draft
 * stays invisible in the 3D scene until it is confirmed and persisted.
 */

import React from 'react';
import {
  Box,
  CircularProgress,
  IconButton,
  Paper,
  TextField,
  Tooltip,
  Typography,
} from '@mui/material';
import CheckIcon from '@mui/icons-material/Check';
import CloseIcon from '@mui/icons-material/Close';
import DoneAllIcon from '@mui/icons-material/DoneAll';
import { useViewerHost } from '../host';
import { ModelThumbnail } from './ModelThumbnail';
import { ActionIcon, ContentIcon } from '../contentIcons';

/** A twin dropped onto the viewer but not yet persisted. */
export interface PendingTwin {
  /** Stable key for this draft (twinId is editable, so can't key on it). */
  localId: string;
  dtmi: string;
  /** Model display name, for the row label + id regeneration. */
  name: string;
  /** Proposed (editable) twin id. */
  twinId: string;
  /** Where the draft was dropped (drop-to-place) — the viewer's raycast result,
   *  set from `pendingTwinPlaced`. Persisted via `add_twin_complete` on Confirm;
   *  absent on a draft staged without a drop position. */
  at?: { lat: number; lon: number; elev: number };
}

interface PendingTwinsPanelProps {
  pending: PendingTwin[];
  /** localIds with an in-flight `addTwin` call. */
  busyIds: Set<string>;
  /** The draft the camera is currently focused on (highlighted). */
  activeLocalId: string | null;
  /** Focus the camera on a draft's placeholder (click a row). */
  onFocus: (localId: string) => void;
  onChangeId: (localId: string, twinId: string) => void;
  onConfirm: (localId: string) => void;
  onDiscard: (localId: string) => void;
  onConfirmAll: () => void;
  onDiscardAll: () => void;
  /** The line under the title. Defaults to the 3D viewer's click-to-place wording. */
  hint?: string;
}

const PendingTwinsPanel: React.FC<PendingTwinsPanelProps> = ({
  pending,
  busyIds,
  activeLocalId,
  onFocus,
  onChangeId,
  onConfirm,
  onDiscard,
  onConfirmAll,
  onDiscardAll,
  hint = 'Not saved yet. Click the ground to place the highlighted draft there, confirm to create it without a location, or discard.',
}) => {
  const thumbnailForDtmi = useViewerHost().thumbnailForDtmi;

  if (pending.length === 0) return null;

  const anyBusy = busyIds.size > 0;

  return (
    <Paper
      elevation={6}
      sx={{
        position: 'absolute',
        bottom: 12,
        right: 12,
        zIndex: 3,
        width: 320,
        maxHeight: 'calc(100% - 24px)',
        display: 'flex',
        flexDirection: 'column',
        p: 1.5,
      }}
    >
      <Box sx={{ display: 'flex', alignItems: 'center', gap: 0.75, mb: 1 }}>
        <ContentIcon.twin fontSize="small" color="action" />
        <Typography variant="subtitle2" sx={{ flex: 1 }}>
          Unsaved twins ({pending.length})
        </Typography>
        <Tooltip title="Confirm all">
          <span>
            <IconButton
              size="small"
              color="primary"
              onClick={onConfirmAll}
              disabled={anyBusy}
              aria-label="Confirm all"
            >
              <DoneAllIcon fontSize="small" />
            </IconButton>
          </span>
        </Tooltip>
        <Tooltip title="Discard all">
          <span>
            <IconButton
              size="small"
              onClick={onDiscardAll}
              disabled={anyBusy}
              aria-label="Discard all"
            >
              <ActionIcon.deleteMany fontSize="small" />
            </IconButton>
          </span>
        </Tooltip>
      </Box>

      <Typography variant="caption" color="text.secondary" sx={{ mb: 1 }}>
        {hint}
      </Typography>

      <Box
        sx={{
          flex: 1,
          minHeight: 0,
          overflow: 'auto',
          display: 'flex',
          flexDirection: 'column',
          gap: 1,
        }}
      >
        {pending.map((p) => {
          const busy = busyIds.has(p.localId);
          const active = p.localId === activeLocalId;
          return (
            <Box
              key={p.localId}
              onClick={() => !busy && onFocus(p.localId)}
              title="Focus the camera on this twin"
              sx={{
                display: 'flex',
                alignItems: 'center',
                gap: 1,
                px: 0.5,
                py: 0.5,
                borderRadius: 1,
                cursor: busy ? 'default' : 'pointer',
                bgcolor: active ? 'action.selected' : 'transparent',
                '&:hover': { bgcolor: active ? 'action.selected' : 'action.hover' },
              }}
            >
              <ModelThumbnail url={thumbnailForDtmi?.(p.dtmi)} size={36} />
              <Box sx={{ minWidth: 0, flex: 1 }}>
                <Typography
                  variant="caption"
                  color="text.secondary"
                  noWrap
                  sx={{ display: 'block' }}
                >
                  {p.name}
                </Typography>
                <TextField
                  size="small"
                  variant="standard"
                  fullWidth
                  value={p.twinId}
                  disabled={busy}
                  onClick={(e) => e.stopPropagation()}
                  onChange={(e) => onChangeId(p.localId, e.target.value)}
                  inputProps={{
                    'aria-label': 'Twin ID',
                    autoCapitalize: 'off',
                    autoCorrect: 'off',
                    spellCheck: false,
                  }}
                />
              </Box>
              {busy ? (
                <CircularProgress size={20} sx={{ mx: 0.5 }} />
              ) : (
                <>
                  <Tooltip title="Confirm — create twin">
                    <IconButton
                      size="small"
                      color="primary"
                      onClick={(e) => {
                        e.stopPropagation();
                        onConfirm(p.localId);
                      }}
                      aria-label="Confirm twin"
                    >
                      <CheckIcon fontSize="small" />
                    </IconButton>
                  </Tooltip>
                  <Tooltip title="Discard">
                    <IconButton
                      size="small"
                      onClick={(e) => {
                        e.stopPropagation();
                        onDiscard(p.localId);
                      }}
                      aria-label="Discard twin"
                    >
                      <CloseIcon fontSize="small" />
                    </IconButton>
                  </Tooltip>
                </>
              )}
            </Box>
          );
        })}
      </Box>
    </Paper>
  );
};

export default PendingTwinsPanel;
