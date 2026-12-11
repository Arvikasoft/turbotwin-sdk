/**
 * Timeline flyout — the development-schedule scrubber for the 3D viewer.
 *
 * Drag the date and only the twins present on that day render — not yet started
 * (`plannedStart` in the future) or already superseded (`plannedEnd` reached)
 * both drop out: the mine as it looked (or will look) then. The hidden set goes
 * over the postMessage bridge as `setHiddenTwins` (replace-set), debounced so a
 * drag sends a handful of messages instead of one per pixel.
 *
 * Generic on purpose: any twin with a DTDL `plannedStart` dateTime property
 * joins the timeline, and a twin without one is never touched. Sibling of
 * TimeMachineBar, which replays *telemetry* history — this one is plan time,
 * reads no temporal history, and needs no replay connection.
 *
 * Opens on TODAY: with no date stored for the project, the viewer shows the
 * site as planned for now. A drag, Play or Clear is remembered per project in
 * localStorage (`useTimeline`); Today goes back to following the current date.
 *
 * Positionless — the host page's tool-rail flyout container places it, and the
 * page keeps it MOUNTED while closed so the hiding survives closing the flyout
 * (same rule as TrajectoryPanel).
 */

import React, { useEffect, useMemo, useState } from 'react';
import { Button, IconButton, Paper, Slider, Stack, Tooltip, Typography } from '@mui/material';
import type { TwinViewerHandle } from '../TwinViewerHost';
import type { TimelineState } from '../plannedTwins';
import { DAY_MS, fmtDay, timelineRange, type PlannedTwin } from '../timelineHidden';
import { ActionIcon } from '../contentIcons';

/** Bridge sends are debounced by this much while the slider is being dragged. */
const SEND_DEBOUNCE_MS = 100;
/** Play advances the date by 1/120th of the range every tick. */
const PLAY_TICK_MS = 200;

export interface TimelinePanelProps {
  /** Show the panel (the Timeline tool is open). Hiding stays applied while
   *  closed — the hooks below run regardless. */
  open: boolean;
  twins: PlannedTwin[];
  /** From `useTimeline` — the page owns it so the rail can show the filter. */
  timeline: TimelineState;
  viewerRef: React.RefObject<TwinViewerHandle | null>;
}

const TimelinePanel: React.FC<TimelinePanelProps> = ({ open, twins, timeline, viewerRef }) => {
  const range = useMemo(() => timelineRange(twins), [twins]);
  // date null = cleared: everything visible, whatever the slider looks like.
  const { date, followsToday, hidden, setPin } = timeline;
  const [playing, setPlaying] = useState(false);

  // Debounced replace-set. `[]` covers cleared, no-schedule, and the initial
  // mount, so there is no path that leaves a stale hidden set behind.
  useEffect(() => {
    const h = setTimeout(() => viewerRef.current?.setHiddenTwins(hidden), SEND_DEBOUNCE_MS);
    return () => clearTimeout(h);
  }, [hidden, viewerRef]);

  // Unmount (leaving the viewer, project switch): show everything again. Runs
  // after the debounce cleanup above, so it always wins.
  useEffect(() => () => viewerRef.current?.setHiddenTwins([]), [viewerRef]);

  // One tick per render: each step pins (and stores) the date, so a paused or
  // finished play is where the next load opens.
  useEffect(() => {
    if (!playing || !range) return;
    const step = Math.max(DAY_MS, (range[1] - range[0]) / 120);
    const h = setTimeout(() => {
      const next = (date ?? range[0]) + step;
      if (next >= range[1]) {
        setPlaying(false);
        setPin(range[1]);
      } else setPin(next);
    }, PLAY_TICK_MS);
    return () => clearTimeout(h);
  }, [playing, range, date, setPin]);

  if (!open || !range) return null;

  return (
    <Paper elevation={3} sx={{ borderRadius: 2, px: 1.5, py: 1, width: 300 }}>
      <Stack spacing={0.5}>
        <Stack direction="row" alignItems="baseline" spacing={1}>
          <Typography variant="caption" sx={{ flex: 1, fontFamily: 'monospace' }}>
            {date == null ? 'all' : fmtDay(date)}
            {followsToday && ' (today)'}
          </Typography>
        </Stack>
        <Tooltip title="Plan date: twins scheduled after this day are hidden">
          <Slider
            size="small"
            min={range[0]}
            max={range[1]}
            step={DAY_MS}
            value={date ?? range[1]}
            valueLabelDisplay="off"
            aria-label="Plan date"
            onChange={(_e, v) => {
              setPlaying(false);
              setPin(v as number);
            }}
            sx={{ mx: 0.5 }}
          />
        </Tooltip>
        <Stack direction="row" alignItems="center" spacing={0.5}>
          <Tooltip title={playing ? 'Pause' : 'Play the plan forward'}>
            <IconButton
              size="small"
              aria-label={playing ? 'Pause timeline' : 'Play timeline'}
              onClick={() => {
                // From Clear, or from a date outside the plan (today often is),
                // play from the first day.
                if (!playing && (date == null || date < range[0] || date >= range[1]))
                  setPin(range[0]);
                setPlaying((p) => !p);
              }}
            >
              {playing ? (
                <ActionIcon.pause fontSize="small" />
              ) : (
                <ActionIcon.play fontSize="small" />
              )}
            </IconButton>
          </Tooltip>
          <Typography variant="caption" color="text.secondary" sx={{ flex: 1 }}>
            {date == null
              ? `${twins.length} scheduled`
              : `${twins.length - hidden.length} of ${twins.length} present`}
          </Typography>
          <Tooltip title="Follow today's date">
            <span>
              <Button
                size="small"
                disabled={followsToday}
                onClick={() => {
                  setPlaying(false);
                  setPin(null);
                }}
              >
                Today
              </Button>
            </span>
          </Tooltip>
          <Tooltip title="Show every scheduled twin regardless of date">
            <span>
              <Button
                size="small"
                disabled={date == null}
                onClick={() => {
                  setPlaying(false);
                  setPin('all');
                }}
              >
                Clear
              </Button>
            </span>
          </Tooltip>
        </Stack>
      </Stack>
    </Paper>
  );
};

export default TimelinePanel;
