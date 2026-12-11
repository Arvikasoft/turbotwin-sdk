/**
 * The twin and model right-click menus, shared by every surface that shows them
 * (the 3D viewer, and a host's own lists, graph or map). One definition of the
 * labels, icons and order; each surface only says WHICH actions it offers by
 * passing them in `actions`. An absent action is not shown.
 */
import React from 'react';
import {
  Box,
  Divider,
  IconButton,
  ListItemIcon,
  ListItemText,
  Menu,
  MenuItem,
  Tooltip,
  Typography,
} from '@mui/material';
import CreateRelationshipIcon from '@mui/icons-material/AddLink';
import DuplicateIcon from '@mui/icons-material/ContentCopy';
import FollowIcon from '@mui/icons-material/GpsFixed';
import DrawPathIcon from '@mui/icons-material/Polyline';
import EditTwinIcon from '@mui/icons-material/OpenWith';
import SnapToGroundIcon from '@mui/icons-material/VerticalAlignBottom';
import ChevronRightIcon from '@mui/icons-material/ChevronRight';
import { ActionIcon, ContentIcon, StatusIcon } from './contentIcons';
import {
  geoShapeLine,
  geoShapeMenuRows,
  type GeoProperty,
  type GeoShapeMenuActions,
} from './geoShape';

export interface MenuAction {
  /** What the entry does. An entry with `items` opens them instead. */
  run?: () => void;
  /** Overrides the default label (e.g. "Follow" / "Stop orbiting"). */
  label?: string;
  /** Small second line under the label. */
  hint?: string;
  disabled?: boolean;
  /** Hover text saying what the entry does; overrides the default. Set it
   *  when `label` flips the meaning (e.g. "Hide relationships"). */
  description?: string;
  /** Tooltip on a disabled entry, saying why. */
  reason?: string;
  /** Short figure on the right of the label (e.g. "3|1"); `title` explains it in the hover text. */
  count?: { text: string; title: string };
  /** A submenu: the entry opens these beside itself instead of running. */
  items?: MenuSubItem[];
  /** The submenu's header line. */
  caption?: string;
}

/** One submenu row: a name, a second line, and the row's verb on the right. */
export interface MenuSubItem {
  key: string;
  label: string;
  meta?: string;
  verb?: string;
  /** Not called on a row with `items`. */
  run: () => void;
  disabled?: boolean;
  /** A nested submenu: the row shows a chevron and opens these beside itself
   *  (hover or click) instead of running. */
  items?: MenuSubItem[];
  /** The nested submenu's header line. */
  caption?: string;
  /** A trailing delete button on the row ("Remove part 2", "Delete value"):
   *  `label` is its tooltip and accessible name. It closes the menu, then runs. */
  remove?: { label: string; run: () => void };
  /** The pointer entered (`true`) or left (`false`) the row; `false` too
   *  when its level closes with the pointer on it. A Geospatial row lights
   *  what it stands for in the scenes. */
  hover?: (on: boolean) => void;
}

export interface TwinMenuActions {
  properties?: MenuAction;
  focus?: MenuAction;
  follow?: MenuAction;
  relationships?: MenuAction;
  moveRotate?: MenuAction;
  snapToGround?: MenuAction;
  draw?: MenuAction;
  duplicate?: MenuAction;
  createRelationship?: MenuAction;
  deleteTwin?: MenuAction;
}

export interface ModelMenuActions {
  properties?: MenuAction;
  showTwins?: MenuAction;
  createTwin?: MenuAction;
  createSubmodel?: MenuAction;
  deleteModel?: MenuAction;
}

/** `description` is the entry's hover text. */
type ItemDef = { label: string; description: string; icon: React.ReactElement; danger?: boolean };

