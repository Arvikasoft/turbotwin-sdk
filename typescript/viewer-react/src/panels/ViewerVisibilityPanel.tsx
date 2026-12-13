/**
 * The Display panel of the 3D viewer: what the scene draws over the twins,
 * one section per layer (Markers, Geospatial shapes, Relationships, Ground
 * grid), built from `DisplaySection` like the twin map's Display flyout.
 * Future show/hide settings belong here, not in the map-type control.
 *
 * Positionless: the host page's tool-rail flyout container places it.
 * Host-owned (no UI inside the viewer canvas); each control reaches the
 * viewer over the postMessage bridge (`setGridVisible` / `setTagMarkersVisible`
 * / `setTagMarkerOcclusion` / `setTagMarkerLabelsVisible` /
 * `setTagMarkerDistanceScale` / `setGeoPropertiesVisible` /
 * `setRelationshipLinesVisible`). Persistence, Reset and the fold state are
 * the host page's business.
 */

import { useState } from 'react';
import {
  Box,
  Button,
  Checkbox,
  FormControl,
  IconButton,
  ListItemText,
  MenuItem,
  Paper,
  Select,
  Slider,
  Stack,
  ToggleButton,
  ToggleButtonGroup,
  Tooltip,
  Typography,
} from '@mui/material';

