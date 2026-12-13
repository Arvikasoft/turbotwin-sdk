/**
 * The parts every web Display panel is built from (the 3D viewer's
 * `ViewerVisibilityPanel` and the twin map's flyout): a header with the
 * "Display" title and Reset, and one `DisplaySection` per layer.
 *
 * A section's header row shows the layer's icon, its name, a one-line summary
 * of its state and, where the layer has one, its on/off switch on the right.
 * The chevron folds the section's settings open underneath; they show only
 * while the section is open and the layer is on. The fold state belongs to
 * the host (the flyout unmounts on every close), so a section is controlled.
 */

import { useId, type ReactNode } from 'react';
import { Box, Button, ButtonBase, Stack, Switch, Tooltip, Typography } from '@mui/material';

import { ActionIcon } from '../contentIcons';

/** Which sections are folded open, by section key. Missing = folded. */
export type DisplayOpenSections = Readonly<Record<string, boolean>>;

/** The panel header: "Display" and, when the host passes `onReset`, Reset. */
export function DisplayHeader({ onReset }: { onReset?: () => void }) {
  return (
    <Stack
      direction="row"
      alignItems="center"
      justifyContent="space-between"
      sx={{ minHeight: 44 }}
    >
      <Typography variant="subtitle2" component="h2" fontWeight={700}>
        Display
      </Typography>
      {onReset && (
        <Tooltip title="Put every setting in this panel back to its default">
          <Button size="small" onClick={onReset} sx={{ minHeight: 44, textTransform: 'none' }}>
            Reset
          </Button>
        </Tooltip>
      )}
    </Stack>
  );
}

/**
 * MUI's medium Switch hit area is 38 px. Grow the thumb button to 44 px
 * (decision 18), shifted 3 px up and left so the thumb stays on the track.
 */
const SWITCH_44 = {
  my: '3px',
  '& .MuiSwitch-switchBase': { p: '12px', top: '-3px', left: '-3px' },
} as const;

/** A setting row inside a section: a label with a switch on the right. */
export function DisplaySwitchRow({
  label,
  hint,
  checked,
  onChange,
}: {
  label: string;
  /** Hover description. */
  hint: string;
  checked: boolean;
  onChange: (on: boolean) => void;
}) {
  return (
    <Stack direction="row" alignItems="center" justifyContent="space-between">
      <Typography variant="body2">{label}</Typography>
      <Tooltip title={hint} placement="right">
        <Switch
          checked={checked}
          onChange={(_e, v) => onChange(v)}
          inputProps={{ 'aria-label': `Show ${label.toLowerCase()}` }}
          sx={SWITCH_44}
        />
      </Tooltip>
    </Stack>
  );
}

/** A setting inside a section: a small caption over its control. */
export function DisplayOption({ label, children }: { label: string; children: ReactNode }) {
  return (
    <Stack spacing={0.5}>
      <Typography variant="caption" color="text.secondary" fontWeight={500}>
        {label}
      </Typography>
      {children}
    </Stack>
  );
}

export function DisplaySection({
  icon,
  title,
  summary,
  checked,
  onCheckedChange,
  hint,
  open = false,
  onOpenChange,
  children,
}: {
  icon: ReactNode;
  title: string;
  /** One line of state ("With labels, hidden behind terrain", "Off"). */
  summary?: string;
  /** The layer's on/off switch; leave out for a layer with none. */
  checked?: boolean;
  onCheckedChange?: (on: boolean) => void;
  /** Hover description of the switch. */
  hint?: string;
  open?: boolean;
  onOpenChange?: (open: boolean) => void;
  /** The section's settings. A section without any has no chevron. */
  children?: ReactNode;
}) {
  const bodyId = useId();
  const on = checked ?? true;
  const foldable = children != null;
  const label = (
    <>
      <Box sx={{ display: 'flex', color: 'action.active' }}>{icon}</Box>
      <Box sx={{ minWidth: 0, textAlign: 'left' }}>
        <Typography variant="body2" fontWeight={600}>
          {title}
        </Typography>
        {summary && (
          <Typography variant="caption" color="text.secondary" component="div" noWrap>
            {summary}
          </Typography>
        )}
      </Box>
    </>
  );
  // The body shows only while the layer is on, so the fold state reported to
  // a screen reader (and the chevron) follows what is on screen; `open` keeps
  // the remembered fold for when the layer comes back on.
  const shown = open && on;
  const Chevron = shown ? ActionIcon.collapse : ActionIcon.expand;

  return (
    <Box sx={{ borderTop: 1, borderColor: 'divider' }}>
      <Stack direction="row" alignItems="center" spacing={0.5} sx={{ minHeight: 52 }}>
        {foldable ? (
          <ButtonBase
            aria-expanded={shown}
            aria-controls={bodyId}
            onClick={() => onOpenChange?.(!open)}
            sx={{
              flex: 1,
              minWidth: 0,
              minHeight: 48,
              justifyContent: 'flex-start',
              gap: 1,
              px: 0.5,
              borderRadius: 1,
            }}
          >
            <Chevron fontSize="small" sx={{ color: 'text.secondary' }} />
            {label}
          </ButtonBase>
        ) : (
          // Same indent as a foldable header: the chevron's width.
          <Stack
            direction="row"
            alignItems="center"
            spacing={1}
            sx={{ flex: 1, minWidth: 0, pl: 4 }}
          >
            {label}
          </Stack>
        )}
        {onCheckedChange && (
          <Tooltip title={hint ?? ''} placement="right">
            <Switch
              checked={on}
              onChange={(_e, v) => onCheckedChange(v)}
              inputProps={{ 'aria-label': `Show ${title.toLowerCase()}` }}
              sx={SWITCH_44}
            />
          </Tooltip>
        )}
      </Stack>
      {foldable && (
        // Kept mounted while folded so `aria-controls` names an element.
        <Stack
          id={bodyId}
          spacing={1.25}
          sx={{ pl: 4.5, pr: 1, pb: 1.5, ...(!shown && { display: 'none' }) }}
        >
          {children}
        </Stack>
      )}
    </Box>
  );
}
