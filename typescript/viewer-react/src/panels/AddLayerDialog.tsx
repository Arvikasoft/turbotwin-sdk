/**
 * "Add layer" dialog for the Layers widget.
 *
 * Three sources:
 *  - **Catalog** — the merged platform + org background-layer catalog
 *    (open-data entries are platform-wide; keyed/licensed ones live on the
 *    org). Adding denormalizes the resolved spec into the project row.
 *  - **From asset** (L2) — any visible asset with a `3dtiles` rendition; the
 *    row gets the rendition's packed `.3tz` blob URL.
 *  - **External URL** (L2) — a hand-entered `tileset.json` / `.3tz` URL
 *    (e.g. a national open tileset). Attribution is required (L-D5).
 */

import React, { useEffect, useMemo, useState } from 'react';
import {
  Alert,
  Box,
  Button,
  Chip,
  Dialog,
  DialogActions,
  DialogContent,
  DialogTitle,
  List,
  ListItem,
  ListItemText,
  Tab,
  Tabs,
  TextField,
  Tooltip,
  Typography,
} from '@mui/material';
import PublicIcon from '@mui/icons-material/Public';
import BusinessIcon from '@mui/icons-material/Business';
import { useViewerHost } from '../host';
import type { BackgroundLayerKind } from '@turbotwin/sdk/src/generated/core/types';
import {
  KIND_LABELS,
  catalogRefFor,
  kindValue,
  reducerArgsFromEntry,
  type CatalogEntry,
} from '../layerCatalog';

export interface AddLayerArgs {
  catalogRef: string;
  kind: BackgroundLayerKind;
  name: string;
  sourceUrl: string;
  attribution: string;
  apiKey: string;
  dailyRequestCap: number;
  maxZoom: number;
  enabled: boolean;
  opacity: number;
  layerOrder: number;
}

interface AddLayerDialogProps {
  open: boolean;
  onClose: () => void;
  /** Merged platform + org catalog (already normalized). */
  catalog: CatalogEntry[];
  /** catalog_refs already present as selection rows (shown as added). */
  existingRefs: Set<string>;
  /** Next layer_order for a new row (appended at the end of the list). */
  nextOrder: number;
  onAdd: (args: AddLayerArgs) => Promise<void>;
}

/** A `3dtiles`-rendition asset resolvable to a packed tileset blob URL. */
interface TilesetAsset {
  assetId: bigint;
  name: string;
  scope: string;
  url: string;
}

