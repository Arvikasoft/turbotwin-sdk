/**
 * Time-machine bar — the replay transport over the 3D viewer.
 *
 * "Enter replay" hands the viewer a window start + speed; the viewer opens its
 * own dedicated `with_replay()` connection and STREAMS the scene back through
 * the server's temporal history (server-driven clock/scrub/speed via the SDK
 * `ReplayController`). Twins move along their real paths, and the sun + star
 * field track the replay clock so the day-night terminator sweeps and the sky
 * wheels as it spins. This bar just drives the transport and follows the clock
 * the viewer streams back — no host-side query, no samples cross the bridge.
 *
 * A "Live sky" toggle (outside replay) pins the scene clock to the real now, so
 * the sun + stars are correct for the present moment.
 */

import React, { useCallback, useEffect, useRef, useState } from 'react';
import {
  Chip,
  IconButton,
  Paper,
  Slider,
  ToggleButton,
  ToggleButtonGroup,
  Tooltip,
  Typography,
} from '@mui/material';
import CloseIcon from '@mui/icons-material/Close';
import WbSunnyIcon from '@mui/icons-material/WbSunny';
import type { ReplayClockMessage } from '../protocol';
import type { TwinViewerHandle } from '../TwinViewerHost';
import { useDynamicTwins } from '../trajectoryData';
import { ActionIcon, ViewIcon } from '../contentIcons';

const SPEEDS = [1, 10, 60, 300, 1000];

/** UTC `YYYY-MM-DD HH:MM:SS` for a millis instant. */
function fmtUtc(ms: number): string {
  if (!Number.isFinite(ms)) return '—';
  return new Date(ms).toISOString().replace('T', ' ').slice(0, 19) + ' UTC';
}

/** Compact label for a minutes window (e.g. 180 → "3h", 4320 → "3d"). */
function fmtRange(minutes: number): string {
  if (minutes < 60) return `${minutes}m`;
  if (minutes < 1440) return `${Math.round(minutes / 60)}h`;
  return `${Math.round(minutes / 1440)}d`;
}

export interface TimeMachineBarProps {
  viewerRef: React.RefObject<TwinViewerHandle | null>;
  clock: ReplayClockMessage | null;
  /** Shared temporal window (minutes) — set in the History panel. */
  rangeMinutes: number;
  /** Show the bar (the History tool is open). While a replay is ENGAGED the
   *  bar stays visible regardless — hiding the transport of a running replay
   *  would strand it. Stays mounted while hidden: the live-sky ticker and
   *  replay state live here. */
  open: boolean;
}

