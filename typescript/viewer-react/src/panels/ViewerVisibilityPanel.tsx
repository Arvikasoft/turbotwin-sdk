/**
 * Visibility flyout for the 3D viewer — the show/hide switches for scene
 * overlays: the metric ground grid, the tag markers (billboards over located
 * twins), and the all-relationship lines (harmonizing with the Graph page).
 * Future show/hide toggles belong here, not in the map-type control.
 *
 * Positionless — the host page's tool-rail flyout container places it.
 * Host-owned (no UI inside the viewer canvas); each switch reaches the
 * viewer over the postMessage bridge (`setGridVisible` / `setTagMarkersVisible`
 * / `setTagMarkerOcclusion` / `setRelationshipLinesVisible`). Persistence is the host page's business.
 */

import {
  Box,
  Button,
  Checkbox,
  Divider,
  FormControl,
  FormControlLabel,
  IconButton,
  ListItemText,
  MenuItem,
  Paper,
  Select,
  Slider,
  Stack,
  Switch,
  ToggleButton,
  ToggleButtonGroup,
  Tooltip,
  Typography,
} from '@mui/material';

import type { TagOcclusionMode } from '../protocol';
import { ActionIcon, ContentIcon } from '../contentIcons';

function Row({
  label,
  hint,
  checked,
  onChange,
}: {
  label: string;
  /** Hover description. */
  hint: string;
  checked: boolean;
  onChange: (visible: boolean) => void;
}) {
  return (
    <Tooltip title={hint} placement="right">
      <FormControlLabel
        control={<Switch size="small" checked={checked} onChange={(_e, v) => onChange(v)} />}
        label={<Typography variant="body2">{label}</Typography>}
        sx={{ mx: 0 }}
      />
    </Tooltip>
  );
}

