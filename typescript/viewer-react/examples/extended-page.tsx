/**
 * A third-party app embedding the TurboTwin viewer page and extending it.
 *
 * Everything an embedder needs is here: the host bundle, its own theme, its own
 * tool rail below the built-in one, an extra side panel, an extra context-menu
 * entry, a built-in panel hidden, and a floating overlay. Nothing is forked —
 * the rail, the panels and the viewer bridge are the same code the TurboTwin
 * webclient runs.
 *
 * This file is typechecked (`npm run typecheck`), not built or run. The two
 * things it stubs are the two things only YOUR app can supply: a live core
 * connection and a token.
 */
import { useMemo, useState } from 'react';
import { createTheme, ThemeProvider, CssBaseline, Box, Paper, Typography } from '@mui/material';
import NoteAddIcon from '@mui/icons-material/NoteAdd';
import OpenInNewIcon from '@mui/icons-material/OpenInNew';
import {
  ToolRailButton,
  ViewerHostProvider,
  ViewerPage,
  type ViewerContextMenuItem,
  type ViewerHostValue,
} from '@turbotwin/viewer-react';
import type { DbConnection as CoreDbConnection } from '@turbotwin/sdk/src/generated/core';

export interface ExtendedViewerProps {
  /** Your app's live core-module connection and viewer token. */
  coreConn: CoreDbConnection | null;
  token: string;
  orgId: string;
  projectId: string;
  /** Your app's own "open this twin in my UI" route. */
  onOpenTwin: (twinId: string) => void;
}

/** Your platform's palette. The panels are MUI, so this is the whole theming
 *  story — no CSS overrides, no forked components. */
const theme = createTheme({
  palette: {
    mode: 'dark',
    primary: { main: '#3ba55d' },
    background: { default: '#10161c', paper: '#18212a' },
  },
  shape: { borderRadius: 10 },
});

export function ExtendedViewer({
  coreConn,
  token,
  orgId,
  projectId,
  onOpenTwin,
}: ExtendedViewerProps) {
  const [notesOpen, setNotesOpen] = useState(false);

  // The one object the viewer UI reads everything from. Only `coreConn` is
  // required — leave the rest off and the panels that need them render empty
  // (no asset catalogue here, so the Add-layer dialog offers only the built-in
  // background layers).
  const host: ViewerHostValue = useMemo(
    () => ({
      coreConn,
      canEdit: true,
      nameOf: (twinId) => twinId.replace(/[-_]/g, ' '),
    }),
    [coreConn],
  );

  const contextMenuItems: ViewerContextMenuItem[] = useMemo(
    () => [
      {
        id: 'open-in-app',
        label: 'Open in my app',
        icon: <OpenInNewIcon fontSize="small" />,
        onSelect: onOpenTwin,
      },
    ],
    [onOpenTwin],
  );

  return (
    <ThemeProvider theme={theme}>
      <CssBaseline />
      <Box sx={{ width: '100vw', height: '100vh' }}>
        <ViewerHostProvider value={host}>
          <ViewerPage
            token={token}
            orgId={orgId}
            projectId={projectId}
            // OUR rail: a second column below the built-in one, same look,
            // separated by a divider. `ToolRailButton` is the exact component
            // the built-in tools use — no styling to copy, and the theme above
            // restyles both rails together.
            hostRailLabel="Acme"
            hostRail={
              <>
                <ToolRailButton
                  title="Notes"
                  icon={<NoteAddIcon fontSize="small" />}
                  disabled={!coreConn}
                  active={notesOpen}
                  onClick={() => setNotesOpen((on) => !on)}
                />
              </>
            }
            // Our own flyout, in the same column as the built-in panels. Mount
            // it always and gate on your own state, like the built-ins do, so
            // any subscription it holds survives a close/reopen.
            sidePanels={
              notesOpen ? (
                <Paper elevation={3} sx={{ p: 2, width: 260 }}>
                  <Typography variant="subtitle2">Notes</Typography>
                  <Typography variant="body2" color="text.secondary">
                    Your panel goes here.
                  </Typography>
                </Paper>
              ) : null
            }
            contextMenuItems={contextMenuItems}
            // No development schedule in our data, so drop that rail button.
            hidePanels={['timeline']}
            // Absolutely positioned over the canvas; the viewport box is the
            // positioning context.
            overlays={
              <Typography
                variant="caption"
                sx={{ position: 'absolute', bottom: 8, left: 12, zIndex: 5, opacity: 0.6 }}
              >
                {projectId}
              </Typography>
            }
            onTwinSelected={(twinId) => console.log('selected', twinId)}
            // Measuring is built in: the top-right Measure button and the readout
            // strip. Listen in for your own use (metres; `formatLength` from
            // this package formats them).
            onMeasureChanged={(m) => m.state === 'finished' && console.log('measured', m.totalM)}
          />
        </ViewerHostProvider>
      </Box>
    </ThemeProvider>
  );
}
