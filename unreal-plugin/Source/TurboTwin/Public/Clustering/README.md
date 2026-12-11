# Twin Icon Clustering / Declutter System

Screen-space clustering system that detects overlapping twin icons and merges them into cluster indicators.

## Problem

When the camera is far from a group of twins, their 32x32 screen-space icons overlap and become indistinguishable. Users can't tell which twin is which or click the right one.

## Solution

- **Screen-space distance clustering**: Detects when twin icon centers are <40px apart on screen
- **Union-Find algorithm**: Groups connected overlapping icons into clusters (handles chains: A overlaps B, B overlaps C -> all in same cluster)
- **Cluster icon**: Shows a count badge at the cluster centroid
- **Hover-to-expand**: Hovering a cluster icon unhides the actual twin icons and spreads them in a camera-relative grid around the cluster centroid
- **Native click handling**: Expanded icons are real `UDefaultIconWidget` instances, so native icon left-click/right-click works automatically
- **Tool integration**: AddRelationshipTool auto-expands clusters on drag-near via `FindClosestClusterByScreenProximity()`

## Architecture

```
UTurboTwinSubsystem
  +-- UTwinIconClusterManager (UObject, created by EnsureClusterManager or on session ready)
        |-- Runs clustering on timer (0.25s) + on camera movement
        |-- Manages cluster widget actors (transient actors with UWidgetComponent)
        |-- FTwinCluster[] with FUnionFind algorithm
        +-- Expand/Collapse: spreads actual twin icons in world space

Widget:
  UClusterIconWidget - collapsed cluster indicator (circle + count badge)
```

## Key Classes

| Class | Purpose |
|-------|---------|
| `UTwinIconClusterManager` | Core manager: runs clustering, manages lifecycle, expand/collapse |
| `FTwinCluster` | Data struct for a cluster (members, centroids) |
| `FUnionFind` | Union-Find data structure for grouping |
| `UClusterIconWidget` | Collapsed cluster indicator widget (hover triggers expand) |

## Expansion Mechanism

When a cluster is hovered, the manager:
1. Unhides the actual twin `ActorUI` (UWidgetComponent) for each member
2. Spreads them in a camera-relative grid using `CamRight`/`CamUp` vectors
3. Hides the cluster indicator widget
4. Native icon clicks (left-click select, right-click context menu) work automatically since the real widgets are shown

On collapse (mouse-leave with grace timer):
1. Restores original `ActorUI` relative locations
2. Re-hides icons that are still in an active cluster
3. Shows the cluster indicator widget again

## Hysteresis

Two distance thresholds prevent flickering at cluster boundaries:
- **Merge threshold** (40px): Distance to enter a cluster
- **Split threshold** (60px): Distance to leave a cluster

## Integration Points

- `TurboTwinSubsystem`: Creates/destroys ClusterManager on session lifecycle, calls `MarkDirty()` on twin add/delete
- `AddRelationshipTool`: Auto-expands clusters when dragging cable nearby via `FindClosestClusterByScreenProximity()`
