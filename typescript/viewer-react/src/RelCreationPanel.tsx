/**
 * RelCreationPanel: the floating, model-aware "Create relationship" wizard,
 * shared by every surface that offers the action (graph canvas, 3D viewer,
 * map). The option lists come from `relationshipTargets.ts`.
 *
 * Pure presentational: the parent owns the `RelCreationModeState`, both option
 * lists (availableRelationships / validTargets, from `relWizardOptions`), every
 * handler, and its own scene flow (marking valid twins, click-to-pick the
 * target). This component only renders the wizard. The parent gates the mount
 * on a non-null mode.
 *
 * One form: the relationship and the target are picked in either order, each
 * list narrowed by the other's pick. A lone relationship option is picked by
 * itself. `mode.step` is `preview` once a target is picked.
 */
import { useEffect } from 'react';
import {
  Autocomplete,
  Box,
  Button,
  Chip,
  IconButton,
  Paper,
  TextField,
  Typography,
} from '@mui/material';
import CloseIcon from '@mui/icons-material/Close';
import type { RelationshipDef } from './relationshipTargets';
import { modelDisplayName } from './map/modelLabel';

/** The in-progress relationship-creation wizard state. */
export interface RelCreationModeState {
  /** `selectTarget` until a target is picked, then `preview`. */
  step: 'selectTarget' | 'preview';
  sourceTwinId: string;
  sourceDtmi: string;
  selectedRelationship: RelationshipDef | null;
  targetTwinId: string | null;
  /** Set when the wizard RETARGETS this existing relationship instead of
   *  creating one: the relationship type is fixed, only the target is picked. */
  retargetRelationshipId?: string;
}

export interface RelCreationPanelProps {
  mode: RelCreationModeState;
  /** Display name for a twin, falling back to its id. */
  nameOf: (twinId: string) => string;
  availableRelationships: RelationshipDef[];
  validTargets: ReadonlySet<string>;
  /** Null clears the pick. */
  onSelectRelationship: (rel: RelationshipDef | null) => void;
  /** Null clears the pick. */
  onSelectTarget: (targetTwinId: string | null) => void;
  onCancel: () => void;
  onConfirm: () => void;
}

const labelWithId = (nameOf: (twinId: string) => string, twinId: string) => {
  const name = nameOf(twinId);
  return name === twinId ? twinId : `${name} (${twinId})`;
};

export default function RelCreationPanel({
  mode,
  nameOf,
  availableRelationships,
  validTargets,
  onSelectRelationship,
  onSelectTarget,
  onCancel,
  onConfirm,
}: RelCreationPanelProps) {
  const rel = mode.selectedRelationship;
  const target = mode.targetTwinId;
  const only = !rel && availableRelationships.length === 1 ? availableRelationships[0] : null;
  useEffect(() => {
    if (only) onSelectRelationship(only);
  }, [only]); // eslint-disable-line react-hooks/exhaustive-deps

  const error =
    availableRelationships.length > 0
      ? null
      : target
        ? `No relationship type allows ${nameOf(mode.sourceTwinId)} → ${nameOf(target)}`
        : `${modelDisplayName({ dtmi: mode.sourceDtmi })} has no relationship types`;
  const ready = !!rel && !!target && !error;
  const verb = mode.retargetRelationshipId ? 'Retarget' : 'Create';

  return (
    <Paper
      elevation={4}
      sx={{
        position: 'absolute',
        top: 12,
        left: '50%',
        transform: 'translateX(-50%)',
        zIndex: 1002,
        px: 2.5,
        py: 1.5,
        bgcolor: 'background.paper',
        borderRadius: 2,
        minWidth: 380,
        maxWidth: 500,
        border: '1px solid',
        borderColor: ready ? '#4caf50' : 'primary.main',
      }}
    >
      {/* Header */}
      <Box sx={{ display: 'flex', alignItems: 'center', justifyContent: 'space-between', mb: 1 }}>
        <Typography variant="subtitle2" sx={{ fontWeight: 600 }}>
          {verb} Relationship
        </Typography>
        <IconButton size="small" onClick={onCancel}>
          <CloseIcon fontSize="small" />
        </IconButton>
      </Box>

      {/* Source twin info */}
      <Typography variant="caption" color="text.secondary" sx={{ display: 'block', mb: 1 }}>
        From: <strong title={mode.sourceTwinId}>{nameOf(mode.sourceTwinId)}</strong>
        <Chip
          label={modelDisplayName({ dtmi: mode.sourceDtmi })}
          size="small"
          sx={{ ml: 1, height: 18, fontSize: '0.65rem' }}
        />
      </Typography>

      <Autocomplete
        size="small"
        options={availableRelationships}
        value={rel}
        getOptionLabel={(r) =>
          `${r.name} → ${r.targetDtmi ? modelDisplayName({ dtmi: r.targetDtmi }) : 'any'}`
        }
        isOptionEqualToValue={(opt, val) =>
          opt.name === val.name && opt.parentDtmi === val.parentDtmi
        }
        onChange={(_, value) => onSelectRelationship(value)}
        disabled={!!mode.retargetRelationshipId}
        renderInput={(params) => (
          <TextField {...params} label="Relationship" placeholder="Choose a relationship type..." />
        )}
        noOptionsText="No relationship types"
        disableListWrap
        sx={{ mb: 1.5 }}
      />

      <Autocomplete
        size="small"
        options={Array.from(validTargets)}
        value={target}
        getOptionLabel={(twinId) => labelWithId(nameOf, twinId)}
        onChange={(_, value) => onSelectTarget(value)}
        renderInput={(params) => (
          <TextField
            {...params}
            label="Target Twin"
            placeholder="Select or click a highlighted twin..."
            autoFocus
          />
        )}
        noOptionsText="No valid targets found"
        disableListWrap
      />
      <Typography variant="caption" color="text.secondary" sx={{ display: 'block', mt: 0.5 }}>
        {validTargets.size} valid target{validTargets.size !== 1 ? 's' : ''}: click a highlighted
        twin or use the dropdown
      </Typography>

      {error && (
        <Typography variant="caption" color="error" sx={{ display: 'block', mt: 0.5 }}>
          {error}
        </Typography>
      )}

      <Box sx={{ display: 'flex', gap: 1, justifyContent: 'flex-end', mt: 1.5 }}>
        <Button size="small" onClick={onCancel}>
          Cancel
        </Button>
        <Button
          size="small"
          variant="contained"
          color="success"
          disabled={!ready}
          onClick={onConfirm}
        >
          {verb} Relationship
        </Button>
      </Box>
    </Paper>
  );
}
