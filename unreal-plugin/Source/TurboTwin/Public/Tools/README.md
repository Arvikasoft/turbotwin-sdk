# Tools

Interactive twin-manipulation tools built on the Scriptable Tools Framework
(`UScriptableModularBehaviorTool`).

## AddRelationshipTool cross-class contract

`UAddRelationshipTool` does **not** configure itself — `UTwinInteractionToolProgrammatic`
injects its inputs before starting it, then the tool applies target filtering:

```cpp
AddRelTool->DragStartActor         = SourceTwinActor;
AddRelTool->SelectedRelationshipName = "contains";
AddRelTool->SelectedTargetDtmi     = "dtmi:example:Room;1"; // optional
AddRelTool->ApplyTargetFilteringForSource();
```

- If the source model has exactly one relationship, the context menu skips the
  sub-menu and starts the tool directly.
- When `SelectedTargetDtmi` is set, icons on non-matching twins are hidden for the
  duration of the drag. All hidden visuals are restored on completion, cancel (ESC),
  or tool shutdown — a tool that exits without restoring leaves twins invisible.

## DeleteRelationshipTool

`ExecuteDeletion(bDeleteAll)`: `false` deletes the single `(Source,Target,Relationship)`
edge; `true` deletes every relationship on `SourceTwinId` (ignores Target/Relationship).
