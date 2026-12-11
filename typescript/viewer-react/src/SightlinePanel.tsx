/**
 * The Sightline tool's panel at the bottom centre of the stage (the measure
 * readout's slot): the scrubber, readouts and transport, the eye height,
 * speed and look-at settings. It has one shape from the moment the tool arms;
 * until a start is placed the transport is disabled and the readout row
 * carries the hint. The viewer reports the line and the flight
 * (`sightlineChanged`, `pathProgress`) into `state`; this component sends
 * `flyAlongPath` with the look target and drives `setPathPlayback`.
 */
import React, { useEffect, useRef, useState } from 'react';
import {
  Autocomplete,
  Box,
  IconButton,
  InputAdornment,
  Slider,
  TextField,
  ToggleButton,
  Typography,
} from '@mui/material';
import { ActionIcon, ContentIcon } from './contentIcons';
import type { TwinViewerHandle } from './TwinViewerHost';
import type { UnitSystem } from './protocol';
import type { GeoVertex } from './map/geoValue';
import { driveDurationMillis, lineOfSightPath } from './lineOfSight';
import {
  cutLine,
  isPlaying,
  pointAtFraction,
  saveSightlinePrefs,
  seekPositionMilli,
  stationM,
  straightDistanceM,
  type SightlineAction,
  type SightlineState,
} from './sightline';
import {
  fmtElevation,
  fmtLength,
  fromDisplayLength,
  fromDisplaySpeed,
  lengthUnit,
  speedUnit,
  toDisplayLength,
  toDisplaySpeed,
} from './units';

const PANEL_SX = {
  position: 'absolute',
  bottom: 16,
  left: '50%',
  transform: 'translateX(-50%)',
  zIndex: 3,
  width: 640,
  maxWidth: 'calc(100% - 32px)',
  px: 1.5,
  py: 1,
  borderRadius: 2,
  bgcolor: 'background.paper',
  boxShadow: 3,
  display: 'flex',
  flexDirection: 'column',
  gap: 0.75,
} as const;

const HINT = 'Hover a line to choose where to start, click to place. Ends snap.';
/** A setting edited mid-drive restarts the drive this long after the last keystroke. */
const RESTART_DEBOUNCE_MS = 400;

let flightSeq = 0;

export interface SightlinePanelProps {
  state: SightlineState;
  dispatch: React.Dispatch<SightlineAction>;
  viewer: React.RefObject<TwinViewerHandle | null>;
  units?: UnitSystem;
  /** The locked line's vertices in line order (`driveVertices`), null when
   *  the page cannot resolve them or one lacks an elevation. */
  vertices: GeoVertex[] | null;
  /** The project's twins, for the look-at field. */
  twinIds: readonly string[];
  nameOf: (twinId: string) => string;
  /** A twin's location, null when the page does not know it. */
  locate: (twinId: string) => GeoVertex | null;
  /** The twin selected in the scene: "pick in scene" takes it at once. */
  selectedTwinId: string | null;
  notify: (message: string) => void;
}