export default function ViewerVisibilityPanel({
  gridVisible,
  onGridChange,
  tagMarkersVisible,
  onTagMarkersChange,
  geoPropertiesVisible,
  onGeoPropertiesChange,
  tagOcclusion,
  onTagOcclusionChange,
  tagMarkerLabelsVisible,
  onTagMarkerLabelsChange,
  tagMarkerDistanceScale,
  onTagMarkerDistanceScaleChange,
  relationshipTypes,
  enabledRelationshipTypes,
  onSetRelationshipTypes,
  onSetAllRelationshipTypes,
  customRelationshipTwins,
  onRemoveCustomRelationship,
  nameOf,
}: {
  gridVisible: boolean;
  onGridChange: (visible: boolean) => void;
  tagMarkersVisible: boolean;
  onTagMarkersChange: (visible: boolean) => void;
  /** Twins' geospatial properties (roads, areas, points). */
  geoPropertiesVisible: boolean;
  onGeoPropertiesChange: (visible: boolean) => void;
  tagOcclusion: TagOcclusionMode;
  onTagOcclusionChange: (mode: TagOcclusionMode) => void;
  /** Label pills on the markers (icons stay). The Unreal marker panel's "Labels". */
  tagMarkerLabelsVisible: boolean;
  onTagMarkerLabelsChange: (visible: boolean) => void;
  /** Far/Close band multiplier, 0.1..5 (1 = default). The Unreal panel's "Distance Scale". */
  tagMarkerDistanceScale: number;
  onTagMarkerDistanceScaleChange: (scale: number) => void;
  /** Relationship filter list. `relationshipTypes` = every type in the project;
   *  `enabledRelationshipTypes` = the ticked ones (the "by type" filters).
   *  `customRelationshipTwins` = per-twin filters added from the context menu. */
  relationshipTypes: string[];
  enabledRelationshipTypes: ReadonlySet<string>;
  onSetRelationshipTypes: (types: string[]) => void;
  onSetAllRelationshipTypes: (enabled: boolean) => void;
  customRelationshipTwins: string[];
  onRemoveCustomRelationship: (twinId: string) => void;
  nameOf: (twinId: string) => string;
}) {
  return (
    <Paper elevation={3} sx={{ borderRadius: 2, px: 1.5, py: 1 }}>
      <Stack spacing={0.25}>
        <Row
          label="Ground grid"
          hint="Reference grid on the ground plane around the project origin"
          checked={gridVisible}
          onChange={onGridChange}
        />
        <Row
          label="Geospatial"
          hint="Roads, areas and points stored as twin geospatial properties"
          checked={geoPropertiesVisible}
          onChange={onGeoPropertiesChange}
        />
        <Row
          label="Tag markers"
          hint="Floating icons that mark where each twin is"
          checked={tagMarkersVisible}
          onChange={onTagMarkersChange}
        />
        {/* Occlusion is a property OF the markers, so it sits under them and
            greys out with them. "Terrain" is the default: on a mine site a
            marker floating over the hillside above its twin reads as a twin
            that is on the surface. */}
        <Stack sx={{ pl: 1.5, pb: 0.5, opacity: tagMarkersVisible ? 1 : 0.5 }} spacing={0.5}>
          <Tooltip title="Name pills under the marker icons" placement="right">
            <FormControlLabel
              control={
                <Switch
                  size="small"
                  disabled={!tagMarkersVisible}
                  checked={tagMarkerLabelsVisible}
                  onChange={(_e, v) => onTagMarkerLabelsChange(v)}
                />
              }
              label={<Typography variant="body2">Labels</Typography>}
              sx={{ mx: 0 }}
            />
          </Tooltip>
          <Tooltip
            title="Scales the distance at which markers shrink and fade out. 1 is the default"
            placement="right"
          >
            <Stack direction="row" spacing={1} alignItems="center" sx={{ pr: 1 }}>
              <Typography variant="caption" color="text.secondary" sx={{ whiteSpace: 'nowrap' }}>
                Distance scale
              </Typography>
              <Slider
                size="small"
                disabled={!tagMarkersVisible}
                min={0.1}
                max={5}
                step={0.1}
                value={tagMarkerDistanceScale}
                onChange={(_e, v) => onTagMarkerDistanceScaleChange(Array.isArray(v) ? v[0] : v)}
                aria-label="Tag marker distance scale"
              />
              <Typography variant="caption" sx={{ minWidth: 28, textAlign: 'right' }}>
                {tagMarkerDistanceScale.toFixed(1)}
              </Typography>
            </Stack>
          </Tooltip>
          <Typography variant="caption" color="text.secondary">
            Hide markers behind
          </Typography>
          <ToggleButtonGroup
            size="small"
            exclusive
            disabled={!tagMarkersVisible}
            value={tagOcclusion}
            onChange={(_e, v: TagOcclusionMode | null) => v && onTagOcclusionChange(v)}
            aria-label="Tag marker occlusion"
          >
            <ToggleButton value="none" sx={{ textTransform: 'none', px: 1 }}>
              <Tooltip title="Markers always draw on top">
                <span>Nothing</span>
              </Tooltip>
            </ToggleButton>
            <ToggleButton value="terrain" sx={{ textTransform: 'none', px: 1 }}>
              <Tooltip title="The terrain hides markers behind it; buildings and twins do not">
                <span>Terrain</span>
              </Tooltip>
            </ToggleButton>
            <ToggleButton value="all" sx={{ textTransform: 'none', px: 1 }}>
              <Tooltip title="Anything in front of a marker hides it">
                <span>Everything</span>
              </Tooltip>
            </ToggleButton>
          </ToggleButtonGroup>
        </Stack>
        <Divider sx={{ my: 0.5 }} />
        <RelationshipFilter
          relationshipTypes={relationshipTypes}
          enabledRelationshipTypes={enabledRelationshipTypes}
          onSetRelationshipTypes={onSetRelationshipTypes}
          onSetAllRelationshipTypes={onSetAllRelationshipTypes}
          customRelationshipTwins={customRelationshipTwins}
          onRemoveCustomRelationship={onRemoveCustomRelationship}
          nameOf={nameOf}
        />
      </Stack>
    </Paper>
  );
}

/** The Relationships section: filter lines by type, and any per-twin "Show
 * relationships" from the context menu appears below as a custom filter. An
 * edge shows if ANY ticked filter (type or custom) matches it. Exported for
 * hosts with their own visibility panel (the twin map). */
