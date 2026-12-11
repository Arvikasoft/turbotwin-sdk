/** The twin in Move & rotate (`ViewerPage` `editTwin`): the host's when it owns
 *  edit mode (controlled, `null` = not editing), else the selected twin while
 *  the page's own edit flag is on (uncontrolled). */
export function editTwinIdOf(
  host: { twinId: string | null } | undefined,
  ownEditing: boolean,
  selectedTwinId: string | null,
): string | null {
  if (host) return host.twinId;
  return ownEditing ? selectedTwinId : null;
}
