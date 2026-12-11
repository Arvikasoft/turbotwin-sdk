# Import Studio

Import Studio turns spreadsheets and exports into a living twin graph — drop a
file, map its columns to your models (or let the AI propose the mapping),
preview, and import. Re-importing the same file **updates instead of
duplicating**, so a monthly export from your CMMS becomes a one-click sync.

You'll find it in the webclient under **Import** in the project's left menu (group **DATA**; Writer role
required).

!!! tip "Already have DTDL / Azure Digital Twins JSON?"
    Drop it on the same page — native graph JSON is detected automatically and
    imports directly, no column mapping needed. For the SDK-level import
    reducers, see the [Import/Export Workflow](import-export.md).

## Supported formats

| Format | Notes |
|--------|-------|
| **CSV / TSV** | One sheet per file, named after the file. Header row required. Drop or pick several files at once to map them as the sheets of one import. |
| **XLSX / XLS** | Each worksheet becomes its own entity (e.g. `Pumps` + `Sites`). Capped at 50 MB — export very large workbooks as CSV instead. |
| **JSON / JSONL** | An array of objects, or an object whose keys hold arrays (each key becomes a sheet). Nested objects are flattened to dot-paths (`region.country`). |
| **DTDL / ADT graph JSON** | TurboTwin's native export format, or an Azure Digital Twins export. Skips the mapping canvas entirely, so it imports on its own, not with other files. |
| **CAD and 3D files** (`.dxf`, `.dwg`, `.zip`, `.stl`, `.glb`) | Not read here. The page says "This is a 3D or CAD file. To see it in 3D, import it as an asset." and offers **Import as a 3D asset**, which opens **New Asset** on the project's **Assets** page: choose the file there. See [CAD & Survey Import](cad-survey-import.md). |
| **IFC (BIM)** | The building's spatial structure (site → building → storey → space) becomes a `Spatial` sheet and every element (walls, doors, equipment…) an `Elements` sheet with its property sets as columns. Keep the suggested GlobalId twin ids — they match the element identity in the 3D geometry, so imported twins line up with the converted model. Capped at 64 MB — bigger models: upload as a 3D asset instead. Full story: [BIM / IFC Import](bim-ifc.md). |

You can drag files anywhere on the page, browse, or paste rows directly into
the paste box.

**Several files at once.** CSV, TSV, Excel, JSON, GeoJSON and Parquet files
dropped together become the sheets of one import, up to 256 MB in total. A file
with one sheet gives a sheet named after the file, and a name that is already
taken gets a number. DTDL or twin-graph JSON, IFC and CAD or 3D files import on
their own: a batch holding one is refused and the page names the file.

