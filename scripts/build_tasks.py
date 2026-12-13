import re, sys, collections

sys.path.insert(0, sys.argv[1])
from tasks_data import MODULES, SLICES, TASKS, DEFERRED, WITHDRAWN_NOTE, RISKS

spec = open(sys.argv[2], encoding="utf-8").read()
contracts = open(sys.argv[3], encoding="utf-8").read()
out_path = sys.argv[4]

body = spec.split("## 8. Traceability Matrix")[0]
req_rows = re.findall(r"^\| ((?:UBI|EVT|STA|UNW|CPX|EDG|NFR)-\d{3}) \|(.*)\| (PLAN|WITHDRAWN|IMPL) \|$", body, re.M)
req_status = {r: s for r, _, s in req_rows}
order_key = lambda r: (["UBI", "EVT", "STA", "UNW", "CPX", "EDG", "NFR"].index(r[:3]), int(r[4:]))
all_reqs = sorted(req_status, key=order_key)

errors = []
tasks = {t["id"]: t for t in TASKS}
if len(tasks) != len(TASKS):
    errors.append("duplicate task IDs")

# Slice order and dependency direction
position = {}
for i, (sid, _, _, tids) in enumerate(SLICES):
    for tid in tids:
        if tid in position:
            errors.append(f"{tid} in two slices")
        position[tid] = (i, tids.index(tid))
for tid in tasks:
    if tid not in position:
        errors.append(f"{tid} not in any slice")
for t in TASKS:
    for d in t["deps"]:
        if d not in tasks:
            errors.append(f"{t['id']} depends on unknown {d}")
        elif position[d] >= position[t["id"]]:
            errors.append(f"{t['id']} depends on later task {d}")

# Contract references must exist in contracts.md
def contract_exists(ref):
    if ref.startswith("§"):
        return re.search(r"^#+ " + re.escape(ref[1:]) + r"[ .]", contracts, re.M) is not None
    if re.fullmatch(r"API-\d{2}", ref):
        return ref in contracts
    if re.fullmatch(r"(F|R|X)\d+", ref):
        return re.search(r"\| " + ref + r" \|", contracts) is not None or ("#### " + ref) in contracts
    if re.fullmatch(r"MIG-\d{3}", ref):
        return ("| " + ref + " |") in contracts
    return False

for t in TASKS:
    for c in t["contracts"]:
        if not contract_exists(c):
            errors.append(f"{t['id']} cites missing contract {c}")

# Tests: unique IDs, valid requirement references, coverage
test_index = {}
req_tests = collections.defaultdict(list)
req_tasks = collections.defaultdict(set)
req_contracts = collections.defaultdict(set)
for t in TASKS:
    seen = set()
    for n, kind, desc, reqs in t["tests"]:
        tid = f"TST-{t['id'][1:]}.{n}"
        if n in seen:
            errors.append(f"duplicate test number {tid}")
        seen.add(n)
        if kind not in "UPIQSLM":
            errors.append(f"{tid} has bad kind {kind}")
        test_index[tid] = (t, kind, desc, reqs)
        for r in reqs:
            if r not in req_status:
                errors.append(f"{tid} cites unknown requirement {r}")
                continue
            if req_status[r] == "WITHDRAWN":
                errors.append(f"{tid} cites withdrawn {r}")
            req_tests[r].append(tid)
            req_tasks[r].add(t["id"])
            req_contracts[r].update(t["contracts"])

in_scope = [r for r in all_reqs if req_status[r] != "WITHDRAWN" and r not in DEFERRED]
uncovered = [r for r in in_scope if r not in req_tests]
if uncovered:
    errors.append("uncovered requirements: " + ", ".join(uncovered))
for r in WITHDRAWN_NOTE:
    if req_status.get(r) != "WITHDRAWN":
        errors.append(f"{r} listed as withdrawn but spec says {req_status.get(r)}")
for r in DEFERRED:
    if r not in req_status:
        errors.append(f"deferred {r} not in spec")
for r in [r for r in all_reqs if req_status[r] == "WITHDRAWN"]:
    if r not in WITHDRAWN_NOTE:
        errors.append(f"withdrawn {r} has no note")
for _, _, _, _, task in RISKS:
    if task not in tasks:
        errors.append(f"risk cites unknown task {task}")
for tid in ("TST-06.8", "TST-08.1", "TST-54.2", "TST-12.2", "TST-34.5", "TST-20.5", "TST-58.3"):
    if tid not in test_index:
        errors.append(f"risk text cites missing test {tid}")

if errors:
    print("\n".join(errors))
    sys.exit(1)

KIND = {"U": "Unit", "P": "Property", "I": "Integration", "Q": "QML harness", "S": "System (VM)", "L": "Lint/static", "M": "Manual/analysis"}

def ranges(ids):
    ids = sorted(set(ids), key=order_key)
    out, i = [], 0
    while i < len(ids):
        j = i
        while j + 1 < len(ids) and ids[j + 1][:3] == ids[i][:3] and int(ids[j + 1][4:]) == int(ids[j][4:]) + 1:
            j += 1
        out.append(ids[i] if j - i < 2 else f"{ids[i]}–{ids[j]}")
        i = j + 1
    return ", ".join(out)