const TWIN_ITEMS: Record<keyof TwinMenuActions, ItemDef> = {
  properties: {
    label: 'Details',
    description: "Open this twin's details panel",
    icon: <ActionIcon.details fontSize="small" />,
  },
  focus: {
    label: 'Focus camera',
    description: 'Move the camera to frame this twin',
    icon: <ActionIcon.focus fontSize="small" />,
  },
  follow: {
    label: 'Orbit',
    description: 'Keep the camera on this twin: orbit a static twin, follow a moving one',
    icon: <FollowIcon fontSize="small" />,
  },
  relationships: {
    label: 'Show relationships',
    description: 'Draw lines to the twins this one is related to, in every view',
    icon: <ContentIcon.relationship fontSize="small" />,
  },
  moveRotate: {
    label: 'Move & rotate',
    description: 'Drag this twin to a new position and heading',
    icon: <EditTwinIcon fontSize="small" />,
  },
  snapToGround: {
    label: 'Snap to ground',
    description: 'Drop this twin onto the ground below it',
    icon: <SnapToGroundIcon fontSize="small" />,
  },
  draw: {
    label: 'Geospatial',
    description: "Draw or edit this twin's geospatial properties (points, paths, areas)",
    icon: <DrawPathIcon fontSize="small" />,
  },
  duplicate: {
    label: 'Duplicate',
    description: 'Create a copy of this twin',
    icon: <DuplicateIcon fontSize="small" />,
  },
  createRelationship: {
    label: 'Create relationship',
    description: 'Link this twin to another twin',
    icon: <CreateRelationshipIcon fontSize="small" />,
  },
  deleteTwin: {
    label: 'Delete twin',
    description: 'Remove this twin permanently',
    icon: <ActionIcon.delete fontSize="small" color="error" />,
    danger: true,
  },
};

/** Order, in sections; a divider separates non-empty sections. */
const TWIN_SECTIONS: (keyof TwinMenuActions)[][] = [
  ['properties', 'focus', 'follow', 'relationships'],
  ['moveRotate', 'snapToGround', 'draw'],
  ['duplicate', 'createRelationship'],
  ['deleteTwin'],
];

const MODEL_ITEMS: Record<keyof ModelMenuActions, ItemDef> = {
  properties: {
    label: 'Details',
    description: "Open this model's details panel",
    icon: <ActionIcon.details fontSize="small" />,
  },
  createTwin: {
    label: 'Create twin from model',
    description: 'Create a new twin of this model',
    icon: <ActionIcon.create fontSize="small" />,
  },
  showTwins: {
    label: 'Show twins',
    description: 'List the twins of this model',
    icon: <ContentIcon.twin fontSize="small" />,
  },
  createSubmodel: {
    label: 'Create submodel',
    description: 'Create a model that extends this one',
    icon: <ContentIcon.model fontSize="small" />,
  },
  deleteModel: {
    label: 'Delete model',
    description: 'Remove this model permanently',
    icon: <ActionIcon.delete fontSize="small" color="error" />,
    danger: true,
  },
};

const MODEL_SECTIONS: (keyof ModelMenuActions)[][] = [
  ['properties', 'showTwins'],
  ['createTwin', 'createSubmodel'],
  ['deleteModel'],
];

/** Caption ("Twin" / "Model") + display name, id on hover. */
export function MenuHeader({ kind, id, name }: { kind: string; id: string; name: string }) {
  return (
    <Box sx={{ px: 1.5, py: 0.75, borderBottom: '1px solid', borderColor: 'divider' }}>
      <Typography variant="caption" color="text.secondary" noWrap display="block">
        {kind}
      </Typography>
      <Typography variant="body2" fontWeight={600} noWrap title={id}>
        {name}
      </Typography>
    </Box>
  );
}

function menuItems<K extends string>(
  defs: Record<K, ItemDef>,
  sections: K[][],
  actions: Partial<Record<K, MenuAction>>,
  onClose: () => void,
  onOpenItems?: (anchor: HTMLElement, action: MenuAction) => void,
): React.ReactNode[] {
  const out: React.ReactNode[] = [];
  for (const section of sections) {
    const present = section.filter((k) => actions[k]);
    if (present.length === 0) continue;
    if (out.length > 0) out.push(<Divider key={`div-${section[0]}`} />);
    for (const k of present) {
      const a = actions[k]!;
      const def = defs[k];
      const item = (
        <MenuItem
          key={k}
          disabled={a.disabled}
          onClick={(e) => {
            if (a.items) return onOpenItems?.(e.currentTarget, a);
            onClose();
            a.run?.();
          }}
          sx={def.danger ? { color: 'error.main' } : undefined}
        >
          <ListItemIcon>{def.icon}</ListItemIcon>
          <ListItemText secondary={a.hint}>{a.label ?? def.label}</ListItemText>
          {a.count && (
            <Typography variant="caption" color="text.secondary" sx={{ ml: 1 }}>
              {a.count.text}
            </Typography>
          )}
          {a.items && <ChevronRightIcon fontSize="small" sx={{ ml: 1, opacity: 0.6 }} />}
        </MenuItem>
      );
      // A disabled MenuItem swallows pointer events, so its tooltip (the
      // reason) needs a wrapper (MUI docs). An enabled one takes the Tooltip
      // directly: no extra DOM node, so arrow-key focus still reaches it.
      if (a.disabled) {
        out.push(
          a.reason ? (
            <Tooltip key={k} title={a.reason} placement="right">
              <span>{item}</span>
            </Tooltip>
          ) : (
            item
          ),
        );
      } else {
        const description = a.description ?? def.description;
        out.push(
          <Tooltip
            key={k}
            title={
              a.count ? (
                <>
                  {description}
                  <br />
                  {a.count.title}
                </>
              ) : (
                description
              )
            }
            placement="right"
            enterDelay={500}
          >
            {item}
          </Tooltip>,
        );
      }
    }
  }
  return out;
}

