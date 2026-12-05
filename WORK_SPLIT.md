# Suggested two-person work split

Fill in the two names in the [README](README.md#suggested-work-split). A and B below refer to those entries. Points estimate implementation, validation and review effort; this is a proposed allocation, not a historical contribution record.

| Owner | Work package | Deliverable | Effort points |
|---|---|---|---:|
| A | Geometry and BVH construction | Compact geometry snapshot, conservative bounds, longest-axis median split and leaf layout | 18 |
| A | Renderer integration and cache lifetime | Snapshot preparation/reuse, invalidation, task capture and mutation-safety checks | 18 |
| A | Correctness validation | Reference/oracle comparisons, boundary/numeric cases and mutation regression checks | 10 |
| A | Source documentation and peer review | Explain implementation decisions and review the scene/benchmark controls | 4 |
| B | Query and output compatibility | Traversal, paired-view handling, conservative candidates, scene-order restoration and fallbacks | 18 |
| B | Demo scene and workloads | Decal wall layout, camera route, lifecycle workloads, overview and close-ups | 14 |
| B | Performance experiments and analysis | Matched settings, repeated runs, CPU/FPS aggregation, scalability plots and limitations | 12 |
| B | Presentation and release | Real-time capture, concise README, static showcase and GitHub Pages; review tree/cache changes | 6 |
| **A total** | | | **50** |
| **B total** | | | **50** |

Both members implement core code and review each other's work. Review time is included above. Rebalance tasks if integration or validation takes longer than expected.

Shared acceptance: equivalent visibility and ordering, traceable measurements, disclosed limitations, readable code, and a working presentation. The approximate target is **50% / 50%**, rather than equal line counts.