def tsort(ids):
    return sorted(ids, key=lambda x: (int(x.split("-")[1].split(".")[0]), int(x.split(".")[1])))

L = []
w = L.append
w("# Implementation Tasks: Test-First Sequencing")
w("")
w("> Inputs: `project.md`, `spec.md`, `contracts.md` (28 Nov 2026).")
w(f"> {len(TASKS)} tasks in {len(SLICES)} vertical slices; {len(test_index)} tests; {len(in_scope)} in-scope requirements, each covered by at least one test.")
w("> Generated from structured data and checked for coverage, dependency order and contract references before writing.")
w("")
w("---")
w("")
w("## 1. Work breakdown by module")
w("")
w("| Module | Name | Files and scope | Tasks |")
w("|---|---|---|---|")
for mid, name, scope in MODULES:
    tl = [t["id"] for t in TASKS if t["module"] == mid]
    w(f"| {mid} | {name} | {scope} | {', '.join(tl)} |")
w("")
w("All C++ lives in a flat `src/`, per Omarchy's app conventions. C++ owns logic and processes; QML owns layout and keys only. Every process, clock, path and network call goes through an injectable seam (T02), so unit tests never touch the real system.")
w("")
w("---")
w("")
w("## 2. Vertical slice build order")
w("")
w("Slices run in this order. Each slice ends in something demonstrable and is merged before the next begins. Tasks inside a slice may proceed in parallel where their dependencies allow.")
w("")
w("| Order | Slice | Tasks | Depends on slices | Exit demonstration |")
w("|---|---|---|---|---|")
slice_of = {tid: sid for sid, _, _, tids in SLICES for tid in tids}
for i, (sid, name, exit_demo, tids) in enumerate(SLICES):
    dep_slices = sorted({slice_of[d] for tid in tids for d in tasks[tid]["deps"] if slice_of[d] != sid})
    w(f"| {i} | **{sid}** {name} | {', '.join(tids)} | {', '.join(dep_slices) or '—'} | {exit_demo} |")
w("")
w("**Why this order:**")
w("- **Risk first.** S01 proves the two unverified foundations, running steps inside `qmltermwidget` and surviving a GUI crash (UNW-007), before anything builds on them.")
w("- **The first user-visible slice is read-only** (S02, `aisle search` on the command line), so the catalogue can be reviewed without any system changes.")
w("- **Repo before AUR.** S03–S06 deliver a complete store for repository packages; the AUR work (S07–S11) adds a source without changing the transaction path.")
w("- **Verification last but continuous.** S16's audits need the packaged app, but every earlier task already has its own tests.")
w("")
w("**Task dependency graph** (each task lists its prerequisites; none points forward in the order above):")
w("")
w("| Task | Depends on |")
w("|---|---|")
for sid, _, _, tids in SLICES:
    for tid in tids:
        w(f"| {tid} | {', '.join(tasks[tid]['deps']) or '—'} |")
w("")
w("---")
w("")
w("## 3. Task-level Definition of Done")
w("")
w("### 3.1 Applies to every task")
w("")
w("A task is done only when all of these hold:")
w("")
w("1. **Tests came first.** Every U, P, I, Q and L test listed for the task in §4 was committed in a commit that contains no implementation, and CI on that commit shows each of them failing (§4.1).")
w("2. **Everything is green.** `bin/test` passes offscreen with zero failures and zero skipped tests, and with no new compiler or QML warnings (`QT_FORCE_STDERR_LOGGING=1`).")
w("3. **The task's specific outcome holds** (the \"Done when\" column below).")
w("4. **Contracts match.** Any behaviour that differs from `contracts.md` is fixed in code, or amended in `contracts.md` and `spec.md` in the same pull request.")
w("5. **Requirements move to `IMPL`.** In `spec.md`, each requirement whose every listed test now passes changes status from `PLAN` to `IMPL`.")
w("6. **Conventions hold.** Visible strings go through `qsTr`/`tr`; new shortcuts appear in the `?` overlay and the README table; comments explain why, in full sentences; commit messages are short and imperative.")
w("7. **The traceability check passes** (`scripts/build_tasks.py` regenerates this file with no errors).")
w("8. **Review.** One reviewer has approved the pull request against the checklist in §4.1.")
w("")
w("### 3.2 Task-specific completion")
w("")
w("| Task | Title | Module | Slice | Contracts | Done when |")
w("|---|---|---|---|---|---|")
for t in TASKS:
    w(f"| {t['id']} | {t['title']} | {t['module']} | {slice_of[t['id']]} | {', '.join(t['contracts'])} | {t['done']} |")