import type { TagOcclusionMode } from '../protocol';
import { ActionIcon, ContentIcon } from '../contentIcons';
import {
  DisplayHeader,
  DisplayOption,
  DisplaySection,
  DisplaySwitchRow,
  type DisplayOpenSections,
} from './DisplaySection';
import { geospatialSummary, markersSummary, relationshipsSummary } from './displaySummary';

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
  onReset,
  openSections,
  onOpenSectionsChange,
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
  /** Name pills on the markers (icons stay): "Name labels". */
  tagMarkerLabelsVisible: boolean;
  onTagMarkerLabelsChange: (visible: boolean) => void;
  /** Far/Close band multiplier, 0.1..5 (1 = default): "Fade distance". */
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
  /** Header "Reset": the host puts every section except Relationships back
   *  to its defaults (and forgets the stored values). No Reset without it. */
  onReset?: () => void;
  /** Which sections are folded open (keys `markers`, `relationships`). The
   *  host keeps it, since the flyout unmounts on close; without it the panel
   *  keeps its own, folded on every open. */
  openSections?: DisplayOpenSections;
  onOpenSectionsChange?: (open: DisplayOpenSections) => void;
}) {
  const [ownOpen, setOwnOpen] = useState<DisplayOpenSections>({});
  const open = openSections ?? ownOpen;
  const fold = (key: string) => ({
    open: !!open[key],
    onOpenChange: (o: boolean) => (onOpenSectionsChange ?? setOwnOpen)({ ...open, [key]: o }),
  });

  return (
    <Paper
      elevation={3}
      sx={{ borderRadius: 2, px: 1.5, py: 0.5, width: 320, maxHeight: '100%', overflowY: 'auto' }}
    >
      <DisplayHeader onReset={onReset} />
      <DisplaySection
        icon={<ContentIcon.location fontSize="small" />}
        title="Markers"
        summary={markersSummary({
          visible: tagMarkersVisible,
          labels: tagMarkerLabelsVisible,
          occlusion: tagOcclusion,
        })}
        checked={tagMarkersVisible}
        onCheckedChange={onTagMarkersChange}
        hint="Floating icons that mark where each twin is"
        {...fold('markers')}
      >
        <DisplaySwitchRow
          label="Name labels"
          hint="Name pills under the marker icons"
          checked={tagMarkerLabelsVisible}
          onChange={onTagMarkerLabelsChange}
        />
        {/* "Terrain" is the default: on a mine site a marker floating over
            the hillside above its twin reads as a twin on the surface. */}
        <DisplayOption label="Hidden behind">
          <ToggleButtonGroup
            exclusive
            fullWidth
            value={tagOcclusion}
            onChange={(_e, v: TagOcclusionMode | null) => v && onTagOcclusionChange(v)}
            aria-label="Markers hidden behind"
          >
            <ToggleButton value="none" sx={{ textTransform: 'none' }}>
              <Tooltip title="Markers always draw on top">
                <span>Nothing</span>
              </Tooltip>
            </ToggleButton>
            <ToggleButton value="terrain" sx={{ textTransform: 'none' }}>
              <Tooltip title="The terrain hides markers behind it; buildings and twins do not">
                <span>Terrain</span>
              </Tooltip>
            </ToggleButton>
            <ToggleButton value="all" sx={{ textTransform: 'none' }}>
              <Tooltip title="Anything in front of a marker hides it">
                <span>Everything</span>
              </Tooltip>
            </ToggleButton>
          </ToggleButtonGroup>
        </DisplayOption>
        <DisplayOption label="Fade distance">
          <Tooltip
            title="Scales the distance at which markers shrink and fade out. 1 is the default"
            placement="right"
          >
            <Stack direction="row" spacing={1.5} alignItems="center" sx={{ pl: 1, minHeight: 44 }}>
              <Slider
                size="small"
                min={0.1}
                max={5}
                step={0.1}
                value={tagMarkerDistanceScale}
                onChange={(_e, v) => onTagMarkerDistanceScaleChange(Array.isArray(v) ? v[0] : v)}
                aria-label="Marker fade distance"
              />
              <Typography variant="caption" sx={{ minWidth: 32, textAlign: 'right' }}>
                {tagMarkerDistanceScale.toFixed(1)}x
              </Typography>
            </Stack>
          </Tooltip>
        </DisplayOption>
      </DisplaySection>
      <DisplaySection
        icon={<ContentIcon.geospatialShape fontSize="small" />}
        title="Geospatial shapes"
        summary={geospatialSummary(geoPropertiesVisible)}
        checked={geoPropertiesVisible}
        onCheckedChange={onGeoPropertiesChange}
        hint="Roads, areas and points stored as twin geospatial properties"
      />
      <DisplaySection
        icon={<ContentIcon.relationship fontSize="small" />}
        title="Relationships"
        summary={relationshipsSummary({
          enabledTypes: relationshipTypes.filter((t) => enabledRelationshipTypes.has(t)).length,
          totalTypes: relationshipTypes.length,
          customTwins: customRelationshipTwins.length,
        })}
        {...fold('relationships')}
      >
        <RelationshipFilter
          relationshipTypes={relationshipTypes}
          enabledRelationshipTypes={enabledRelationshipTypes}
          onSetRelationshipTypes={onSetRelationshipTypes}
          onSetAllRelationshipTypes={onSetAllRelationshipTypes}
          customRelationshipTwins={customRelationshipTwins}
          onRemoveCustomRelationship={onRemoveCustomRelationship}
          nameOf={nameOf}
        />
      </DisplaySection>
      <DisplaySection
        icon={<ContentIcon.groundGrid fontSize="small" />}
        title="Ground grid"
        checked={gridVisible}
        onCheckedChange={onGridChange}
        hint="Reference grid on the ground plane around the project origin"
      />
    </Paper>
  );
}

/** The body of the Relationships section: filter lines by type, and any
 * per-twin "Show relationships" from the context menu appears below as a
 * custom filter. An edge shows if ANY ticked filter (type or custom) matches
 * it. It draws no icon or title of its own: the `DisplaySection` header
 * around it does. Exported for hosts with their own Display panel (the twin
 * map). */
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
        <Typography variant="caption" color="text.secondary" fontWeight={500}>
          Types
        </Typography>
        <Box>
          <Tooltip title="Draw lines for every relationship type">
            <span>
              <Button
                size="small"
                sx={{ minWidth: 44, minHeight: 44, px: 0.75, textTransform: 'none' }}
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
                sx={{ minWidth: 44, minHeight: 44, px: 0.75, textTransform: 'none' }}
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
