# IFC import test fixtures

## `minimal-ifc4x3.ifc`

**Provenance:** authored by the TurboTwin team for this repo — *not* downloaded
from any third party, so there is no upstream licence to honour. It carries the
same permissive terms as the rest of this package.

A hand-written, minimal but schema-valid **IFC4x3** STEP file. It exists to lock
in IFC4x3 support for the web-ifc import path (`../ifc.ts` and the cloud
geometry converter), which is otherwise only exercised on IFC4 / IFC2x3 files.

What it deliberately exercises:

- `FILE_SCHEMA(('IFC4X3'))` — schema detection must report IFC4x3.
- An **IFC4x3 infrastructure spatial container**: `IfcProject → IfcSite →
  IfcBridge`. `IfcBridge` (a subtype of `IfcFacility`, new in IFC4x3) must be
  classified as a spatial node, not an element — this is the coverage the
  `SPATIAL_TYPES` set adds over IFC4.
- A geometric element (`IfcWall`, a 4 × 0.3 × **3 m** extruded solid) contained
  in the bridge, carrying a property set (`Pset_BridgeCommon.IsLoadBearing`).
- A **mixed-case** `GlobalId` (`1A2b3C4d5E6f7G8h9I0jKL`) so the tests can prove
  GlobalIds are never slugified/lowercased (a hard invariant — slugified
  GlobalIds collide and break click-to-element).

The 3 m extrusion height also lets the converter test assert the wall spans
glTF **+Y** in world space (web-ifc already emits Y-up — no rotation is added).

Kept tiny and inline-committed (no LFS) to match the existing IFC test fixtures,
which synthesise IFC on the fly rather than downloading samples.
