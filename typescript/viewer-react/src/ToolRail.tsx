/**
 * The left tool rail's two primitives.
 *
 * Exported so an embedding app can build rail buttons that look exactly like
 * the built-in ones without copying styling: `ViewerPage`'s own rail is built
 * out of these, so there is one implementation and it cannot drift.
 *
 * Styling is MUI defaults on purpose — `size="small"` IconButtons on a `Paper`
 * surface — so the host's `ThemeProvider` restyles both rails at once.
 */
import { useState } from 'react';
import type React from 'react';
import { Collapse, Divider, IconButton, Paper, Tooltip } from '@mui/material';
import type { SxProps, Theme } from '@mui/material';
import { ActionIcon } from './contentIcons';

export interface ToolRailProps {
  children?: React.ReactNode;
  /** Positioning and anything else the surrounding layout owns. */
  sx?: SxProps<Theme>;
  /** A burger button on top folds the tools away; the rail starts folded. */
  collapsible?: boolean;
  /** The burger opened (true) or folded (false) the rail, e.g. to close an open flyout. */
  onToggle?: (open: boolean) => void;
  /** Controlled fold state, for a host that opens the rail from elsewhere
   *  (pair with `onToggle`). Omitted: the rail keeps its own. */
  open?: boolean;
  /** A `data-tt-spotlight` id on the burger while the rail is folded, so an in-app
   *  guide to a tool inside the rail rings what the user has to click first. */
  spotlightId?: string;
}

/** The rail column: an elevated surface one button wide. */
export function ToolRail({
  children,
  sx,
  collapsible = false,
  onToggle,
  open: openProp,
  spotlightId,
}: ToolRailProps) {
  const [openState, setOpen] = useState(false);
  const open = openProp ?? openState;
  return (
    <Paper
      elevation={3}
      sx={{ display: 'flex', flexDirection: 'column', borderRadius: 2, overflow: 'hidden', ...sx }}
    >
      {collapsible ? (
        <>
          <ToolRailButton
            title={open ? 'Hide tools' : 'Show tools'}
            ariaLabel="Tools menu"
            icon={<ActionIcon.menu fontSize="small" />}
            active={open}
            spotlightId={open ? undefined : spotlightId}
            onClick={() => {
              setOpen(!open);
              onToggle?.(!open);
            }}
          />
          <Collapse in={open}>
            <Divider />
            <div style={{ display: 'flex', flexDirection: 'column' }}>{children}</div>
          </Collapse>
        </>
      ) : (
        children
      )}
    </Paper>
  );
}

export interface ToolRailButtonProps {
  /** Tooltip text; also the `aria-label` unless one is given. Plain string, so
   *  a button can never end up unlabelled. */
  title: string;
  /** An icon element, e.g. `<LayersIcon fontSize="small" />`. */
  icon: React.ReactElement;
  onClick?: () => void;
  /** Renders in the theme's primary colour — the rail's "this tool is open". */
  active?: boolean;
  disabled?: boolean;
  /** Shorter `aria-label` than the tooltip, when the tooltip explains itself. */
  ariaLabel?: string;
  /** A `data-tt-spotlight` id, so an in-app guide can ring this button. */
  spotlightId?: string;
}

/** One rail tool: icon, tooltip to the right, active/disabled states. */
export function ToolRailButton({
  title,
  icon,
  onClick,
  active,
  disabled,
  ariaLabel,
  spotlightId,
}: ToolRailButtonProps) {
  const button = (
    <IconButton
      size="small"
      onClick={onClick}
      disabled={disabled}
      color={active ? 'primary' : 'default'}
      // sx as well: a host theme that styles IconButton's root colour (the
      // webclient's does) beats the color prop, and the open tool must light up.
      sx={active ? { color: 'primary.main' } : undefined}
      aria-pressed={active === undefined ? undefined : active}
      aria-label={ariaLabel ?? title}
      data-tt-spotlight={spotlightId}
    >
      {icon}
    </IconButton>
  );
  // A disabled MUI button fires no pointer events, so its tooltip needs a
  // wrapper element to hang the listeners on.
  return (
    <Tooltip title={title} placement="right">
      {disabled ? <span style={{ display: 'flex' }}>{button}</span> : button}
    </Tooltip>
  );
}