export function RelationshipFilter({
  relationshipTypes,
  enabledRelationshipTypes,
  onSetRelationshipTypes,
  onSetAllRelationshipTypes,
  customRelationshipTwins,
  onRemoveCustomRelationship,
  nameOf,
}: {
  /** `relationshipTypes` = every type in the project; `enabledRelationshipTypes` = the
   *  ticked ones (the "by type" filters); `customRelationshipTwins` = per-twin
   *  filters added from a twin menu. */
  relationshipTypes: string[];
  enabledRelationshipTypes: ReadonlySet<string>;
  onSetRelationshipTypes: (types: string[]) => void;
  onSetAllRelationshipTypes: (enabled: boolean) => void;
  customRelationshipTwins: string[];
  onRemoveCustomRelationship: (twinId: string) => void;
  nameOf: (twinId: string) => string;
}) {
  return (
    <Stack spacing={0.25}>
      <Stack direction="row" alignItems="center" justifyContent="space-between">
        <Typography
          variant="body2"
          fontWeight={600}
          sx={{ display: 'flex', alignItems: 'center', gap: 0.75 }}
        >
          <ContentIcon.relationship fontSize="small" color="action" />
          Relationships
        </Typography>
        <Box>
          <Tooltip title="Draw lines for every relationship type">
            <span>
              <Button
                size="small"
                sx={{ minWidth: 0, px: 0.75, textTransform: 'none' }}
                // Primary (orange) only while it IS the state; otherwise
                // plain, so the pair reads as a toggle and not a CTA.
                color={
                  relationshipTypes.length > 0 &&
                  enabledRelationshipTypes.size === relationshipTypes.length
                    ? 'primary'
                    : 'inherit'
                }
                disabled={relationshipTypes.length === 0}
                onClick={() => onSetAllRelationshipTypes(true)}
              >
                All
              </Button>
            </span>
          </Tooltip>
          <Tooltip title="Hide all relationship lines, including per-twin filters">
            <span>
              <Button
                size="small"
                color="inherit"
                sx={{ minWidth: 0, px: 0.75, textTransform: 'none' }}
                // Active whenever ANY relationship filter is on — type OR custom;
                // clears them all. Inactive only when nothing is filtered.
                disabled={
                  enabledRelationshipTypes.size === 0 && customRelationshipTwins.length === 0
                }
                onClick={() => {
                  onSetAllRelationshipTypes(false);
                  customRelationshipTwins.forEach((id) => onRemoveCustomRelationship(id));
                }}
              >
                None
              </Button>
            </span>
          </Tooltip>
        </Box>
      </Stack>
      {relationshipTypes.length === 0 ? (
        <Typography variant="caption" color="text.secondary" sx={{ pl: 0.5 }}>
          No relationships in this project.
        </Typography>
      ) : (
        <Tooltip title="Pick which relationship types draw lines between twins" placement="right">
          <FormControl size="small" fullWidth sx={{ mt: 0.25 }}>
            <Select
              multiple
              displayEmpty
              value={relationshipTypes.filter((t) => enabledRelationshipTypes.has(t))}
              onChange={(e) => {
                const v = e.target.value;
                onSetRelationshipTypes(typeof v === 'string' ? v.split(',') : v);
              }}
              renderValue={(selected) =>
                selected.length === 0 ? (
                  <Typography variant="body2" color="text.secondary">
                    Filter by type…
                  </Typography>
                ) : selected.length === relationshipTypes.length ? (
                  <Typography variant="body2">All types ({selected.length})</Typography>
                ) : (
                  <Typography variant="body2" noWrap>
                    {selected.join(', ')}
                  </Typography>
                )
              }
              MenuProps={{ PaperProps: { style: { maxHeight: 320 } } }}
            >
              {relationshipTypes.map((type) => (
                <MenuItem key={type} value={type} dense>
                  <Checkbox size="small" checked={enabledRelationshipTypes.has(type)} />
                  <ListItemText primary={type} />
                </MenuItem>
              ))}
            </Select>
          </FormControl>
        </Tooltip>
      )}
      {customRelationshipTwins.length > 0 && (
        <>
          <Typography variant="caption" color="text.secondary" sx={{ pl: 0.5, pt: 0.5 }}>
            Custom (from a twin)
          </Typography>
          <Stack sx={{ pl: 0.5 }}>
            {customRelationshipTwins.map((twinId) => (
              <Stack
                key={twinId}
                direction="row"
                alignItems="center"
                justifyContent="space-between"
                sx={{ pr: 0.5 }}
              >
                <Typography variant="body2" noWrap title={twinId} sx={{ maxWidth: 180 }}>
                  {nameOf(twinId)}
                </Typography>
                <Tooltip title="Stop showing this twin's relationships">
                  <IconButton
                    size="small"
                    aria-label={`Remove ${nameOf(twinId)} relationships filter`}
                    onClick={() => onRemoveCustomRelationship(twinId)}
                  >
                    <ActionIcon.remove fontSize="inherit" />
                  </IconButton>
                </Tooltip>
              </Stack>
            ))}
          </Stack>
        </>
      )}
    </Stack>
  );
}