/** The twin action entries, for a menu the caller owns (the viewer's cluster
 *  submenus, the graph's multi-type menu). Each entry calls `onClose` first,
 *  then its action; an entry with `items` calls `onOpenItems` with itself as
 *  the anchor instead (render them with `MenuSubmenu`). An array, so every
 *  entry stays a direct Menu child (arrow-key focus). */
export const twinMenuItems = (
  actions: TwinMenuActions,
  onClose: () => void,
  onOpenItems?: (anchor: HTMLElement, action: MenuAction) => void,
) => menuItems(TWIN_ITEMS, TWIN_SECTIONS, actions, onClose, onOpenItems);

/** An entry's `items`, opened beside it. A row closes the whole menu
 *  (`onClose`), then runs; so does a row's trailing delete button (`remove`).
 *  A row with its own `items` opens them as another `MenuSubmenu` beside it
 *  (hover or click), on the left when the right has no room; hovering another
 *  row (after a moment, cancelled by entering the level), click-away or
 *  Escape closes just that level. A row's `hover` hears the pointer enter
 *  and leave it, and leave when its level closes. Long names get an
 *  ellipsis; the second line wraps. */
export function MenuSubmenu({
  anchor,
  action,
  onDismiss,
  onClose,
  nested = false,
  onEnter,
}: {
  anchor: HTMLElement;
  action: MenuAction;
  /** Closes the submenu only (click-away, Escape). */
  onDismiss: () => void;
  /** Closes everything, before a row runs. */
  onClose: () => void;
  /** Set on the levels a `MenuSubmenu` opens itself: no backdrop, pointer
   *  events outside the paper reach the level below (hovering its rows). */
  nested?: boolean;
  /** The pointer entered this level's paper (a nested level tells its parent). */
  onEnter?: () => void;
}) {
  type Open = { anchor: HTMLElement; item: MenuSubItem } | null;
  const [open, setOpen] = React.useState<Open>(null);
  // With a level open, hovering another row changes it only after a moment,
  // and entering that level cancels the change: a diagonal move from a row to
  // its level across a sibling row keeps it open.
  const hoverTimer = React.useRef<ReturnType<typeof setTimeout>>(undefined);
  const cancelHover = () => clearTimeout(hoverTimer.current);
  // The row under the pointer, told when the pointer leaves it or this level
  // closes (a row's click closes everything first).
  const hovered = React.useRef<MenuSubItem | null>(null);
  const hoverRow = (it: MenuSubItem | null) => {
    if (hovered.current === it) return;
    hovered.current?.hover?.(false);
    hovered.current = it;
    it?.hover?.(true);
  };
  React.useEffect(
    () => () => {
      cancelHover();
      hovered.current?.hover?.(false);
    },
    [],
  );
  const hover = (next: Open) => {
    cancelHover();
    if (!open) setOpen(next);
    else if (next?.item !== open.item) hoverTimer.current = setTimeout(() => setOpen(next), 250);
  };
  // A nested level without room on the right opens on the left, so it never
  // covers the row that opened it.
  const left = nested && anchor.getBoundingClientRect().right + 316 > window.innerWidth;
  return (
    <>
      <Menu
        anchorEl={anchor}
        open
        // With a nested level open a click-away reaches this level (the nested
        // one has no backdrop) and closes just the nested one.
        onClose={() => {
          cancelHover();
          if (open) setOpen(null);
          else onDismiss();
        }}
        anchorOrigin={{ vertical: 'top', horizontal: left ? 'left' : 'right' }}
        transformOrigin={{ vertical: 'top', horizontal: left ? 'right' : 'left' }}
        hideBackdrop={nested}
        sx={nested ? { pointerEvents: 'none' } : undefined}
        slotProps={{
          paper: { sx: { width: 300, pointerEvents: 'auto' }, onMouseEnter: onEnter },
        }}
        MenuListProps={{ dense: true }}
      >
        {action.caption && (
          <Box sx={{ px: 1.5, py: 0.75, borderBottom: '1px solid', borderColor: 'divider' }}>
            <Typography variant="caption" color="text.secondary" noWrap display="block">
              {action.caption}
            </Typography>
          </Box>
        )}
        {(action.items ?? []).map((it) => (
          <MenuItem
            key={it.key}
            disabled={it.disabled}
            selected={open?.item === it}
            // Hovering a row opens its items, or closes the open level for a row
            // without.
            onMouseEnter={(e) => {
              hoverRow(it);
              hover(it.items ? { anchor: e.currentTarget, item: it } : null);
            }}
            onMouseLeave={() => hoverRow(null)}
            onClick={(e) => {
              cancelHover();
              if (it.items) return setOpen({ anchor: e.currentTarget, item: it });
              onClose();
              it.run();
            }}
            sx={{ gap: 1 }}
          >
            <ListItemText
              primary={it.label}
              secondary={it.meta}
              primaryTypographyProps={{ noWrap: true, fontWeight: 500, title: it.label }}
              // The second line wraps: a disabled row's reason ("JSON only, edit
              // in the details panel") is wider than the menu, and a disabled
              // MenuItem takes no hover, so a title tooltip would never show.
              secondaryTypographyProps={{ sx: { whiteSpace: 'normal' } }}
              sx={{ minWidth: 0 }}
            />
            {it.verb && (
              <Typography
                variant="caption"
                sx={{
                  flex: 'none',
                  px: 1,
                  py: 0.25,
                  border: '1px solid',
                  borderColor: it.disabled ? 'divider' : 'primary.main',
                  color: it.disabled ? 'text.disabled' : 'primary.main',
                  borderRadius: 999,
                  fontWeight: 500,
                }}
              >
                {it.verb}
              </Typography>
            )}
            {it.remove && (
              <Tooltip title={it.remove.label} placement="right">
                <IconButton
                  size="small"
                  aria-label={it.remove.label}
                  sx={{ flex: 'none', ml: -0.5 }}
                  onClick={(e) => {
                    // Not the row's own click, which runs its verb.
                    e.stopPropagation();
                    onClose();
                    it.remove!.run();
                  }}
                >
                  <ActionIcon.delete fontSize="small" />
                </IconButton>
              </Tooltip>
            )}
            {it.items && <ChevronRightIcon fontSize="small" sx={{ flex: 'none', opacity: 0.6 }} />}
          </MenuItem>
        ))}
      </Menu>
      {open && (
        <MenuSubmenu
          // Another row's level is a new one (its own nested state, focus).
          key={open.item.key}
          anchor={open.anchor}
          action={open.item}
          onDismiss={() => setOpen(null)}
          onClose={onClose}
          onEnter={cancelHover}
          nested
        />
      )}
    </>
  );
}

