# Update Schematic from PCB (Reverse Sync) — Implementation Summary

This document is the top-level deliverable summary. Detailed design lives in
`eeschema/sch_reverse_sync/README.md`; the validation matrix is in
`eeschema/sch_reverse_sync/TEST_PLAN.md`.

## 1. What was built

A native C++ feature inside Eeschema that reads the populated `.kicad_pcb` and creates
or updates the `.kicad_sch`:

> **Tools → Update Schematic from PCB (Reverse Sync)…**

It is the reverse of the existing "Update PCB from Schematic" flow and is aimed at boards
imported from Altium or reverse-engineered, where the schematic is missing/incomplete.

## 2. Architecture (see module README for the diagram)

* `SCH_EDITOR_CONTROL::ReverseSyncFromPCB` — tool entry point.
* `REVERSE_SYNC_ENGINE` — orchestration; one undoable `SCH_COMMIT`.
* `SYMBOL_RESOLVER` — library-link-first resolution with scoring + session cache.
* `PCB_SCH_MATCHER` — pure normalise/match helpers (unit tested).
* `DIALOG_REVERSE_SYNC` / `DIALOG_REVERSE_SYNC_REPORT` / `DIALOG_SYMBOL_CANDIDATE_SELECTOR`.

The board is read through the **existing** `MAIL_PCB_GET_NETLIST` cross-frame channel
(no new pcbnew code), exactly as today's back-annotation does.

## 3. Files added

```
eeschema/sch_reverse_sync/reverse_sync_types.h
eeschema/sch_reverse_sync/pcb_sch_matcher.h
eeschema/sch_reverse_sync/pcb_sch_matcher.cpp
eeschema/sch_reverse_sync/symbol_resolver.h
eeschema/sch_reverse_sync/symbol_resolver.cpp
eeschema/sch_reverse_sync/reverse_sync_engine.h
eeschema/sch_reverse_sync/reverse_sync_engine.cpp
eeschema/sch_reverse_sync/README.md
eeschema/sch_reverse_sync/TEST_PLAN.md
eeschema/dialogs/dialog_reverse_sync.h
eeschema/dialogs/dialog_reverse_sync.cpp
eeschema/dialogs/dialog_symbol_candidate_selector.h
eeschema/dialogs/dialog_symbol_candidate_selector.cpp
qa/tests/eeschema/test_reverse_sync_matcher.cpp
```

## 4. Files modified

```
eeschema/tools/sch_actions.h        + SCH_ACTIONS::reverseSyncFromPcb
eeschema/tools/sch_actions.cpp      + action definition
eeschema/tools/sch_editor_control.h + ReverseSyncFromPCB declaration
eeschema/tools/sch_editor_control.cpp + handler + transition + includes
eeschema/menubar.cpp                + Tools-menu entry
eeschema/CMakeLists.txt             + new sources
qa/tests/eeschema/CMakeLists.txt    + new test
```

## 5. Key guarantees

* **Library links first**: explicit Symbol→Footprint links beat all heuristics; fallback
  only runs after links fail and only when enabled.
* **Idempotent**: existing symbols detected by persistent `PCB_REF` field (or reference);
  re-runs reuse them, never duplicate — across save/reopen too.
* **UUID-safe**: every generated object gets a fresh `KIID`; no PCB UUID is ever copied
  into a schematic object; `const_cast<KIID&>` is never used.
* **Undoable**: the entire run is one `SCH_COMMIT` push.
* **Robust**: unreadable libraries / missing nicknames / parse errors are reported, never
  crash; other components continue.

## 6. Build

Standard KiCad build; the new sources are registered in CMake:

```
cmake -B build -S . -DCMAKE_BUILD_TYPE=Release
cmake --build build --target eeschema
cmake --build build --target qa_eeschema     # unit tests
./build/qa/tests/eeschema/qa_eeschema --run_test=ReverseSyncMatcher
```

## 7. Compilation status

The pure matching/normalisation algorithm was extracted and compiled/executed
stand-alone (`g++ -std=c++17`) and all logic assertions pass. The KiCad-integrated code
was written strictly against verified existing APIs (SCH_SYMBOL/SCH_FIELD/SCH_LABEL,
SYMBOL_LIBRARY_ADAPTER, PROJECT_SCH, KIWAY ExpressMail, SCH_COMMIT) following the exact
patterns used by `tools/backannotate.cpp` and `tools/sch_drawing_tools.cpp`. A full KiCad
toolchain (wxWidgets/Boost/OCC) is required to produce the final binary; the sandbox used
for development does not ship that toolchain, so the final link must be done in a KiCad
build environment.

## 8. Known limitations

See `eeschema/sch_reverse_sync/README.md` §5 — single-unit placement first, net labels
(not yet physical wire stubs), conservative IC pin handling, plain labels for power nets.
