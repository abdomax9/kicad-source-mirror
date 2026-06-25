# Update Schematic from PCB (Reverse Sync)

This module implements the **reverse** of KiCad's normal "Update PCB from Schematic"
workflow: it reads the populated board and creates or updates the schematic.

It is intended for the case where a `.kicad_pcb` already contains footprints, pads,
nets and (possibly Altium-imported) library references, but the schematic is missing,
incomplete or out of sync.

> Menu: **Tools → Update Schematic from PCB (Reverse Sync)…**

---

## 1. Architecture

```
                 SCH_EDITOR_CONTROL::ReverseSyncFromPCB         (eeschema/tools)
                              │
              DIALOG_REVERSE_SYNC  (options)                    (eeschema/dialogs)
                              │
                   REVERSE_SYNC_ENGINE                          (eeschema/sch_reverse_sync)
              ┌───────────────┼───────────────────────────┐
   LoadFromPCB()         Run()                       Build*Report()
      │                    │
      │           ┌────────┼─────────────┐
  MAIL_PCB_       indexExisting   SYMBOL_RESOLVER       generateNetLabels
  GET_NETLIST     Symbols()       (library links →      (pad→pin→SCH_LABEL)
  (cross-frame)   (idempotency)    fallback)
                                        │
                              DIALOG_SYMBOL_CANDIDATE_SELECTOR (ambiguity)
```

* **`REVERSE_SYNC_ENGINE`** – orchestrates the whole operation and owns the single
  `SCH_COMMIT` so the run is one undoable action.
* **`SYMBOL_RESOLVER`** – indexes every loadable library symbol and resolves a footprint
  to a symbol following the strict priority order below. No GUI dependency.
* **`PCB_SCH_MATCHER`** – pure string-normalisation / matching helpers (unit-testable).
* **Dialogs** – options launcher, ambiguous-candidate selector, and a summary report.

The PCB is read through the **existing** `MAIL_PCB_GET_NETLIST` cross-frame channel
(`pcbnew/cross-probing.cpp`), the very same channel used today by back-annotation. The
payload is an s-expression (`pcb_netlist`) containing, per footprint: `ref`, `fpid`,
`value`, custom `fields` (MPN, Manufacturer, Datasheet, …) and per-pad nets. No new PCB
side code is required.

---

## 2. Symbol resolution priority

Heuristic guessing is **only** used after explicit links have failed:

1. **Session memory** – a choice the user already made this run for the same
   footprint/value/prefix/pad-count key.
2. **Explicit library Symbol→Footprint link** – any library symbol whose `Footprint`
   field or FP filter matches the footprint (tolerant, normalised matching).
3. **Candidate refinement** – when several symbols link to one footprint, they are scored
   by value / MPN / name / description / pin-count and ranked.
4. **Single strong candidate** → placed automatically.
5. **Multiple candidates** → `DIALOG_SYMBOL_CANDIDATE_SELECTOR` (with "apply to all" and
   "remember for session").
6. **Heuristic fallback** – prefix → generic `Device:*` / `Connector_Generic:*` /
   `TestPoint:TestPoint` … only if no link exists *and* fallback is enabled.

A single footprint (e.g. `SOIC-8`) may legitimately be referenced by many symbols
(`LM358`, `NE555`, …). The engine therefore never assumes "one footprint = one symbol":
it collects all linked symbols and refines.

---

## 3. UUID safety & idempotency

* Generated symbols always receive **fresh, valid `KIID`s** from KiCad's normal
  constructor. PCB UUIDs are **never** copied into schematic objects, and
  `const_cast<KIID&>` is **never** used.
* The PCB↔schematic relationship is stored in persistent **string fields** instead:
  `PCB_REF`, `PCB_FOOTPRINT`, `PCB_REVERSE_SYNC_KEY`, `PCB_SOURCE_BOARD`,
  `PCB_SYNC_VERSION` (hidden by default).
* Re-running detects existing symbols by `PCB_REF` (falling back to the reference
  designator) and **reuses** them instead of duplicating. This holds across
  save / close / reopen because the keys live in the saved schematic.

---

## 4. Files

| File | Purpose |
|------|---------|
| `sch_reverse_sync/reverse_sync_types.h` | Shared structs / field names / options |
| `sch_reverse_sync/pcb_sch_matcher.{h,cpp}` | Pure normalise / match helpers |
| `sch_reverse_sync/symbol_resolver.{h,cpp}` | Library-link & fallback resolution + scoring |
| `sch_reverse_sync/reverse_sync_engine.{h,cpp}` | Orchestration, parsing, creation, net labels, report |
| `dialogs/dialog_reverse_sync.{h,cpp}` | Options dialog + report dialog |
| `dialogs/dialog_symbol_candidate_selector.{h,cpp}` | Manual candidate picker |
| `tools/sch_editor_control.{h,cpp}` | `ReverseSyncFromPCB` handler + transition |
| `tools/sch_actions.{h,cpp}` | `SCH_ACTIONS::reverseSyncFromPcb` action |
| `menubar.cpp` | Tools-menu entry |
| `CMakeLists.txt` | Build registration |

---

## 5. Known limitations / future work

* **Multi-unit symbols**: the first version places a single unit per footprint and
  reports anything it could not map; full multi-unit reconstruction is a follow-up.
* **Bubble wiring** currently emits net **labels** at each pin (the safe, readable form);
  drawing short physical wire stubs is a planned enhancement.
* **Pin/pad mismatches** for ICs are reported rather than guessed; only non-polarised
  two-pin passives are allowed to swap pins.
* Power-net detection uses plain net labels rather than power symbols for safety.

See `TEST_PLAN.md` (repository root) for the validation matrix.