const AddLayerDialog: React.FC<AddLayerDialogProps> = ({
  open,
  onClose,
  catalog,
  existingRefs,
  nextOrder,
  onAdd,
}) => {
  const [tab, setTab] = useState(0);
  const [busyRef, setBusyRef] = useState<string | null>(null);
  const [error, setError] = useState<string | null>(null);

  // External-URL form state.
  const [urlValue, setUrlValue] = useState('');
  const [urlName, setUrlName] = useState('');
  const [urlAttribution, setUrlAttribution] = useState('');

  // L2: assets with a 3dtiles rendition. The host's asset connection may be
  // lazy; ask it to wake while the dialog is mounted.
  const {
    assetConn,
    assetDataVersion,
    ensureAssetConnection,
    scopeLabel = (s: string) => s,
  } = useViewerHost();
  useEffect(() => {
    ensureAssetConnection?.();
  }, [ensureAssetConnection]);
  const tilesetAssets: TilesetAsset[] = useMemo(() => {
    const db = assetConn?.db;
    if (!db?.my_asset || !db.my_asset_rendition || !db.my_asset_file) return [];
    try {
      const files = Array.from(db.my_asset_file.iter());
      const assetsById = new Map(Array.from(db.my_asset.iter()).map((a) => [a.assetId, a]));
      const out: TilesetAsset[] = [];
      for (const r of Array.from(db.my_asset_rendition.iter())) {
        if (r.format !== '3dtiles' || r.currentVersionId == null) continue;
        const file = files.find((f) => f.versionId === r.currentVersionId && f.isPrimary);
        if (!file?.downloadUrl) continue;
        const asset = assetsById.get(r.assetId);
        if (!asset) continue;
        out.push({
          assetId: r.assetId,
          name: asset.name,
          scope: asset.scope,
          url: file.downloadUrl,
        });
      }
      return out.sort((a, b) => a.name.localeCompare(b.name));
    } catch {
      return [];
    }
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [assetConn, assetDataVersion]);

  const add = async (ref: string, args: AddLayerArgs) => {
    setBusyRef(ref);
    setError(null);
    try {
      await onAdd(args);
    } catch (e) {
      setError(e instanceof Error ? e.message : String(e));
    } finally {
      setBusyRef(null);
    }
  };

  const addCatalogEntry = (entry: CatalogEntry) =>
    add(catalogRefFor(entry), {
      ...reducerArgsFromEntry(entry, { enabled: true, layerOrder: nextOrder }),
    });

  const addTilesetAsset = (asset: TilesetAsset) =>
    add(`asset:${asset.assetId}`, {
      catalogRef: `asset:${asset.assetId}`,
      kind: kindValue('Tiles3D'),
      name: asset.name,
      sourceUrl: asset.url,
      // Org-own data: attribute to the org's asset by name. Editable later
      // via re-add; required non-empty by the reducer (L-D5).
      attribution: asset.name,
      apiKey: '',
      dailyRequestCap: 0,
      maxZoom: 0,
      enabled: true,
      opacity: 1.0,
      layerOrder: nextOrder,
    });

  const addExternalUrl = () =>
    add(`url:${urlValue.trim()}`, {
      catalogRef: `url:${urlValue.trim()}`,
      kind: kindValue('Tiles3D'),
      name: urlName.trim() || urlValue.trim(),
      sourceUrl: urlValue.trim(),
      attribution: urlAttribution.trim(),
      apiKey: '',
      dailyRequestCap: 0,
      maxZoom: 0,
      enabled: true,
      opacity: 1.0,
      layerOrder: nextOrder,
    });

  const urlValid = /^https?:\/\/.+/.test(urlValue.trim()) && urlAttribution.trim().length > 0;

  return (
    <Dialog open={open} onClose={onClose} maxWidth="sm" fullWidth>
      <DialogTitle>Add background layer</DialogTitle>
      <DialogContent sx={{ pt: 0 }}>
        <Tabs value={tab} onChange={(_, v) => setTab(v)} sx={{ mb: 1 }}>
          <Tab label="Catalog" />
          <Tab label="From asset" />
          <Tab label="External URL" />
        </Tabs>
        {error && (
          <Alert severity="error" sx={{ mb: 1 }} onClose={() => setError(null)}>
            {error}
          </Alert>
        )}

        {tab === 0 && (
          <List dense>
            {catalog.length === 0 && (
              <Typography variant="body2" color="text.secondary" sx={{ p: 1 }}>
                The layer catalog is empty.
              </Typography>
            )}
            {catalog.map((entry) => {
              const ref = catalogRefFor(entry);
              const added = existingRefs.has(ref);
              const missingKey = entry.requiresApiKey && !entry.apiKey;
              return (
                <ListItem
                  sx={{ pr: 12 }}
                  key={ref}
                  secondaryAction={
                    <Button
                      size="small"
                      variant="outlined"
                      disabled={added || missingKey || busyRef === ref}
                      onClick={() => addCatalogEntry(entry)}
                    >
                      {added ? 'Added' : 'Add'}
                    </Button>
                  }
                >
                  <ListItemText
                    primary={
                      <Box sx={{ display: 'flex', alignItems: 'center', gap: 1 }}>
                        {entry.source === 'platform' ? (
                          <Tooltip title="Global catalog">
                            <PublicIcon fontSize="inherit" />
                          </Tooltip>
                        ) : (
                          <Tooltip title="Organization catalog">
                            <BusinessIcon fontSize="inherit" />
                          </Tooltip>
                        )}
                        {entry.name}
                        <Chip size="small" label={KIND_LABELS[entry.kind]} />
                        {missingKey && (
                          <Chip size="small" color="warning" label="API key required" />
                        )}
                      </Box>
                    }
                    secondary={`${entry.description}${entry.licenseNote ? ` — ${entry.licenseNote}` : ''}`}
                    secondaryTypographyProps={{ component: 'div' }}
                  />
                </ListItem>
              );
            })}
          </List>
        )}

        {tab === 1 && (
          <List dense>
            {tilesetAssets.length === 0 && (
              <Typography variant="body2" color="text.secondary" sx={{ p: 1 }}>
                No assets with a 3D Tiles rendition. Build one from an asset's Renditions panel
                (Build 3D Tiles).
              </Typography>
            )}
            {tilesetAssets.map((asset) => {
              const ref = `asset:${asset.assetId}`;
              const added = existingRefs.has(ref);
              return (
                <ListItem
                  sx={{ pr: 12 }}
                  key={ref}
                  secondaryAction={
                    <Button
                      size="small"
                      variant="outlined"
                      disabled={added || busyRef === ref}
                      onClick={() => addTilesetAsset(asset)}
                    >
                      {added ? 'Added' : 'Add'}
                    </Button>
                  }
                >
                  <ListItemText
                    primary={
                      <Box sx={{ display: 'flex', alignItems: 'center', gap: 1 }}>
                        {asset.name}
                        <Chip size="small" label="3D Tiles" />
                        <Chip size="small" variant="outlined" label={scopeLabel(asset.scope)} />
                      </Box>
                    }
                    secondary={`Asset ${asset.assetId} — packed tileset rendition`}
                    secondaryTypographyProps={{ component: 'div' }}
                  />
                </ListItem>
              );
            })}
          </List>
        )}

        {tab === 2 && (
          <Box sx={{ display: 'flex', flexDirection: 'column', gap: 2, pt: 1 }}>
            <TextField
              label="Tileset URL"
              placeholder="https://…/tileset.json or …/dataset.3tz"
              value={urlValue}
              onChange={(e) => setUrlValue(e.target.value)}
              size="small"
              fullWidth
            />
            <TextField
              label="Display name (optional)"
              value={urlName}
              onChange={(e) => setUrlName(e.target.value)}
              size="small"
              fullWidth
            />
            <TextField
              label="Attribution (required)"
              placeholder="© Provider name"
              value={urlAttribution}
              onChange={(e) => setUrlAttribution(e.target.value)}
              size="small"
              fullWidth
              helperText="Shown in the viewer overlay — required by most providers' terms."
            />
            <Typography variant="caption" color="text.secondary">
              Local-frame tilesets render at the project origin. Georeferenced (ECEF/region)
              tilesets place themselves on the globe in the project&apos;s frame automatically.
            </Typography>
            <Box>
              <Button
                variant="contained"
                size="small"
                disabled={!urlValid || busyRef !== null}
                onClick={addExternalUrl}
              >
                Add layer
              </Button>
            </Box>
          </Box>
        )}
      </DialogContent>
      <DialogActions>
        <Button onClick={onClose}>Close</Button>
      </DialogActions>
    </Dialog>
  );
};

export default AddLayerDialog;
