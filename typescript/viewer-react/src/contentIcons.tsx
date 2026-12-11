/**
 * The app's icon vocabulary as MUI icons: `ContentIcon.<kind>`, `ViewIcon.<view>`,
 * `ActionIcon.<action>` and `StatusIcon.<status>`, one icon per concept everywhere.
 * The glyphs, the reserved meanings and the action rules live in the SDK table,
 * packages/turbotwin-sdk/src/icons/vocabulary.ts: change an icon there.
 */
import { createSvgIcon } from '@mui/material/utils';
import { Icons, type IconConcept, type IconGroup, type IconSpec } from '@turbotwin/sdk/icons';

type MuiIcon = ReturnType<typeof createSvgIcon>;

/** One MUI icon per concept of `group`, keyed like the SDK table. */
function muiIcons<G extends IconGroup>(group: G): { readonly [C in IconConcept<G>]: MuiIcon } {
  return Object.fromEntries(
    Object.values<IconSpec>(Icons[group]).map((spec) => [
      spec.name,
      createSvgIcon(<path d={spec.path} />, spec.material ?? spec.name),
    ]),
  ) as { readonly [C in IconConcept<G>]: MuiIcon };
}

/** One icon per kind of twin content. */
export const ContentIcon = muiIcons('content');
/** One icon per view: a page, sidebar entry, dashboard widget or viewer rail. */
export const ViewIcon = muiIcons('view');
/** One icon per common action button. */
export const ActionIcon = muiIcons('action');
/** One filled icon per status. */
export const StatusIcon = muiIcons('status');