**From a 3D asset.** Any converted asset with an object hierarchy (IFC, USD,
FBX, glTF, OBJ) has a **Map to twins** button on its asset page. It opens the
studio with the asset's hierarchy already loaded — no file drop, no size cap.
IFC assets give the Spatial/Elements sheets above. Other formats give one
`Nodes` sheet: `Path` (unique — use it as the row identity), `Name`,
`NodeType`, `ParentPath`/`ParentName` (mapped to `contains`, so the twins
follow the model's tree) and the objects' custom attributes as columns.

## The mapping canvas

After the drop, the studio parses and profiles the file (in a background
worker — large files don't freeze the page) and shows one mapping table per
sheet:

1. **Target model** — pick which DTDL model this sheet's rows become, or
   choose **✦ New model from this sheet** to have one drafted from the
   profiled columns (see [Blank projects](#blank-projects-suggested-twin-structure)).
   Sheets without a target model are skipped.
2. **Row identity** — the column that becomes each twin's id (lowercased and
   slugified, e.g. `P-101 / Main` → `p-101-main`). Pick a **stable, unique**
   column: an asset tag, functional location, or GUID. The studio suggests the
   best candidate and shows its uniqueness stats. This choice is what makes
   re-imports update instead of duplicate. It also lets a second file add to
   the same twins: in **Merge** mode, the default, a file with the same ids adds
   its columns and keeps what the earlier file wrote.
3. **Column roles** — map each remaining column:

   | Role | Effect |
   |------|--------|
   | Property | Writes a model property. The value type is coerced to the property's schema; optional unit conversion (°F→°C, psi→kPa, ft→m, …) is applied at import. |
   | Incoming relationship / Outgoing relationship | Treats the column as a reference to another twin — e.g. a `Site` column creates a `contains` relationship from the site to this row (incoming: the other twin is the source), or an `Area` column a `locatedIn` relationship from this row to the area (outgoing: this row is the source). The detail cell reads "other twin contains this row" or "this row locatedIn other twin" and has a direction select. The other twin is found by its twin id, or by a key column of any sheet, this one included (a `ParentCode` column that holds the `Code` of another row of the same sheet: **look up this sheet by Code**). **＋ create parent twins** (incoming only) materializes the parents from the column's distinct values when they don't exist anywhere yet. Giving the column another role, or skipping the sheet, removes those parent twins from the mapping again. |
   | Latitude / Longitude | Becomes the twin's geographic position (visible on the Map and in the 3D viewer). |
   | Elevation (m) | The height of that position in metres, for example a drill-hole collar's `collar_z`. Picking latitude, longitude or elevation keeps the other two. |
   | Display name | The twin's human-readable name. |
   | Collect into parent | For a sheet with several rows per parent (drill-hole intervals, surveys, readings): choose **Collect into &lt;entity&gt;** as the sheet's target. Each parent twin gets one property holding its rows as a JSON array, instead of one twin per row. The **parent key** column matches the parent's row-identity column; the other columns become fields of each row. See [One twin per drill hole](#one-twin-per-drill-hole). |

   | Unmapped | Ignored. Unmapped columns never block an import. |

   A column can have two jobs: a Turbot proposal can use one column for both elevation
   and a property. The row then shows **Elevation (m)** with a note that the column is
   also written to that property, and **Remove the property** ends the second job.
   Choosing a position role in the dropdown removes the property from a model this
   import creates, unless another sheet on that model still writes it, so no twin
   carries it empty.

Every mapping carries a colored chip showing **where it came from** — `ai`
(Turbot proposed it, with a confidence score), `human` (you set it), or
`template` (applied from a saved template). Hover an `ai` chip to see
Turbot's reason for that column. Review anything the AI proposed before
importing; nothing is applied without your click.

## Blank projects — suggested twin structure

You don't need any models before your first import. On a blank project the
studio builds the structure *from* your file:

- **✦ New model from this sheet** (in the target-model dropdown) drafts a DTDL
  interface from the profiled columns — number columns become `double`
  properties, date columns `dateTime`, and so on — and auto-maps everything:
  row identity, display name, lat/lon → position, the rest as typed
  properties. The draft renders as an explicit *"will create model"* card, and
  the import confirmation lists every model being created — nothing is minted
  silently.
- **＋ create parent twins** (on an incoming relationship column) turns a reference
  column into a real hierarchy: one parent twin per distinct value — a `Site`
  column with 37 values becomes 37 Site twins, each containing its rows'
  twins, with its own drafted parent model. This is how a single flat CSV
  yields sites → equipment instead of a flat pile.
- With a Turbot agent on the project, the AI does all of the above in one
  proposal: on an empty project it designs the model set (one interface per
  sheet, parent models for reference columns) and pre-fills the canvas for
  your review.

### One twin per drill hole

A drill-hole workbook has a collar sheet (one row per hole) and interval sheets
(assays, lithology, surveys: many rows per hole). Separate CSV files work the
same way: drop `collars.csv`, `surveys.csv`, `geology.csv` and `assays.csv`
together, and each one is a sheet. Map the collar sheet as an
entity, then set each interval sheet's target to **Collect into Collars**. Pick
the parent key (`hole_id`; the studio suggests the column whose values best
match the collars' ids), the property name (for example `assays`) and the
column to order by (`from_m`). The preview line shows what you get, for
example `9 rows → 3 parents, max 3 per parent, 0 orphan rows`.

Each hole twin then carries `assays` as a JSON array, one object per interval
in depth order: `[{"from_m":0,"to_m":1,"au_ppm":0.4}, …]`. An empty or
unreadable cell stays in the row as `null`, and a date becomes ISO text. An
interval row whose hole is not in the collar sheet is not imported and shows
as a warning row in the report, so nothing is dropped silently.

**Holes that are already twins.** For an interval file with no collar sheet, set
its target to **Collect onto existing twins of &lt;model&gt;**. The studio picks the
column whose values best match that model's twins. The preview says how they match,
for example `9 rows. 3 of 3 hole_id values match existing twins of
dtmi:import:DrillHole;1.` A value with no twin yet becomes a new twin of that model.
In Merge, the twins keep their name and everything else they hold, and get the
new list. In Replace, they lose everything else, and if several files collect onto
the same twins, only the last file's list stays.

**Match on a column other than the id.** When a collar sheet's row identity is not
the column the interval rows refer to, choose it under **Match on**.

**One list name holds one sheet.** A list is replaced whole, in Merge too, and Undo
does not bring the old rows back. So:

- Two sheets of one import under one property name are an error. The sheet shows
  **Rename to &lt;name&gt;**, which picks a name nothing else uses.
- When the twins already hold data under the name, a warning at the sheet says how
  many rows on how many twins, and from which sheet. **Import** stays off until you
  choose **Rename to &lt;name&gt;** or **Replace the list**. Replace asks you to type
  `IMPORT`, and the warning shows again in the confirmation and under the dry-run
  result. The server dry run checks the graph, not what it replaces.
- Importing the same rows again needs no choice, because nothing is lost. The studio
  compares the rows of each list with the rows the twin holds now, and calls it a
  re-import when they are the same on every twin. When they differ, for example in a
  newer export, even one that only adds rows, it asks you to choose, and it names the
  twins whose rows differ. The file name does not matter.
- A twin that holds the list and has no row in this import keeps its rows. The warning
  names it, so a file without a hole does not clear that hole's list.

If models *do* exist, the same flow maps onto them instead — new models are
only proposed when nothing matches. DTDL/ADT files skip all of this: they
carry their own structure and import directly.

## AI-proposed mappings (Turbot)

If your project has a Turbot agent, the studio requests a mapping proposal the
moment your file is profiled — by the time you've looked at the sample rows,
the canvas is usually pre-filled: target model matched to your columns, row
identity chosen and justified, unit conversions detected (a `temp_f` column
mapped to a °C property gets the °F→°C conversion automatically).

You can also **ask for changes in plain language** in the Turbot lane under
the canvas — *"make the area column the parent instead"* — and the canvas
updates live, with the changed mappings marked `ai`.

When Turbot is unsure about a column, it says so. Its questions (*"Turbot
asks · collar_z: is this metres above sea level?"*) and notes show above the
**Ask Turbot** box as soon as the mapping arrives, questions first. **answer**
starts a reply in the box with the column's name; your next change request
sends Turbot its earlier questions with your answer.

!!! note "Privacy"
    Your file never leaves the browser. The AI sees only column *profiles* —
    names, inferred types, null/uniqueness ratios, and a handful of sample
    values per column — plus your project's model list.

Turbot proposes a sheet with several rows per parent (drill-hole surveys,
geology and assay intervals) as **Collect into &lt;entity&gt;**, not as twins.
Before it answers, it checks its mapping against your file's profile: a
row-identity column that repeats or is empty, two sheets on different models
that share sample ids, a twin that would contain itself, an interval sheet
mapped as twins. That check reads samples, so it can miss a shared id, and two
sheets on one model under Merge are allowed on purpose: the strip below warns
about both. For an edit, it checks only the rules the edit broke, so a rule
your own mapping already breaks stays your call. When the mapping breaks
one of these and there is time, Turbot
fixes it once; a mapping it can't fix comes back as an error that names the
rule.

Some of what it finds is your call, so it comes back as a question. A sheet
with the same ids as another, one row each, is left out when its name says it
is a summary and it carries no position or list, and Turbot asks whether to
import it too. Any other such pair stays, and Turbot asks whether to keep both.
Two lists whose rows repeat each other (same parent, same from and to) are named
in one question.

A list never takes the name of a list your twins already hold, unless it is the
same data again or you ask for that name in an edit. Otherwise it gets a name of
its own, and Turbot asks. When the same data comes again, Turbot keeps the name and
says so in a note, and the studio compares the rows.

A sheet with several rows per id and no sheet that lists those ids becomes one
twin per id, with the rows in a list on it. Turbot asks whether that is right,
and says so if those twins lose a position or a link that way.

While Turbot works, the studio shows where the request stands (picked up,
designing the mapping, fixing a rule it broke, sending it back) and how
long it has taken; a large workbook can take over a minute. After 90
seconds without any sign from Turbot the studio stops waiting and says
why, with a **Retry** button (for an edit,
Retry sends the same instruction again). An answer that arrives after that
is offered with **Use it** and is never applied on its own, so it cannot
overwrite what you mapped in the meantime. The studio asks Turbot only for
users with the Writer role, the role that importing needs; a Reader is told
why instead.

After **Ask Turbot** the lane says what changed on the canvas, for example
`collars: collar_z is now Elevation (m)`. When nothing did, it says that instead,
so an answer never reads as an edit. A confidence score moving is not an edit.

If no agent is available (or the project module predates the feature), the
studio says so and everything works manually.

## Validation and the preview strip

The strip above the Import button re-validates the **whole file** on every
mapping edit:

- **✓ clean / ⚠ warnings / ⛔ skipped** — per-row results. Warnings (a value
  that isn't a number, an unresolvable parent reference) don't block the
  import; rows with errors (e.g. an empty id) are skipped.
- **N links have no target twin and will not be created** — a parent or
  relationship column names a twin that is in neither the file nor the project.
  The rows still import, without that link; each row's warning in report.csv
  names the missing target. Import the targets first, or import this file again
  once they exist. A value that makes no twin id at all, such as a `-` or `?`
  placeholder, counts too: leave the cell empty on a row that has no parent.
  This warning stays in sight when other warnings are folded into **+N more**.
- **✚ new / ↻ rows update existing twins** — how many rows create twins and
  how many match twins that already exist in the project. The second chip
  follows the [conflict mode](#importing): it says **update** in Merge,
  **replace** in Replace, and **not replaced** or **import stops** in the other
  two. A confirmation comes before the import in every mode when a row matches.
- **Two sheets, same twins** — when two sheets make the same twin ids, a warning
  names both sheets and how many twins, says which one wins, and offers **Skip**
  for either. Skipping a sheet moves the lists collected into it to the other sheet,
  and the warning says so. Under Merge on one model, each twin gets the columns of both,
  and the later sheet wins where both set a value. On different models each twin ends
  up on the later sheet's model, and Merge drops what that model does not define. When
  that would remove any column of the first sheet, it is an error that names them, and
  **Import** stays off until you map both sheets to one model or skip one.
- **report.csv** — downloads the full per-row report (sheet, row, twin id,
  create/overwrite, status, messages) for auditing or fixing the source file.
- **Dry-run (server)** — asks the project's module whether the whole graph would
  import, and writes nothing. It sends each collected list as an empty one, since
  the module does not read inside them. Links without a target twin are left out
  before the graph is sent, so the result reads **valid, but N links have no
  target twin and will not be created**, never a plain **valid**. A mapping that
  is too large for one server message even then is not sent, and the page says why.
  This work and the live checks run in the background, so the page stays usable on
  a big file; **Checking this mapping…** shows while the numbers on screen are from
  before your last edit.
- **Preview N positions in 3D** — with latitude and longitude mapped, shows
  where each twin would land, before anything is written. Under a drill-hole
  collar with collected survey or interval rows (from/to columns), it also
  draws the hole's trace: a point every 10 m down the survey's depth, azimuth
  and dip, or straight down to the deepest interval without a survey (spaced
  wider when the points would pass the preview's 20,000).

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

The confirmation names the properties at stake, from what the twins hold right now.
In Merge it names the properties this file overwrites, without a list that gets the
same rows back. In Replace it names the
properties that are deleted, how many twins lose their position, and how many
relationships they have today. In Replace the same lines show in a warning above
**Import**, with **Switch to Merge**, before you reach the confirmation. A collected list under a name the twins already have
is replaced whole, so the confirmation repeats the warning about it: every paste
collects into `pasted` until you change the name, and a second paste would replace
the first one's list. See [One list name holds one sheet](#one-twin-per-drill-hole).

Chunks that were already applied when you cancel (or when something fails)
stay applied — because twin ids are deterministic, simply fixing the issue and
re-importing brings everything to the intended state.

The **Mode** selector decides what happens to a twin that already exists.

| Mode | What happens to an existing twin |
|------|----------------------------------|
| Merge (keep other fields), the default | Gets the values in this file. Its other properties, its position and its relationships stay. An empty cell does not clear a value. |
| Replace (only this file's fields) | Ends up with only this file's data. Properties, position, location stream and outgoing relationships not in this file are removed, and so are its geometry, rig and mesh-section bindings. |
| Only add new | Keeps its position and its text and number values. Enum, list and other structured values in this file still overwrite its own, and relationships in this file are added. |
| Fail if anything exists | Stops the import at the first one. Chunks already applied stay applied. |

Every new file starts on Merge. Only you or a saved template can change the
mode; a Turbot proposal never does. To clear a value or remove a column from
existing twins, use Replace, and check that the file holds everything those
twins should keep.

In Replace, a twin whose target model differs from its current model moves to the
new model, and it loses the properties that model does not define.

In Merge, a twin moves to another model only when that model defines every
property the twin has, and the Studio warns before the import. Otherwise:

- When most of the file's twins already exist on one model an earlier import
  created, and none on any other model, the new model is not created. The sheet
  lands on that existing model, and the file's new columns are added to it.
- Any other move that would remove properties stops the import, and the error
  names them. Map the sheet onto the existing model, or choose Replace to move
  the twins and remove those values. A new model with a relationship the existing
  model lacks is such a move, because Merge adds only columns to an existing model.

Parent twins you create from a column stay on the model most of them already have.

In Replace, a new model whose id already exists replaces that model. Its twins
lose the properties the new model does not define, including twins this file does
not mention, so map the file to the existing model instead.

In Merge, a new model that reuses the id of a model an earlier import created keeps
what that model has, and the file's new columns are added to it. Merge replaces no
model. If a new model would remove content from any other model that already
exists, such as one your team authored or one reached through a column that picks
the model per row, the import does not start and names what would go. Map the file
to the existing model to keep it, or choose Replace to remove it.

In Merge, a column that lands on an existing model is written the way that model
defines it, and the validation strip says when that differs from your mapping. A
number on a text column goes as text. On a number column, a cell that is not a
number is left out and shows as a warning on its row. A column whose property holds
a list, an object or another structured value is not imported.

A row that sets a position writes the whole position: with a blank elevation, the
twin ends up at elevation 0. A row with a blank latitude or longitude leaves the
position as it is.

A DTDL or twin-graph file uses the same selector. In Merge, its telemetry
streams that already exist are left as they are, and its system config keys are
added or updated while other keys stay. This path imports on the click, with no
confirmation, so check the Mode first.

## Receipts, history and undo

Every import ends in a receipt: rows imported of the rows read, rows packed into lists, counts, duration,
server warnings, and the report. From the receipt (or later from **Recent imports** on the empty page)
you can **Undo** an import:

- Undo deletes the twins that import **created** — including their properties,
  relationships and metadata.
- Twins that already existed and were only **updated** are *not* reverted —
  use [temporal queries](../typescript/temporal-queries.md) (`AS OF` before
  the import) to inspect or restore previous values.
- Twins someone created independently under the same id are detected and
  skipped, and the receipt shows deleted/skipped counts.
- Undo never deletes later work. A twin that was edited after the import (moved,
  a property changed, a link added) stays, and counts as skipped. So does a twin
  a surface is bound to, or the twin the project location follows.
- Undo goes newest first. While a later import in the project has not been
  undone, undoing an earlier one is refused and names the later one and when it
  was recorded: undo that first. Undoing it deletes the twins it created and
  reverts nothing else, so values it wrote onto an earlier import's twins go when
  those twins are deleted. A later import that created no twins, such as a Merge
  that only updated twins, can be undone too: that deletes nothing and keeps the
  values it changed, and marks it undone so the earlier import can be undone. The
  page says so in those words, and **Recent imports** shows `marked undone, data stays`.
- Undo is also refused after a later project-wide write that has no receipt to
  undo, such as a DTDL file with twins dropped into the Studio or a bulk load
  through the API. A file or upload of models alone does not count. Nothing can
  undo that write and waiting does not help, so earlier imports stay refused. To
  remove their twins, delete the twins directly.
- An import can be undone only while it is in the edit history the project keeps
  (its newest 2000 edits, at most 7 days). Older imports are refused, and so are
  imports recorded before this check existed.
- In Import Studio, an import that cannot be undone yet shows why in place of
  its Undo button.
- A failed or cancelled import can be undone too: it deletes the twins that landed
  before it stopped.
- A large undo runs in batches, and **Recent imports** shows its count. If the count
  stops, **Resume undo** continues from where it stopped.
- A very large import (tens of thousands of new twins) can create more twins than
  its receipt can list. Its undo deletes the listed twins and ends as
  `partly undone`, with the count of twins it kept. Those twins stay in the
  project: delete them directly.

A refused undo deletes nothing. To get earlier data back, read it with an
[`AS OF` query](../typescript/temporal-queries.md) from before the edit that
changed it.

## Templates — one-click re-import

After a successful import, name the mapping and **Save as template**. The
template is stored in the project (shared with your whole team) and is keyed
to the source's *shape* — its sheets and columns, not its filename. When
anyone drops next month's export of the same system (the same set of files, for
an import of several), the studio shows
*"matches saved template"* and one click restores the full mapping and the
mode it was saved with, which is the one case where the mode changes by itself.
A template saved in Replace brings Replace back, with a warning and a one-click
**Switch to Merge**. That makes recurring imports a drop-and-confirm operation.

A template maps sheets by name, and a file's sheet is named after the file. When
none of the names match, the studio says that nothing was mapped. When only some
match (`assays_nov.csv` where the template knew `assays.csv`), it names the
template's sheets this source lacks and the sheets left on *Skip this sheet*, so
you can map those by hand.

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
