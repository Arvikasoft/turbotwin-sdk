/**
 * Deterministic test fixture: a 10k-row asset register the way a CMMS exports one.
 * Used by the package test and by scripts/gen-fixture.mjs for manual e2e runs.
 * Not exported from the package barrel.
 */

const STATUSES = ['Running', 'Standby', 'Maintenance', 'Fault'];

export function genAssetRegisterCsv(rows = 10000, sites = 37): string {
  const lines = ['Tag,Name,Site,temp_f,status,lat,lon,installed'];
  for (let i = 1; i <= rows; i++) {
    const site = `Site ${((i * 7) % sites) + 1}`;
    const tempF = 150 + ((i * 13) % 120) + (i % 10) / 10;
    const status = STATUSES[(i * 3) % STATUSES.length];
    const lat = (59.3 + ((i % 200) - 100) / 5000).toFixed(6);
    const lon = (18.0 + ((i % 300) - 150) / 5000).toFixed(6);
    const installed = `20${10 + (i % 15)}-${String((i % 12) + 1).padStart(2, '0')}-${String((i % 28) + 1).padStart(2, '0')}`;
    lines.push(
      `P-${String(i).padStart(5, '0')},"Pump ${i}",${site},${tempF.toFixed(1)},${status},${lat},${lon},${installed}`,
    );
  }
  return lines.join('\n');
}

/** Two-sheet JSON companion (pumps + sites) for cross-sheet relationship tests. */
export function genTwoSheetJson(pumps = 200, sites = 8): string {
  const siteRows = Array.from({ length: sites }, (_, i) => ({
    SiteCode: `S-${i + 1}`,
    SiteName: `Site ${i + 1}`,
    region: { country: 'SE', zone: `Z${(i % 3) + 1}` },
  }));
  const pumpRows = Array.from({ length: pumps }, (_, i) => ({
    Tag: `P-${String(i + 1).padStart(5, '0')}`,
    Name: `Pump ${i + 1}`,
    SiteCode: `S-${(i % sites) + 1}`,
    temp_f: 150 + (i % 120),
  }));
  return JSON.stringify({ Pumps: pumpRows, Sites: siteRows });
}
