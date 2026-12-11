import { useState, type ElementType } from 'react';
import {
  Box,
  Divider,
  IconButton,
  Paper,
  Popover,
  Slider,
  Stack,
  Switch,
  Tooltip,
  Typography,
} from '@mui/material';
import {
  CAMERA_DEFAULTS,
  CAMERA_MODES,
  CAMERA_MODE_DESC,
  CAMERA_MODE_LABEL,
  CAMERA_MODE_ORDER,
  formatSliderValue,
  type CameraModeKey,
  type CameraModeValues,
} from '../cameraModes';
import type { UnitSystem } from '../protocol';
import { ViewIcon } from '../contentIcons';

/** The glyph for each camera mode (shown in the camera panel's mode switcher). */
export const CAMERA_MODE_ICON: Record<CameraModeKey, ElementType> = {
  freeLook: ViewIcon.cameraFreeLook,
  freeOrbit: ViewIcon.cameraOrbit,
  walk: ViewIcon.cameraWalk,
};

export interface CameraPanelProps {
  mode: CameraModeKey;
  values: CameraModeValues;
  onModeChange: (m: CameraModeKey) => void;
  onValuesChange: (v: CameraModeValues) => void;
  /** Display units for the speed sliders (they stay m/s on the wire). Default metric. */
  units?: UnitSystem;
}

/**
 * The camera settings panel, mirroring the Unreal client's camera panel: an
 * icon+label mode switcher, the active mode's tuning sliders, a live controls
 * cheat-sheet, and a per-mode Reset. `ViewerPage` shows it in the tool-rail
 * flyout like every other tool; `CameraControl` wraps it in a floating
 * popover for hosts that place their own button over the canvas.
 */
export function CameraPanel({
  mode,
  values,
  onModeChange,
  onValuesChange,
  units,
}: CameraPanelProps) {
  const cfg = CAMERA_MODES[mode];
  const modeVals = values[mode] as Record<string, number | boolean>;

  const setVal = (key: string, v: number | boolean) =>
    onValuesChange({ ...values, [mode]: { ...values[mode], [key]: v } });
  const resetMode = () => onValuesChange({ ...values, [mode]: { ...CAMERA_DEFAULTS[mode] } });

  return (
    <Paper
      elevation={3}
      sx={{ p: 1.5, width: 560, maxWidth: 'calc(100vw - 80px)', borderRadius: 2 }}
    >
      {/* Mode switcher: icon always, label only on the selected mode */}
      <Stack direction="row" spacing={0.5} sx={{ mb: 1.5 }}>
        {CAMERA_MODE_ORDER.map((m) => {
          const Icon = CAMERA_MODE_ICON[m];
          const on = m === mode;
          return (
            <Tooltip key={m} title={`${CAMERA_MODE_LABEL[m]}: ${CAMERA_MODE_DESC[m]}`}>
              <Box
                component="button"
                onClick={() => onModeChange(m)}
                sx={{
                  display: 'inline-flex',
                  alignItems: 'center',
                  gap: 0.75,
                  px: 1.25,
                  py: 0.75,
                  border: 'none',
                  borderRadius: 1,
                  cursor: 'pointer',
                  bgcolor: on ? 'primary.main' : 'action.hover',
                  color: on ? 'primary.contrastText' : 'text.secondary',
                  fontSize: 12,
                }}
              >
                <Icon fontSize="small" />
                {on && <span>{CAMERA_MODE_LABEL[m]}</span>}
              </Box>
            </Tooltip>
          );
        })}
      </Stack>

      {/* Body: settings | cheat-sheet */}
      <Stack direction="row" spacing={2}>
        <Box sx={{ flex: 1, minWidth: 200 }}>
          {cfg.controls.map((c) =>
            c.kind === 'slider' ? (
              <Tooltip key={c.key} title={c.hint} placement="left">
                <Box sx={{ mb: 1 }}>
                  <Box sx={{ display: 'flex', justifyContent: 'space-between', mb: 0.25 }}>
                    <Typography variant="caption" sx={{ color: 'text.secondary' }}>
                      {c.label}
                    </Typography>
                    <Typography variant="caption" sx={{ fontVariantNumeric: 'tabular-nums' }}>
                      {formatSliderValue(c, modeVals[c.key] as number, units)}
                    </Typography>
                  </Box>
                  <Slider
                    size="small"
                    min={c.min}
                    max={c.max}
                    step={c.step}
                    value={modeVals[c.key] as number}
                    onChange={(_, v) => setVal(c.key, v as number)}
                  />
                </Box>
              </Tooltip>
            ) : (
              <Tooltip key={c.key} title={c.hint} placement="left">
                <Box sx={{ display: 'flex', alignItems: 'center', mb: 1 }}>
                  <Switch
                    size="small"
                    checked={modeVals[c.key] as boolean}
                    onChange={(e) => setVal(c.key, e.target.checked)}
                  />
                  <Typography variant="body2">{c.label}</Typography>
                </Box>
              </Tooltip>
            ),
          )}
        </Box>

        <Divider orientation="vertical" flexItem />

        <Box sx={{ width: 300 }}>
          <Typography variant="caption" sx={{ fontWeight: 700, display: 'block', mb: 0.75 }}>
            {CAMERA_MODE_LABEL[mode]} Controls
          </Typography>
          {cfg.cheats.map((row) => (
            <Box key={row.action} sx={{ display: 'flex', gap: 1.25, py: 0.375 }}>
              <Typography variant="caption" sx={{ minWidth: 104 }}>
                {row.action}
              </Typography>
              <Typography
                variant="caption"
                sx={{ color: 'primary.light', fontVariantNumeric: 'tabular-nums' }}
              >
                {row.keys}
              </Typography>
            </Box>
          ))}
        </Box>
      </Stack>

      {/* Reset (per active mode) */}
      <Box sx={{ display: 'flex', justifyContent: 'flex-end', mt: 1.25 }}>
        <Tooltip title={`Restore the ${CAMERA_MODE_LABEL[mode]} defaults`}>
          <Box
            component="button"
            onClick={resetMode}
            sx={{
              px: 1.5,
              py: 0.625,
              border: 'none',
              borderRadius: 1,
              bgcolor: 'action.hover',
              color: 'text.primary',
              cursor: 'pointer',
              fontSize: 12,
            }}
          >
            Reset
          </Box>
        </Tooltip>
      </Box>
    </Paper>
  );
}

