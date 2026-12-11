/**
 * History panel — the viewer tool rail's flyout for temporal twin trails.
 * (File keeps its historical name; the user-facing label is "History", and
 * the replay TimeMachineBar shows only while this tool is open or engaged.)
 *
 * Lists the project's Dynamic twins and toggles a 3D trail per twin over a
 * shared time window at a fixed **interval** ("every N"), so density stays
 * constant as the range grows (instead of a fixed sample count getting coarse).
 * This ships only the trail CONFIG (stream + range + interval + colour) to the
 * viewer (`<TwinViewer3D trails>`); the viewer runs the temporal query itself
 * and projects + renders. See `trajectoryData.ts`.
 *
 * **Live trail** (#720): a switch turns the trails into a moving window that
 * follows the twins live and fades out at the old end (`trail.live`, protocol
 * 37), for all moving twins or only the selected one, over a minutes slider (the
 * desktop app's location trail). See `liveTrail.ts`. While it is on, the
 * per-twin checkboxes and the interval make way for it; the time range stays,
 * since it also drives the replay.
 *
 * Stays MOUNTED while hidden (`open` only gates rendering): the enabled-trail
 * set is component state and the config-shipping effect must keep running, so
 * closing the flyout never clears trails already in the viewer. Positionless —
 * the host page's flyout container places it next to the tool rail.
 */

import React, { useCallback, useEffect, useMemo, useState } from 'react';
import {
  Box,
  Checkbox,
  FormControlLabel,
  IconButton,
  List,
  ListItem,
  ListItemButton,
  ListItemText,
  Paper,
  Slider,
  Switch,
  ToggleButton,
  ToggleButtonGroup,
  Tooltip,
  Typography,
} from '@mui/material';
import CloseIcon from '@mui/icons-material/Close';
import type { MovingTwin } from '../trajectoryData';
import { useTwinName } from '../host';
import type { TrailConfig } from '../TwinViewerHost';
import { LIVE_TRAIL_MINUTES, type LiveTrailScope, liveTrailConfigs } from '../liveTrail';
import { ActionIcon } from '../contentIcons';

/** Shared time-range presets (minutes). */
const RANGES: { label: string; minutes: number }[] = [
  { label: '15m', minutes: 15 },
  { label: '1h', minutes: 60 },
  { label: '3h', minutes: 180 },
  { label: '6h', minutes: 360 },
  { label: '24h', minutes: 1440 },
  { label: '3d', minutes: 4320 },
  { label: '7d', minutes: 10080 },
];

/** The telemetry module's window cap (`MAX_WINDOW_SAMPLES` in
 *  rust-telemetry-module reducers/temporal.rs): the server silently clamps
 *  every window query to this many instants. */
const SERVER_MAX_SAMPLES = 500;

/** Sample interval presets (seconds) — "every N". */
const INTERVALS: { label: string; sec: number }[] = [
  { label: '10s', sec: 10 },
  { label: '30s', sec: 30 },
  { label: '1m', sec: 60 },
  { label: '5m', sec: 300 },
  { label: '15m', sec: 900 },
  { label: '1h', sec: 3600 },
];

export interface TrajectoryPanelProps {
  /** Rendered only while true; state + effects live on regardless. */
  open: boolean;
  onClose: () => void;
  /** The project's Dynamic twins (lifted to the page, which also uses the
   *  count to show/hide the rail button). */
  movingTwins: MovingTwin[];
  onTrailsChange: (trails: TrailConfig[]) => void;
  /** Shared temporal window (minutes) — also drives the replay time machine. */
  rangeMinutes: number;
  onRangeChange: (minutes: number) => void;
  /** The selected twin, for the live trail's "Selected" scope. */
  selectedTwinId?: string | null;
}