/** The model action entries; same contract as `twinMenuItems`. */
export const modelMenuItems = (actions: ModelMenuActions, onClose: () => void) =>
  menuItems(MODEL_ITEMS, MODEL_SECTIONS, actions, onClose);

interface EntityMenuProps {
  /** Null = closed. */
  anchor: { x: number; y: number } | null;
  name: string;
  onClose: () => void;
  /** Extra entries after the built-in ones. */
  children?: React.ReactNode;
}

function EntityMenu({
  anchor,
  onClose,
  header,
  items,
  children,
}: Omit<EntityMenuProps, 'name'> & {
  header: React.ReactNode;
  items: React.ReactNode[];
}) {
  return (
    <Menu
      open={anchor !== null}
      onClose={onClose}
      onContextMenu={(e) => {
        e.preventDefault();
        onClose();
      }}
      anchorReference="anchorPosition"
      anchorPosition={anchor ? { top: anchor.y, left: anchor.x } : undefined}
      MenuListProps={{ dense: true }}
      slotProps={{ paper: { sx: { minWidth: 224, maxWidth: 264 } } }}
    >
      {header}
      {items}
      {children}
    </Menu>
  );
}

export interface TwinContextMenuProps extends EntityMenuProps {
  twinId: string;
  actions: TwinMenuActions;
}