/**
 * A floating videocam button (with the active mode's glyph) that opens
 * [`CameraPanel`] in a popover. The parent positions the button over the
 * canvas; `compact` fits it into a vertical tool rail instead.
 */
export function CameraControl({
  mode,
  values,
  onModeChange,
  onValuesChange,
  units,
  compact = false,
}: CameraPanelProps & {
  /** Rail variant: a single mode-icon trigger that fits a vertical tool rail
   *  (no floating background), with the panel opening to the RIGHT of the
   *  button rather than below it. Default is the floating over-canvas button. */
  compact?: boolean;
}) {
  const [btnEl, setBtnEl] = useState<HTMLButtonElement | null>(null);
  const [open, setOpen] = useState(false);
  const ModeIcon = CAMERA_MODE_ICON[mode];

  return (
    <>
      <Tooltip
        title={`Camera Controls · ${CAMERA_MODE_LABEL[mode]}`}
        placement={compact ? 'right' : 'left'}
      >
        <IconButton
          ref={setBtnEl}
          size="small"
          color={compact && open ? 'primary' : 'default'}
          onClick={() => setOpen((o) => !o)}
          // Rail variant inherits the rail's surface (no floating background) and
          // shows just the active mode's glyph, matching the other tool buttons.
          sx={
            compact
              ? undefined
              : {
                  bgcolor: 'background.paper',
                  opacity: open ? 1 : 0.85,
                  '&:hover': { bgcolor: 'background.paper', opacity: 1 },
                }
          }
        >
          {compact ? (
            <ModeIcon fontSize="small" />
          ) : (
            <>
              <ViewIcon.camera fontSize="small" />
              <Box component="span" sx={{ width: 1, height: 16, bgcolor: 'divider', mx: 0.5 }} />
              <ModeIcon fontSize="small" />
            </>
          )}
        </IconButton>
      </Tooltip>

      <Popover
        open={open}
        anchorEl={btnEl}
        onClose={() => setOpen(false)}
        anchorOrigin={
          compact
            ? { vertical: 'top', horizontal: 'right' }
            : { vertical: 'bottom', horizontal: 'center' }
        }
        transformOrigin={
          compact
            ? { vertical: 'top', horizontal: 'left' }
            : { vertical: 'top', horizontal: 'center' }
        }
        PaperProps={{
          sx: { bgcolor: 'transparent', boxShadow: 'none', ...(compact ? { ml: 1 } : {}) },
        }}
      >
        <CameraPanel
          mode={mode}
          values={values}
          onModeChange={onModeChange}
          onValuesChange={onValuesChange}
          units={units}
        />
      </Popover>
    </>
  );
}
