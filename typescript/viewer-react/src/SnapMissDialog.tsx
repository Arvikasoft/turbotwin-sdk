import { useState } from 'react';
import {
  Button,
  Dialog,
  DialogActions,
  DialogContent,
  DialogContentText,
  DialogTitle,
} from '@mui/material';
import { resolveSnapMisses, type GeoKind, type GeoValue, type SnapMissMode } from './geoShape';

interface Ask {
  missed: number;
  total: number;
  fill: boolean;
  keep: boolean;
  resolve: (mode: SnapMissMode | null) => void;
}

interface Confirm {
  title: string;
  body: string;
  resolve: (ok: boolean) => void;
}

/** The heights "Snap to ground" writes, from the `elevs` sampled for the
 *  shape `groundSamplePoints` lists (null where a point found no ground).
 *  With misses, `heights` asks in a dialog what to do with them
 *  (`SnapMissMode`, choices it cannot apply greyed out). It resolves with the
 *  heights, an error message to show when no point found ground, or null on
 *  Cancel. A batch (Turbot's snap request) uses `confirm` first, then `ask`
 *  once with the batch's summed counts. Render `dialog` once in the host. */
export function useSnapMissDialog() {
  const [open, setOpen] = useState<Ask | null>(null);
  const ask = (missed: number, total: number, fill: boolean, keep: boolean) =>
    new Promise<SnapMissMode | null>((resolve) => setOpen({ missed, total, fill, keep, resolve }));
  const [confirming, setConfirming] = useState<Confirm | null>(null);
  const confirm = (title: string, body: string) =>
    new Promise<boolean>((resolve) => setConfirming({ title, body, resolve }));
  const confirmed = (ok: boolean) => {
    confirming?.resolve(ok);
    setConfirming(null);
  };
  const done = (mode: SnapMissMode | null) => {
    open?.resolve(mode);
    setOpen(null);
  };
  const heights = async (
    stored: GeoValue | null | undefined,
    kind: GeoKind,
    part: number | null,
    elevs: readonly (number | null)[],
  ): Promise<(number | null)[] | string | null> => {
    const missed = elevs.filter((e) => e == null).length;
    if (missed === 0) return elevs as number[];
    if (missed === elevs.length) return `None of the ${missed} points have ground under them`;
    const fill = resolveSnapMisses(stored, kind, part, elevs, 'fill');
    const keep = resolveSnapMisses(stored, kind, part, elevs, 'keep');
    const mode = await ask(missed, elevs.length, !!fill, !!keep);
    return mode === 'fill' ? fill : mode === 'keep' ? keep : null;
  };
  const dialog = (
    <>
      <Dialog open={!!confirming} onClose={() => confirmed(false)} maxWidth="xs" fullWidth>
        <DialogTitle>{confirming?.title}</DialogTitle>
        <DialogContent>
          <DialogContentText>{confirming?.body}</DialogContentText>
        </DialogContent>
        <DialogActions>
          <Button onClick={() => confirmed(false)}>Cancel</Button>
          <Button variant="contained" onClick={() => confirmed(true)}>
            Snap to ground
          </Button>
        </DialogActions>
      </Dialog>
      <Dialog open={!!open} onClose={() => done(null)} maxWidth="xs" fullWidth>
        <DialogTitle>
          {open?.missed} of {open?.total} points have no ground under them
        </DialogTitle>
        <DialogContent>
          <DialogContentText>
            The other points snap either way. <b>Fill from neighbours</b> gives each missed point a
            height blended from the nearest snapped points along the line. <b>Leave as they are</b>{' '}
            keeps the missed points at their height, or on the ground when they have none.
            {open && !open.fill && ' A line or ring here has no snapped point to fill from.'}
          </DialogContentText>
        </DialogContent>
        <DialogActions>
          <Button onClick={() => done(null)}>Cancel</Button>
          <Button disabled={!open?.keep} onClick={() => done('keep')}>
            Leave as they are
          </Button>
          <Button variant="contained" disabled={!open?.fill} onClick={() => done('fill')}>
            Fill from neighbours
          </Button>
        </DialogActions>
      </Dialog>
    </>
  );
  return { heights, ask, confirm, dialog };
}