const TrajectoryPanel: React.FC<TrajectoryPanelProps> = ({
  open,
  onClose,
  movingTwins,
  onTrailsChange,
  rangeMinutes,
  onRangeChange,
  selectedTwinId = null,
}) => {
  const [enabled, setEnabled] = useState<Set<string>>(new Set());
  const [intervalSec, setIntervalSec] = useState(30);
  const [nonce, setNonce] = useState(0);
  const [live, setLive] = useState(false);
  const [liveMinutes, setLiveMinutes] = useState<number>(LIVE_TRAIL_MINUTES.default);
  const [liveScope, setLiveScope] = useState<LiveTrailScope>('all');
  const nameOf = useTwinName();
  const selectedIsMoving = movingTwins.some((t) => t.twinId === selectedTwinId);

  // Approximate point count for the current range/interval (density hint),
  // clamped to the server's window cap (MAX_WINDOW_SAMPLES in the telemetry
  // module) so the hint matches what actually gets drawn: denser presets are
  // served as 500 evenly spaced instants across the range.
  const { estPoints, capped } = useMemo(() => {
    const raw = Math.max(1, Math.round((rangeMinutes * 60) / intervalSec));
    return { estPoints: Math.min(raw, SERVER_MAX_SAMPLES), capped: raw > SERVER_MAX_SAMPLES };
  }, [rangeMinutes, intervalSec]);

  // Ship the trail CONFIG per enabled twin; the viewer runs the query itself.
  // Bumping `nonce` (the refresh button) re-queries an unchanged window "to now".
  // A live trail replaces the checked trails: its own window, all moving twins
  // or the selected one.
  useEffect(() => {
    const configs: TrailConfig[] = live
      ? liveTrailConfigs(movingTwins, liveScope, selectedTwinId, liveMinutes, nonce)
      : movingTwins
          .filter((t) => enabled.has(t.streamName))
          .map((t) => ({
            trailId: t.streamName,
            streamName: t.streamName,
            rangeMinutes,
            intervalSec,
            colorRgb: t.color,
            nonce,
          }));
    onTrailsChange(configs);
  }, [
    movingTwins,
    enabled,
    rangeMinutes,
    intervalSec,
    nonce,
    onTrailsChange,
    live,
    liveScope,
    liveMinutes,
    selectedTwinId,
  ]);

  const toggleStream = useCallback((streamName: string) => {
    setEnabled((prev) => {
      const next = new Set(prev);
      if (next.has(streamName)) next.delete(streamName);
      else next.add(streamName);
      return next;
    });
  }, []);

  if (!open || movingTwins.length === 0) return null;

  return (
    <Paper
      elevation={6}
      sx={{
        width: 272,
        maxHeight: '100%',
        display: 'flex',
        flexDirection: 'column',
        overflow: 'hidden',
        bgcolor: 'rgba(20, 24, 34, 0.92)',
        backdropFilter: 'blur(6px)',
      }}
    >
      {/* No title: the lit rail icon says which tool this is. */}
      <Box sx={{ display: 'flex', alignItems: 'center', px: 1, pt: 0.5 }}>
        <Tooltip title="Refresh to now">
          <IconButton size="small" onClick={() => setNonce((n) => n + 1)}>
            <ActionIcon.refresh fontSize="small" />
          </IconButton>
        </Tooltip>
        <Tooltip title="Close">
          <IconButton size="small" onClick={onClose} aria-label="Close" sx={{ ml: 'auto' }}>
            <CloseIcon fontSize="small" />
          </IconButton>
        </Tooltip>
      </Box>

      <Box sx={{ px: 1.5, pb: 1.5, overflow: 'auto' }}>
        <Tooltip
          title="Follow the moving twins live: each leaves a line that fades out at the old end"
          placement="right"
        >
          <FormControlLabel
            control={<Switch size="small" checked={live} onChange={(_, on) => setLive(on)} />}
            label={<Typography variant="body2">Live trail</Typography>}
            sx={{ ml: 0, mb: 0.5 }}
          />
        </Tooltip>
        {live && (
          <Box sx={{ mb: 1 }}>
            <Box sx={{ display: 'flex', alignItems: 'baseline', justifyContent: 'space-between' }}>
              <Typography variant="caption" color="text.secondary">
                Last
              </Typography>
              <Typography variant="caption">{liveMinutes} min</Typography>
            </Box>
            <Slider
              size="small"
              min={LIVE_TRAIL_MINUTES.min}
              max={LIVE_TRAIL_MINUTES.sliderMax}
              step={1}
              value={Math.min(liveMinutes, LIVE_TRAIL_MINUTES.sliderMax)}
              onChange={(_, v) => setLiveMinutes(v as number)}
              valueLabelDisplay="auto"
              valueLabelFormat={(v) => `${v} min`}
              aria-label="Live trail length in minutes"
            />
            <ToggleButtonGroup
              size="small"
              exclusive
              value={liveScope}
              onChange={(_, v) => v != null && setLiveScope(v)}
              sx={{ my: 0.5 }}
            >
              <ToggleButton value="all" sx={{ px: 1, py: 0.25 }}>
                <Tooltip title="A trail for every moving twin">
                  <span>All moving</span>
                </Tooltip>
              </ToggleButton>
              <ToggleButton value="selected" sx={{ px: 1, py: 0.25 }}>
                <Tooltip title="A trail for the selected twin only">
                  <span>Selected</span>
                </Tooltip>
              </ToggleButton>
            </ToggleButtonGroup>
            {liveScope === 'selected' && !selectedIsMoving && (
              <Typography variant="caption" color="text.disabled" component="div">
                Select a moving twin to see its trail
              </Typography>
            )}
          </Box>
        )}

        <Typography variant="caption" color="text.secondary">
          {live ? 'Time range (replay)' : 'Time range (trails + replay)'}
        </Typography>
        <ToggleButtonGroup
          size="small"
          exclusive
          value={rangeMinutes}
          onChange={(_, v) => v != null && onRangeChange(v)}
          sx={{ flexWrap: 'wrap', my: 0.5 }}
        >
          {RANGES.map((p) => (
            <ToggleButton key={p.label} value={p.minutes} sx={{ px: 1, py: 0.25 }}>
              <Tooltip title={`Trails and replay reach back ${p.label}`}>
                <span>{p.label}</span>
              </Tooltip>
            </ToggleButton>
          ))}
        </ToggleButtonGroup>

        {!live && (
          <>
            <Box
              sx={{
                display: 'flex',
                alignItems: 'baseline',
                justifyContent: 'space-between',
                mt: 0.5,
              }}
            >
              <Typography variant="caption" color="text.secondary">
                Every
              </Typography>
              <Typography variant="caption" color="text.disabled">
                ~{estPoints.toLocaleString()} pts{capped ? ' (max)' : ''}
              </Typography>
            </Box>
            <ToggleButtonGroup
              size="small"
              exclusive
              value={intervalSec}
              onChange={(_, v) => v != null && setIntervalSec(v)}
              sx={{ flexWrap: 'wrap', my: 0.5 }}
            >
              {INTERVALS.map((p) => (
                <ToggleButton key={p.label} value={p.sec} sx={{ px: 1, py: 0.25 }}>
                  <Tooltip
                    title={`One trail point every ${p.label}. Longer loads faster, shorter shows more detail`}
                  >
                    <span>{p.label}</span>
                  </Tooltip>
                </ToggleButton>
              ))}
            </ToggleButtonGroup>

            <List dense disablePadding sx={{ mt: 0.5 }}>
              {movingTwins.map((t) => (
                <ListItem key={t.streamName} disablePadding>
                  <Tooltip title="Show or hide this twin's trail" placement="right">
                    <ListItemButton dense onClick={() => toggleStream(t.streamName)} sx={{ py: 0 }}>
                      <Checkbox
                        edge="start"
                        size="small"
                        checked={enabled.has(t.streamName)}
                        tabIndex={-1}
                        disableRipple
                        sx={{
                          color: `rgb(${t.color[0]}, ${t.color[1]}, ${t.color[2]})`,
                          '&.Mui-checked': {
                            color: `rgb(${t.color[0]}, ${t.color[1]}, ${t.color[2]})`,
                          },
                        }}
                      />
                      <ListItemText
                        primary={<span title={t.twinId}>{nameOf(t.twinId)}</span>}
                        secondary={t.streamName}
                        primaryTypographyProps={{ variant: 'body2', noWrap: true }}
                        secondaryTypographyProps={{ variant: 'caption', noWrap: true }}
                      />
                    </ListItemButton>
                  </Tooltip>
                </ListItem>
              ))}
            </List>
          </>
        )}
      </Box>
    </Paper>
  );
};

export default TrajectoryPanel;
