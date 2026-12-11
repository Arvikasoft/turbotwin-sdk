/**
 * The name a model shows under, one rule for every web host (the webclient's explorers, dialogs,
 * graph, map and charts, and the 3D viewer's panels), so one model reads the same on every page.
 *
 * Model pickers are the one exception: each option shows the full DTMI under the name, so two
 * versions of a model can be told apart.
 */

/** What a model's label reads: a DTDL interface row, or a bare `{ dtmi }` for a model with no loaded row. */
export interface ModelLabelSource {
  dtmi: string;
  displayName?: { entries?: ReadonlyArray<{ value?: string }> };
}

/**
 * A model's label: its display name, else the DTMI's last segment without the version ("Room" for
 * `dtmi:com:example:Room;1`), else the DTMI itself.
 */
export function modelDisplayName(model: ModelLabelSource): string {
  return (
    model.displayName?.entries?.[0]?.value ||
    model.dtmi.split(';')[0].split(':').pop() ||
    model.dtmi
  );
}