/** The whole twin menu at a pointer position: header + actions. */
export function TwinContextMenu({ twinId, name, actions, ...rest }: TwinContextMenuProps) {
  const [sub, setSub] = React.useState<{ anchor: HTMLElement; action: MenuAction } | null>(null);
  const onClose = () => {
    setSub(null);
    rest.onClose();
  };
  return (
    <>
      <EntityMenu
        {...rest}
        onClose={onClose}
        header={<MenuHeader kind="Twin" id={twinId} name={name} />}
        items={twinMenuItems(actions, onClose, (anchor, action) => setSub({ anchor, action }))}
      />
      {sub && rest.anchor && (
        <MenuSubmenu {...sub} onDismiss={() => setSub(null)} onClose={onClose} />
      )}
    </>
  );
}

export interface ModelContextMenuProps extends EntityMenuProps {
  dtmi: string;
  actions: ModelMenuActions;
}

/** The whole model menu at a pointer position: header + actions. */
export function ModelContextMenu({ dtmi, name, actions, ...rest }: ModelContextMenuProps) {
  return (
    <EntityMenu
      {...rest}
      header={<MenuHeader kind="Model" id={dtmi} name={name} />}
      items={modelMenuItems(actions, rest.onClose)}
    />
  );
}

export interface GeoPropertyMenuProps extends GeoShapeMenuActions {
  /** Null = closed. */
  anchor: { x: number; y: number } | null;
  twinId: string;
  /** The twin's display name. */
  name: string;
  /** The right-clicked shape's property; null shows nothing. */
  property: GeoProperty | null;
  /** The right-clicked part of a Multi* property; null for a single shape. */
  part: number | null;
  onClose: () => void;
}

const GEO_ROW_ICON: Record<string, React.ReactElement> = {
  done: <StatusIcon.success fontSize="small" />,
  shape: <ActionIcon.edit fontSize="small" />,
  add: <ActionIcon.create fontSize="small" />,
  remove: <ActionIcon.remove fontSize="small" />,
  delete: <ActionIcon.delete fontSize="small" />,
  properties: <ActionIcon.details fontSize="small" />,
  drive: <ActionIcon.drive fontSize="small" />,
  snap: <SnapToGroundIcon fontSize="small" />,
};

/** The menu of a right-clicked geospatial shape (3D viewer, map): the twin,
 *  the property line, and that shape's rows (`geoShapeMenuRows`). */
export function GeoPropertyMenu({
  anchor,
  twinId,
  name,
  property,
  part,
  onClose,
  ...actions
}: GeoPropertyMenuProps) {
  const rows = property ? geoShapeMenuRows(property, part, actions) : [];
  // A row with `items` ("Drive") opens them beside itself.
  const [sub, setSub] = React.useState<{ anchor: HTMLElement; item: MenuSubItem } | null>(null);
  return (
    <EntityMenu
      anchor={property ? anchor : null}
      onClose={onClose}
      header={
        <>
          <MenuHeader kind="Twin" id={twinId} name={name} />
          {property && (
            <Typography
              variant="caption"
              color="text.secondary"
              noWrap
              display="block"
              title={geoShapeLine(property, part)}
              sx={{ px: 1.5, py: 0.5 }}
            >
              {geoShapeLine(property, part)}
            </Typography>
          )}
        </>
      }
      items={rows.map((r) => (
        <MenuItem
          key={r.key}
          disabled={r.disabled}
          onClick={(e) => {
            if (r.items) return setSub({ anchor: e.currentTarget, item: r });
            onClose();
            r.run();
          }}
        >
          <ListItemIcon>
            {r.verb === 'Pick' ? <ContentIcon.location fontSize="small" /> : GEO_ROW_ICON[r.key]}
          </ListItemIcon>
          <ListItemText secondary={r.meta}>{r.label}</ListItemText>
          {r.items && <ChevronRightIcon fontSize="small" sx={{ ml: 1, opacity: 0.6 }} />}
        </MenuItem>
      ))}
    >
      {sub && (
        <MenuSubmenu
          anchor={sub.anchor}
          action={sub.item}
          onDismiss={() => setSub(null)}
          onClose={() => {
            setSub(null);
            onClose();
          }}
        />
      )}
    </EntityMenu>
  );
}