const TimeMachineBar: React.FC<TimeMachineBarProps> = ({
  viewerRef,
  clock,
  rangeMinutes,
  open,
}) => {
  const movingTwins = useDynamicTwins();

  const [active, setActive] = useState(false);
  const [speed, setSpeed] = useState(300);
  const [windowMs, setWindowMs] = useState<[number, number]>([0, 1]);
  const [liveSky, setLiveSky] = useState(false);
  // While dragging the scrubber, follow the drag instead of the clock feed.
  const [scrub, setScrub] = useState<number | null>(null);

  const playing = clock?.playing ?? false;
  const headMs = scrub ?? clock?.clockMillis ?? windowMs[0];

  // Live-sky ticker: pin the scene clock to real now (off during replay). The
  // sun moves ~0.0042°/s, so a 10 s cadence is smooth enough.
  useEffect(() => {
    if (!liveSky || active) return;
    const send = () => viewerRef.current?.setTime(Date.now());
    send();
    const h = setInterval(send, 10_000);
    return () => clearInterval(h);
  }, [liveSky, active, viewerRef]);

  const enterReplay = useCallback(() => {
    if (movingTwins.length === 0) return;
    // The viewer streams from the window start forward to the live tail; the
    // window is just the last `rangeMinutes` (the scrub extent + start cursor).
    const hi = Date.now();
    const lo = hi - rangeMinutes * 60_000;
    setWindowMs([lo, hi]);
    setLiveSky(false);
    viewerRef.current?.replay({
      action: 'enter',
      startMillis: lo,
      endMillis: hi,
      clockMillis: lo,
      speedMilli: speed * 1000,
    });
    setActive(true);
  }, [movingTwins, rangeMinutes, speed, viewerRef]);

  const exitReplay = useCallback(() => {
    viewerRef.current?.replay({ action: 'exit' });
    setActive(false);
    setScrub(null);
  }, [viewerRef]);

  const togglePlay = useCallback(() => {
    viewerRef.current?.replay({ action: playing ? 'pause' : 'play' });
  }, [viewerRef, playing]);

  const onSpeed = useCallback(
    (v: number) => {
      setSpeed(v);
      if (active) viewerRef.current?.replay({ action: 'setSpeed', speedMilli: v * 1000 });
    },
    [active, viewerRef],
  );

  const seekTo = useRef((ms: number) => {
    viewerRef.current?.replay({ action: 'seek', clockMillis: Math.round(ms) });
  });

  if (movingTwins.length === 0 || (!open && !active)) return null;

  return (
    <Paper
      elevation={6}
      sx={{
        position: 'absolute',
        bottom: 16,
        left: '50%',
        transform: 'translateX(-50%)',
        zIndex: 2,
        px: 1.5,
        py: 0.75,
        display: 'flex',
        alignItems: 'center',
        gap: 1.5,
        maxWidth: 'min(900px, calc(100% - 32px))',
        bgcolor: 'rgba(20, 24, 34, 0.94)',
        backdropFilter: 'blur(6px)',
      }}
    >
      {!active ? (
        <>
          <ViewIcon.history fontSize="small" />
          <Tooltip title="Replay the shared time range (set it in the History panel)">
            <Typography variant="caption" color="text.secondary">
              Replay last {fmtRange(rangeMinutes)}
            </Typography>
          </Tooltip>
          <Tooltip title="Start replaying the time range">
            <IconButton
              size="small"
              onClick={enterReplay}
              color="primary"
              aria-label="Start replay"
            >
              <ActionIcon.play />
            </IconButton>
          </Tooltip>
          <Tooltip title="Pin the sun + stars to the real current time">
            <ToggleButton
              size="small"
              value="live"
              selected={liveSky}
              onChange={() => setLiveSky((v) => !v)}
              sx={{ px: 1, py: 0.25 }}
            >
              <WbSunnyIcon fontSize="small" sx={{ mr: 0.5 }} />
              Live sky
            </ToggleButton>
          </Tooltip>
        </>
      ) : (
        <>
          <Tooltip title={playing ? 'Pause' : 'Play'}>
            <IconButton
              size="small"
              onClick={togglePlay}
              color="primary"
              aria-label={playing ? 'Pause' : 'Play'}
            >
              {playing ? <ActionIcon.pause /> : <ActionIcon.play />}
            </IconButton>
          </Tooltip>
          <Tooltip title="Scrub to a moment inside the replay window">
            <Slider
              size="small"
              min={windowMs[0]}
              max={windowMs[1]}
              value={headMs}
              onChange={(_, v) => setScrub(v as number)}
              onChangeCommitted={(_, v) => {
                seekTo.current(v as number);
                setScrub(null);
              }}
              sx={{ flex: 1, minWidth: 160 }}
              aria-label="Replay position"
            />
          </Tooltip>
          <Chip
            size="small"
            label={fmtUtc(headMs)}
            sx={{ fontFamily: 'monospace', fontSize: 11 }}
          />
          <ToggleButtonGroup
            size="small"
            exclusive
            value={speed}
            onChange={(_, v) => v != null && onSpeed(v)}
          >
            {SPEEDS.map((s) => (
              <ToggleButton key={s} value={s} sx={{ px: 0.75, py: 0.25 }}>
                <Tooltip title={`Play at ${s}× real time`}>
                  <span>{s}×</span>
                </Tooltip>
              </ToggleButton>
            ))}
          </ToggleButtonGroup>
          <Tooltip title="Exit replay (back to live)">
            <IconButton size="small" onClick={exitReplay}>
              <CloseIcon />
            </IconButton>
          </Tooltip>
        </>
      )}
    </Paper>
  );
};

export default TimeMachineBar;
