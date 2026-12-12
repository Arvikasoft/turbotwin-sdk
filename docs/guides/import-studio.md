# Import Studio

Open **Data → Import** in the project sidebar as a Writer. Drop a file,
choose how its rows map to twins, then preview and import. To update the
same twins next month, use a stable identifier such as an equipment tag
and [save the mapping](#templates-one-click-re-import).

!!! tip "Already have DTDL or Azure Digital Twins JSON?"
    Import that file on its own. TurboTwin detects the graph and skips
    column mapping. Check **Mode** and any warnings before you select **Import graph**.
    A file with `$projectConfig` replaces the project origin and startup map in every mode.
    Choose **Start over** to leave without importing. For SDK examples, see [Import and export](import-export.md).

## Supported formats

| Format | Notes |
|--------|-------|
| **CSV / TSV** | One sheet per file, named after the file. Header row required. Drop or pick several files at once to map them as the sheets of one import. |
| **XLSX / XLS** | Each worksheet becomes its own entity (e.g. `Pumps` + `Sites`). Capped at 50 MB — export very large workbooks as CSV instead. |
| **JSON / JSONL** | An array of objects, or an object whose keys hold arrays (each key becomes a sheet). Nested objects are flattened to dot-paths (`region.country`). |
| **DTDL / ADT graph JSON** | TurboTwin's native export format, or an Azure Digital Twins export. Skips the mapping canvas entirely, so it imports on its own, not with other files. |
| **CAD and 3D files** (`.dxf`, `.dwg`, `.zip`, `.stl`, `.glb`) | Choose **Import as a 3D asset** to open **New Asset** on the project's **Assets** page. Select your file there. See [CAD and survey import](cad-survey-import.md). |
| **IFC (BIM)** | `Spatial` contains sites, buildings, storeys and spaces. `Elements` contains objects such as doors and walls, with property sets as columns. Keep `GlobalId` as the twin ID to match the 3D geometry. [Upload IFC files over 64 MB as assets](bim-ifc.md). |

Drag files onto the page or choose **Browse files**. To paste CSV or JSON,
use the text box and select **Preview rows**. If your project uses Turbot,
[check which data it receives](#ai-proposed-mappings-turbot) before loading a table.

### Combine multiple files

Drop CSV, TSV, Excel, JSON, GeoJSON or Parquet files together to map
them as sheets of one import, up to 256 MB total. A single-sheet file
takes its filename as the sheet name. Duplicate names get a number.
Import graph JSON, IFC, CAD and 3D files separately. The page identifies
any file blocking a batch.

### Start from an existing 3D asset

Open a converted IFC, USD, FBX, glTF or OBJ asset with an object hierarchy
and choose **Map to twins**. This loads its hierarchy directly without a
file size limit.

IFC supplies the two sheets above. Other formats supply a `Nodes` sheet.
Use the unique `Path` as the row identity. Columns include `Name`,
`NodeType` and custom attributes. Map `ParentPath` and `ParentName` to
`contains` to follow the model's tree.

## The mapping canvas

Import Studio examines the file in the background and shows a table
for each sheet.

1. Choose a **Target model** for the sheet or select **✦ New model from this sheet**. Sheets without a target are skipped.
2. Choose a **Row identity**. Use a unique column that will stay the same between exports. Check the suggested column's uniqueness. TurboTwin converts values such as `P-101 / Main` to IDs such as `p-101-main`.
3. Assign **Column roles**. In the default **Merge** mode, a second file can add fields to existing twins by using the same IDs.

| Role | Effect |
|---|---|
| Property | Converts values to the model's type. Optionally convert units, for example °F to °C, psi to kPa or ft to m. |
| Incoming relationship | The other twin is the source. A `Site` column can mean “site contains this row.” |
| Outgoing relationship | This row is the source. An `Area` column can mean “this row is located in that area.” |
| Latitude / Longitude | Places the twin on the map and in 3D. |
| Elevation (m) | Sets the height in meters, such as a drill collar's `collar_z`. Selecting a position role preserves the other two mappings. |
| Display name | Sets the name people see. |
| Collect into parent | Choose **Collect into &lt;entity&gt;** as the sheet target. Match rows by parent key to store them as a JSON list on each parent twin. See [One twin per drill hole](#one-twin-per-drill-hole). |
| Unmapped | Ignores the column. It won't block an import. |

**Resolve relationships** by twin ID or a key column on any sheet.
For example, if `ParentCode` points to another row's `Code`, choose
**look up this sheet by Code**. For incoming links, **＋ create parent twins**
adds missing parents. Changing that column's role or skipping the sheet
removes the proposed parents.

**Check dual mappings.** Turbot may use `collar_z` for both elevation
and a property. Choose **Remove the property** to keep only elevation.
Manually assigning a position role removes the unused property from a
new model unless another sheet also writes it.

**Review suggestions.** Each chip shows who chose the mapping. Hover
over `ai` to see Turbot's reasoning and confidence. `human` marks manual
edits and `template` marks saved mappings. Review the proposal before importing.

## Blank projects — suggested twin structure

For your first import, choose **✦ New model from this sheet** to draft a
DTDL interface. Import Studio maps identity, display name and position,
then suggests types for other columns, such as `double` for numbers and
`dateTime` for dates. Review the “will create model” card and the list
of new models at confirmation.

A single sheet can create a hierarchy. For example, choose **＋ create
parent twins** on an incoming `Site` column with 37 distinct values.
In a blank project you'll get 37 site twins, their model and links to
each site's equipment. Turbot can propose this setup across all sheets.
It uses existing models where possible.

### One twin per drill hole

A collar sheet has one row per hole. Survey, geology and assay sheets
can have many. To keep the intervals together on each hole, use one
workbook or drop `collars.csv`, `surveys.csv`, `geology.csv` and
`assays.csv` together.

1. Map the collar sheet to a model using `hole_id` as the row identity.
2. Set each interval sheet's target to **Collect into Collars**.
3. Select the parent key, such as `hole_id`. The suggested key has the most matches. If it references a different collar column, select that column under **Match on**.
4. Give each list its own property name, such as `assays`. Order rows by `from_m`.
5. Check the preview for missing parents. For example, `9 rows → 3 parents, max 3 per parent, 0 orphan rows` means all nine rows matched.

Each hole's `assays` property contains a JSON array in depth order,
such as `[{"from_m":0,"to_m":1,"au_ppm":0.4}]`. Empty or unreadable
cells become `null` and dates become ISO text. An interval missing
its collar is skipped with a warning in the report.

**Already have twins for the holes?** If the file contains only intervals,
choose **Collect onto existing twins of &lt;model&gt;**. The preview
shows how many IDs match the suggested key. Unmatched IDs create new
twins on that model. **Merge** adds the list to existing twins and
keeps other data. **Replace** removes other data. If several files
collect onto the same twins in Replace, only the last file's list survives.

!!! warning "Replacing a list replaces every row"
    This also applies in **Merge** mode. Undo cannot recover the old
    list. Use one property name per sheet.

| Situation | What happens |
|---|---|
| Two sheets use the same list name | Choose **Rename to &lt;name&gt;** to resolve the conflict. |
| A list would change, even by a single new row | The warning names the affected twins, sheet and row counts. Choose **Rename to &lt;name&gt;** or **Replace the list** to enable **Import**. Replacement requires typing `IMPORT`. Review the warning under the dry run and at confirmation. |
| Every twin already has identical rows | Import Studio recognizes the data regardless of filename. No choice is needed. |
| A hole is absent from the file | The warning names the twin. Its current list stays intact. |

## AI-proposed mappings (Turbot)

If your project has a Turbot agent, it proposes a mapping as soon as the
file profile is ready. It can select models, identify unique keys, group
rows by parent and spot conversions such as `temp_f` to °C. If no agent
is available or the project module lacks this feature, map manually.

!!! note "What Turbot sees"
    For mapping, the browser sends column names, inferred types, null
    and uniqueness ratios, a few sample values per column and your model
    list. The original file stays in your browser.

### Refine a proposal

Review the questions and notes above **Ask Turbot**. Choose **answer**
to start a reply with the column name. Your next request includes the
earlier questions and your reply. You can also ask for a change such as
“Use Area as the parent.”

The canvas marks updated mappings `ai`. The response names each change,
for example `collars: collar_z is now Elevation (m)`. If only a confidence
score changed, the response reports no mapping edits.

### Check the assumptions

Turbot checks samples for empty or duplicate keys, shared IDs on different
models, self-links and interval rows mapped as individual twins. On an
edit it checks only new violations. If time permits, it tries one repair.
If that fails, the error names the rule. Sample checks can miss collisions,
so check the full preview before importing.

| Situation | What to review |
|---|---|
| Two sheets contain the same IDs, one row each | Turbot asks whether to keep both. It initially skips a summary sheet with no position or list and otherwise keeps both. |
| Two lists repeat the same intervals | Turbot flags matching parents and from/to values together. |
| A list name exists | Turbot suggests another name unless the data matches or you requested that name. Import Studio compares the actual rows. |
| Several rows share an ID and there's no parent sheet | Turbot proposes one twin per ID with a list of rows. Check its notes about missing positions or links. |

### If the request takes a while

Large workbooks can take over a minute. The status shows elapsed time and
progress. After 90 seconds without an update, choose **Retry** to resend
the request. Late results require **Use it**, so you can keep editing
without losing your work.

## Validation and the preview strip

Each mapping change triggers a check of the entire file. Wait for
**Checking this mapping…** to clear before relying on the counts.

| Preview | What to check |
|---|---|
| **Clean / warnings / skipped** | Warnings allow the row through. Errors such as an empty ID skip the row. |
| **Links have no target twin** | Rows import without those links. See `report.csv` for missing IDs. Import targets first or repeat the import after they exist. Leave absent references blank. Placeholders such as `-` and `?` count as missing targets. |
| **New / existing twins** | The counts follow the [conflict mode](#importing). Expect a confirmation when mapped rows match existing twins. |
| **report.csv** | Download sheet, row, twin ID, create/overwrite status and messages for each row. |

### Two sheets, same twins

If two sheets generate the same IDs, the warning identifies the overlap
and which sheet wins. Choose **Skip** to omit either sheet. Lists collected
into it move to the remaining sheet.

In **Merge**, sheets targeting the same model contribute columns together.
The later sheet wins on shared values. With different models, the later
model wins. If that would drop earlier columns, **Import** stays disabled
and the error names the columns. Use one model or skip a sheet.

### Dry-run (server)

Validate the graph without writing it. The check omits unresolved links
and reports their count separately. It sends empty lists because the
module doesn't inspect list contents. A successful dry run can't tell you
which existing list rows you'll replace. If the reduced graph still
exceeds one server message, the page explains why it couldn't send it.

### Preview positions in 3D

Map latitude and longitude and choose **Preview N positions in 3D**.
Drill collars with collected survey or interval rows also show a trace.
It follows depth, azimuth and dip every 10 m, or runs vertically to the
deepest interval without a survey. The preview increases spacing to
stay within 20,000 points.

## Importing

The import runs in chunks with live progress and can be cancelled between
chunks. You type `IMPORT` to proceed when the import:

- reads more than **5,000 rows**, counted across the sheets it maps, so an interval
  file of 69,910 rows counts as that many even when it lands on 521 twins,
- **creates a new model**,
- **replaces existing twins** (Replace mode with any row that matches a twin), or
- **replaces a list** you chose to replace.

Any other import with rows that match existing twins asks with a plain confirm
button, and says what those twins keep.

Read the confirmation carefully. **Merge** names the properties it will
overwrite and excludes identical lists. **Replace** lists deleted
properties, twins losing their position and existing relationship counts.
The same warning appears above **Import**, with **Switch to Merge**.

Pasted lists default to `pasted`. Change the name before a second paste
if you want to keep both [lists](#one-twin-per-drill-hole).

Cancellation or failure leaves completed chunks in place. Check the
receipt before retrying with the same row identities.

### Choose a conflict mode

The **Mode** selector decides what happens to a twin that already exists.

| Mode | What happens to an existing twin |
|------|----------------------------------|
| Merge (keep other fields), the default | Gets the values in this file. Its other properties, its position and its relationships stay. An empty cell does not clear a value. |
| Replace (only this file's fields) | Ends up with only this file's data. Properties, position, location stream and outgoing relationships not in this file are removed, and so are its geometry, rig and mesh-section bindings. |
| Only add new | Keeps its position and its text and number values. Enum, list and other structured values in this file still overwrite its own, and relationships in this file are added. |
| Fail if anything exists | Stops the import at the first one. Chunks already applied stay applied. |

Each file starts in **Merge**. Only you or a saved template can change
the mode. Turbot never changes it.

### When the model changes

!!! danger "Replace can affect twins outside this file"
    Creating a model with an existing ID in **Replace** overwrites
    the existing model. All its twins lose properties missing from the
    new definition. Map to the existing model to keep that data.

In **Replace**, moving a twin to a different model also drops properties
the target model doesn't define. Check that the file contains everything
you want to keep.

In **Merge**, a move requires the target model to support every existing
property. Import Studio warns you before moving twins.

- If most twins already use one model created by an earlier import and none use another model, Import Studio reuses that model and adds columns.
- Reusing an earlier import's model ID also adds columns. Merge can extend a model with columns only. A new relationship can require a different model.
- If the change would remove properties or overwrite existing model content, the error lists what would be lost. This includes manually authored models and models selected per row. Map to the existing model or explicitly choose **Replace** to accept the loss.
- Parent twins generated from a column use the model most of them already have.

### Check field types and positions

In **Merge**, existing model definitions determine field types. The
preview flags mismatches. Numbers mapped to text become text. Invalid
numbers produce a warning and the field is omitted. Ordinary column
mapping skips list, object and other structured properties.

A position update writes all three coordinates. With latitude and
longitude present, a blank elevation becomes zero. If either horizontal
coordinate is missing, the row leaves the position alone.

### Import a DTDL or twin graph file

Check **Mode** before clicking. Graph files import without a confirmation.
In **Merge**, existing telemetry streams stay unchanged. Imported system
configuration keys are added or updated and unrelated keys remain.

## Receipts, history and undo

The receipt shows how many rows the import read, imported or collected
into lists, along with duration, server warnings and a report. Choose
**Undo** on the receipt or return to **Recent imports**. A disabled
action explains why it's unavailable. A refused undo deletes nothing.

!!! warning "Undo only removes twins the import created"
    It deletes their properties, relationships and metadata. It cannot
    restore updates to existing twins. To inspect earlier values, use
    [`AS OF`](../typescript/temporal-queries.md) with a time before the change.

### Which twins stay?

The receipt counts deleted and skipped twins. Skipped twins include
those created independently under the same ID, edited since import,
bound to a surface or followed by the project's location. Moving a twin,
changing a property or adding a link counts as an edit.

### Work backward through the receipts

1. Undo the newest import first. If a later import blocks you, the message identifies it and its time. A later update-only import becomes `marked undone, data stays`. Its values remain until changed or the twin is deleted.
2. Check the retained history. You can undo only imports within the latest 2,000 edits and at most seven days old. Imports predating this check are ineligible.
3. Check for later project-wide writes without a receipt. A DTDL graph with twins or an API bulk load blocks earlier undo permanently. A models-only upload doesn't. Remove affected twins directly if needed.

### Incomplete imports and large batches

You can undo a failed or canceled import to remove eligible twins from
completed chunks. Large undos run in batches. If the count stops in
**Recent imports**, choose **Resume undo**.

A receipt for tens of thousands of twins can run out of space to list
them all. A `partly undone` result gives the number left behind.
Delete those twins directly if needed.

## Templates — one-click re-import

After a successful import, name the mapping and choose **Save as template**.
Everyone in the project can use it. When Import Studio recognizes the
sheets and columns of a later export, choose the matching template to
restore the mapping **and its saved mode**. A template saved in Replace
restores Replace. Review the warning or choose **Switch to Merge**.

Templates match sheets by name. A filename change from `assays.csv` to
`assays_nov.csv` can change the sheet name. Check the missing names and
remap sheets marked **Skip this sheet**. If no names match, nothing is mapped.

## Importing from Claude Code

The same engine is available in [Claude Code](../claude-plugin/installation.md)
via the `/tt-import` command and the MCP `import_*` tools
([tools reference](../mcp-server/setup.md)): analyze a file, have Claude author
the mapping, validate, apply — with the same row caps, receipts and undo. File
contents are parsed locally and never enter the model context.

## Limits at a glance

| Limit | Value |
|-------|-------|
| XLSX file size | 50 MB (use CSV beyond that) |
| Several files dropped together | 256 MB in total |
| IFC file size | 64 MB (upload larger models as 3D assets) |
| Rows before typed confirmation | 5,000 source rows |
| Twin id | derived from the row-identity column, slugified (`a–z 0–9 . _ -`) |
| Collected rows per twin | ≤ the chunk size (2 MB of JSON); a larger parent is an error row, never cut short |
| What the AI sees | column profiles + a few sample values, never the file |
| Undo scope | created twins only, newest import first; updates need temporal restore |