export default function SightlinePanel({
  state,
  dispatch,
  viewer,
  units,
  vertices,
  twinIds,
  nameOf,
  locate,
  selectedTwinId,
  notify,
}: SightlinePanelProps) {
  const { line, flight, progress, prefs } = state;
  // A flight the user stopped (or replaced) ends `interrupted`: no toast.
  const stopped = useRef<number | null>(null);
  const stateRef = useRef(state);
  stateRef.current = state;
  // The scrubber thumb while the user drags it: progress echoes lag the seek.
  const [drag, setDrag] = useState<number | null>(null);
  // A stored target from another project is no target here.
  const targetId =
    prefs.targetTwinId && twinIds.includes(prefs.targetTwinId) ? prefs.targetTwinId : null;

  useEffect(() => saveSightlinePrefs(prefs), [prefs]);
  // Disarmed (close, or another tool took over) mid-drive: stop the camera.
  useEffect(
    () => () => {
      const f = stateRef.current.flight;
      if (f) {
        stopped.current = f.id;
        viewer.current?.stopCamera();
      }
    },
    [viewer],
  );

  const playing = isPlaying(state);
  const flyingReverse = !!flight && flight.toM < flight.fromM;
  const playback = (opts: { playing: boolean; reverse?: boolean; positionMilli?: number }) =>
    viewer.current?.setPathPlayback({
      reverse: progress?.reverse ?? false,
      ...opts,
    });

  /** Start a drive from station `fromM` with the current settings. */
  const startDrive = (fromM: number) => {
    const s = stateRef.current;
    const l = s.line;
    if (!l || !vertices) return;
    const { prefs: p } = s;
    const cut = cutLine(vertices, l.totalM > 0 ? fromM / l.totalM : 0, p.reverse);
    if (cut.length < 2) return notify('Nothing left to drive this way: reverse or move the start');
    const { points, lengthM } = lineOfSightPath(cut, { eyeHeightM: p.eyeHeightM });
    const id = ++flightSeq;
    const target = p.targetTwinId && twinIds.includes(p.targetTwinId) ? p.targetTwinId : null;
    dispatch({ type: 'flying', flight: { id, fromM, toM: p.reverse ? 0 : l.totalM } });
    viewer.current
      ?.request({
        type: 'flyAlongPath',
        points,
        durationMillis: driveDurationMillis(lengthM, p.speedMps),
        ...(target && { lookAt: { twinId: target } }),
      })
      .then((done) => {
        dispatch({ type: 'ended', id, completed: done.outcome === 'completed' });
        if (done.outcome !== 'completed' && stopped.current !== id)
          notify(`Drive ended: ${done.reason ?? done.outcome}`);
      })
      .catch(() => {
        /* viewer went away - nothing to report */
      });
  };

  // A setting changed while paused: the resume rebuilds the flight instead.
  const dirty = useRef(false);
  const restartHere = () => {
    const s = stateRef.current;
    const here = stationM(s);
    stop();
    dispatch({ type: 'seek', m: here });
    startDrive(here);
  };

  const play = () => {
    if (flight) {
      if (dirty.current) return restartHere();
      return playback({ playing: true });
    }
    // After an arrival, play means play again from the placed start.
    startDrive(state.startM);
  };

  // A Drive row locked the line and asked for a drive.
  useEffect(() => {
    if (state.autoplay && vertices) {
      dispatch({ type: 'autoplayed' });
      startDrive(state.startM);
    }
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [state.autoplay, vertices]);

  const stop = () => {
    const f = stateRef.current.flight;
    if (!f) return;
    stopped.current = f.id;
    viewer.current?.stopCamera();
    dispatch({ type: 'ended', id: f.id });
  };

  // Eye height, speed or the look target edited mid-drive: the running
  // flight was built from the old values, so restart it from where it is.
  // Paused, nothing moves: the change waits for the next play.
  useEffect(() => {
    if (!stateRef.current.flight) return;
    if (!isPlaying(stateRef.current)) {
      dirty.current = true;
      return;
    }
    const t = setTimeout(() => {
      if (stateRef.current.flight && isPlaying(stateRef.current)) restartHere();
    }, RESTART_DEBOUNCE_MS);
    return () => clearTimeout(t);
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [prefs.eyeHeightM, prefs.speedMps, targetId]);
  // Every new flight starts clean.
  useEffect(() => {
    dirty.current = false;
  }, [flight?.id]);

  const close = () => {
    stop();
    dispatch({ type: 'disarm' });
  };

  const toggleReverse = () => {
    const reverse = !prefs.reverse;
    dispatch({ type: 'prefs', prefs: { reverse } });
    // Mid-drive: run the flown path the other way.
    if (flight) playback({ playing, reverse: reverse !== flyingReverse });
  };

  const seek = (m: number) => {
    const positionMilli = seekPositionMilli(state, m);
    if (positionMilli == null) dispatch({ type: 'seek', m });
    else playback({ playing, positionMilli });
  };

  const pick = () => {
    // A twin already selected in the scene is the pick.
    if (!state.picking && selectedTwinId && selectedTwinId !== targetId)
      return dispatch({ type: 'target', twinId: selectedTwinId });
    dispatch({ type: 'picking', on: !state.picking });
  };

  const u = units ?? 'metric';
  // Before a start is placed the row follows the cursor along the hovered line.
  const shown = line ?? state.hover;
  const totalM = shown?.totalM ?? 0;
  const station = line ? stationM(state) : state.hover ? state.hoverM : 0;
  const arrived = !!line && !flight && state.endedM != null;
  const frac = totalM > 0 ? station / totalM : 0;
  const here = line && vertices ? pointAtFraction(vertices, frac) : null;
  const elevM =
    flight && progress ? progress.elevM : here?.elev != null ? here.elev + prefs.eyeHeightM : null;
  const target = targetId ? locate(targetId) : null;
  const toTargetM =
    here && target && elevM != null ? straightDistanceM({ ...here, elev: elevM }, target) : null;
  // `vertices` is null while any vertex lacks an elevation, and follows the
  // rows, unlike the flag cached in the lock.
  const canDrive = !!line && !!vertices;
  const noElev = line ? !vertices : !!state.hover && !state.hover.elevationOk;

  return (
    <Box sx={PANEL_SX}>
      {/* Native titles throughout: a MUI Tooltip over this panel flickers,
          since the panel re-renders on every progress tick. */}
      <IconButton
        aria-label="Close Sightline"
        title="Close Sightline"
        size="small"
        onClick={close}
        sx={{ position: 'absolute', top: 2, right: 2 }}
      >
        <ActionIcon.remove fontSize="small" />
      </IconButton>
      <Box sx={{ display: 'flex', alignItems: 'center', gap: 1.5, pr: 4 }}>
        <ActionIcon.sightline fontSize="small" color="primary" />
        <Slider
          size="small"
          aria-label="Position along the line"
          min={0}
          max={totalM || 1}
          step={0.1}
          value={drag ?? station}
          disabled={!canDrive}
          onChange={(_, v) => {
            setDrag(v as number);
            seek(v as number);
          }}
          onChangeCommitted={() => setDrag(null)}
          sx={{ flex: shown ? 1 : '0 0 120px', minWidth: 120 }}
        />
        {shown ? (
          <Typography
            variant="body2"
            sx={{
              display: 'flex',
              columnGap: 2,
              fontVariantNumeric: 'tabular-nums',
              flexShrink: 0,
            }}
          >
            {line && !flight ? (
              // Before a drive the station is typed as well as scrubbed.
              <TextField
                key={`station-${u}-${Math.round(station * 1000)}`}
                size="small"
                type="number"
                variant="standard"
                aria-label="Start station along the line"
                title="Where the drive starts, measured along the line"
                defaultValue={+toDisplayLength(station, u).toFixed(1)}
                onBlur={(e) => {
                  const v = Number(e.target.value);
                  if (Number.isFinite(v)) seek(fromDisplayLength(v, u));
                }}
                onKeyDown={(e) => {
                  if (e.key === 'Enter') (e.target as HTMLInputElement).blur();
                }}
                InputProps={{
                  endAdornment: (
                    <InputAdornment position="end">
                      {lengthUnit(u)} of {fmtLength(totalM, u)}
                    </InputAdornment>
                  ),
                }}
                sx={{ width: 170 }}
              />
            ) : (
              <span>
                {fmtLength(station, u)} of {fmtLength(totalM, u)}
              </span>
            )}
            {noElev ? (
              <Box component="span" sx={{ color: 'warning.main' }}>
                No elevation on this line
              </Box>
            ) : (
              elevM != null && <span>Elev {fmtElevation(elevM, u)}</span>
            )}
            {toTargetM != null && <span>To target {fmtLength(toTargetM, u)}</span>}
          </Typography>
        ) : (
          <Typography variant="caption" color="text.secondary" sx={{ whiteSpace: 'nowrap' }}>
            {HINT}
          </Typography>
        )}
      </Box>
      <Box sx={{ display: 'flex', alignItems: 'center', gap: 1 }}>
        {/* No tooltips on the transport: the panel re-renders on every
            progress tick, and a tooltip over it flickered. */}
        <IconButton
          aria-label={playing ? 'Pause' : arrived ? 'Play again' : 'Play'}
          disabled={!canDrive}
          onClick={playing ? () => playback({ playing: false }) : play}
          sx={{
            width: 36,
            height: 36,
            color: 'primary.contrastText',
            bgcolor: 'primary.main',
            '&:hover': { bgcolor: 'primary.dark' },
            '&.Mui-disabled': { bgcolor: 'action.disabledBackground' },
          }}
        >
          {playing ? (
            <ActionIcon.pause fontSize="small" />
          ) : arrived ? (
            <ActionIcon.replay fontSize="small" />
          ) : (
            <ActionIcon.play fontSize="small" />
          )}
        </IconButton>
        <IconButton aria-label="Stop" size="small" disabled={!flight} onClick={stop}>
          <ActionIcon.stop fontSize="small" />
        </IconButton>
        <ToggleButton
          value="reverse"
          size="small"
          selected={prefs.reverse}
          aria-pressed={prefs.reverse}
          aria-label="Reverse"
          title={
            prefs.reverse
              ? 'Driving toward the line’s first vertex. Click to drive the other way'
              : 'Driving toward the line’s last vertex. Click to reverse'
          }
          onChange={toggleReverse}
          sx={{ py: 0.25, px: 0.75 }}
        >
          {/* Mirrored with the travel arrow in the scene. */}
          <ActionIcon.reverse
            fontSize="small"
            sx={{ transform: prefs.reverse ? 'scaleX(-1)' : 'none' }}
          />
        </ToggleButton>
        <TextField
          key={`eye-${u}`}
          size="small"
          type="number"
          label="Eye height"
          title={`Camera height above the line. ${fmtElevation(1.6, u)} pedestrian, ${fmtElevation(6.7, u)} haul truck cab`}
          defaultValue={+toDisplayLength(prefs.eyeHeightM, u).toFixed(1)}
          onChange={(e) => {
            const v = Number(e.target.value);
            if (v > 0) dispatch({ type: 'prefs', prefs: { eyeHeightM: fromDisplayLength(v, u) } });
          }}
          InputProps={{
            endAdornment: <InputAdornment position="end">{lengthUnit(u)}</InputAdornment>,
          }}
          sx={{ width: 104 }}
        />
        <TextField
          key={`speed-${u}`}
          size="small"
          type="number"
          label="Speed"
          defaultValue={Math.round(toDisplaySpeed(prefs.speedMps, u))}
          onChange={(e) => {
            const v = Number(e.target.value);
            if (v > 0) dispatch({ type: 'prefs', prefs: { speedMps: fromDisplaySpeed(v, u) } });
          }}
          InputProps={{
            endAdornment: <InputAdornment position="end">{speedUnit(u)}</InputAdornment>,
          }}
          sx={{ width: 112 }}
        />
        <Autocomplete
          size="small"
          options={twinIds as string[]}
          value={targetId}
          getOptionLabel={nameOf}
          onChange={(_, twinId) => dispatch({ type: 'target', twinId })}
          renderInput={(params) => (
            <TextField {...params} label="Look at" placeholder="Along the road" />
          )}
          sx={{ flex: 1, minWidth: 140 }}
        />
        {/* The twin glyph, as the portal's "Assign selected twin" button. */}
        <ToggleButton
          value="pick"
          size="small"
          selected={state.picking}
          aria-pressed={state.picking}
          aria-label="Assign selected twin"
          title={
            selectedTwinId && selectedTwinId !== targetId
              ? `Assign selected twin: ${nameOf(selectedTwinId)}`
              : 'Assign the look-at twin: select one in the scene'
          }
          onChange={pick}
          sx={{ py: 0.25, px: 0.75 }}
        >
          <ContentIcon.twin fontSize="small" />
        </ToggleButton>
      </Box>
    </Box>
  );
}