w("")
w("---")
w("")
w("## 4. Test-First directives")
w("")
w("### 4.1 Rules (every task)")
w("")
w("1. **Red before green.** Each task pull request has at least two commits. Commit 1 adds the task’s U, P, I, Q and L tests from §4.3, plus stubs (declarations returning a default or `Q_UNIMPLEMENTED()` failure) so the tests compile. CI's `red` job checks out commit 1 and requires exactly those tests to **fail**. The green job requires each of them to pass.")
w("2. **No implementation before its test.** Commit 1 may not contain implementation logic. Later commits may not change a listed test's assertions without a reviewer-approved note explaining why.")
w("3. **Names carry IDs.** Qt Test functions are named `tst_<test id>_<description>`, e.g. `tst_TST_06_3_missingProgramExits127()`, so CI results map to this file automatically.")
w("4. **Property tests.** They use a seeded `QRandomGenerator`, run the stated case count (default 10 000), and print the seed and the minimal failing input on failure. CI uses a fixed seed; a nightly job uses a random one and files any failing seed as a regression test.")
w("5. **No real system in unit tests.** U, P and most I tests use `TempHome`, `ManualClock`, `FakeProcessRunner` and `FakeHttpServer`. Only S tests touch a real Omarchy system, and only in a disposable VM.")
w("6. **Bugs follow Prove-It.** A bug fix starts with a failing test reproducing it, added to the owning task's list with the next free number.")
w("7. **Static and manual checks count.** L tests run in `bin/test`. M items are recorded as signed-off checklists in the pull request and block merge like failing tests.")
w("8. **Reviewer checklist.** The automated task tests were red on commit 1; each test asserts the behaviour its requirement states, including boundaries; no test depends on wall-clock time, network or test order; `bin/test` is green.")
w("")
w("### 4.2 Test kinds")
w("")
w("| Kind | Meaning | Runs in |")
w("|---|---|---|")
w("| U | Unit: one class or function with fakes | `bin/test` |")
w("| P | Property: generated inputs, stated invariant, seeded | `bin/test` |")
w("| I | Integration: real processes and files inside `TempHome`, fake network | `bin/test` |")
w("| Q | QML harness: loads `qrc:/Main.qml` (or a component) offscreen, drives keys, inspects state and `grabWindow()` | `bin/test` |")
w("| L | Lint/static: source or package inspection script | `bin/test` |")
w("| S | System: disposable Omarchy 4.x VM with command shims and egress logging | release pipeline |")
w("| M | Manual or analysis: signed-off checklist or study | pull request |")
w("")
w("### 4.3 Tests to write before each task's implementation")
w("")
for sid, name, _, tids in SLICES:
    w(f"#### {sid} {name}")
    w("")
    for tid in tids:
        t = tasks[tid]
        w(f"**{tid} {t['title']}**")
        w("")
        w("| Test | Kind | Must assert | Requirements |")
        w("|---|---|---|---|")
        for n, kind, desc, reqs in t["tests"]:
            w(f"| TST-{tid[1:]}.{n} | {kind} | {desc} | {', '.join(reqs) or '— (enabler)'} |")
        w("")
w("---")
w("")
w("## 5. Traceability mapping (REQ → CONTRACT → TASK → TEST)")
w("")
w("Contract references are those cited by the tasks that implement the requirement. A requirement moves to `IMPL` when all of its tests pass.")
w("")
w("| Requirement | Contract | Task | Test |")
w("|---|---|---|---|")
for r in all_reqs:
    if req_status[r] == "WITHDRAWN":
        w(f"| {r} | — | — | Withdrawn: {WITHDRAWN_NOTE[r]} |")
    elif r in DEFERRED:
        w(f"| {r} | — | — | Deferred: {DEFERRED[r]} |")
    else:
        cons = sorted(req_contracts[r], key=lambda c: (c[0] != "A", c))
        w(f"| {r} | {', '.join(cons)} | {', '.join(sorted(req_tasks[r]))} | {', '.join(tsort(req_tests[r]))} |")
w("")
w("**Coverage summary:**")
w("")
w("| Measure | Count |")
w("|---|---|")
w(f"| Requirements in `spec.md` | {len(all_reqs)} |")
w(f"| In scope for v1 | {len(in_scope)} |")
w(f"| In scope and covered by ≥ 1 test | {len([r for r in in_scope if r in req_tests])} |")
w(f"| Withdrawn | {len(WITHDRAWN_NOTE)} |")
w(f"| Deferred (Later) | {len(DEFERRED)} |")
kinds = collections.Counter(k for (_, k, _, _) in test_index.values())
w(f"| Tests | {len(test_index)} ({', '.join(f'{KIND[k]} {kinds[k]}' for k in 'UPIQLSM' if kinds[k])}) |")
w("")
w("---")
w("")
w("## 6. Blocking risks and unresolved assumptions")
w("")
w("| ID | Risk or assumption | Why it matters | Mitigation and decision point | Owning task |")
w("|---|---|---|---|---|")
for rid, title, why, mit, task in RISKS:
    w(f"| {rid} | {title} | {why} | {mit} | {task} |")
w("")

open(out_path, "w", encoding="utf-8").write("\n".join(L))
print(f"ok: {len(TASKS)} tasks, {len(test_index)} tests, {len(in_scope)} in-scope requirements covered")
