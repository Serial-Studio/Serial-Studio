---
name: ss-premortem
description: >-
  Blind pre-mortem review for Serial Studio. Use when asked for a "pre-mortem", "what will
  break", "adversarial review", "red team this diff", or before handing off a change on the
  hotpath, licensing, API auth or a driver. Three blind read-only agents each write an artifact
  from the future (the incident report, the revert commit, the failing test) for a change they
  are told already failed; a fourth agent tries to refute every prediction; only what survives
  and is then decided by a compiler, test or runtime check is reported as a finding. Never
  modifies code.
argument-hint: "[git range | paths]"
allowed-tools: Bash(git diff:*), Bash(python scripts/syntax-check.py:*), Bash(python scripts/code-verify.py:*), Read, Grep, Glob, Agent
---

# Serial Studio — /ss-premortem

A review asks a model for an opinion, and an opinion comes back polite, hedged and anchored on
whatever the brief said the change was for. This skill asks for a prediction instead: the
change has already failed, write the document that records how. Predicting a specific failure
commits the agent to a mechanism that can be traced and checked, which an "are there any
issues?" pass never has to do. The price is false positives, so nothing a predictor writes is a
finding until a refuter has failed to kill it and a ground-truth check has decided it.

It complements [[qt-cpp-review]] and [[qt-qml-review]] (rule-driven, six named missions); it
does not replace them. This skill is **read-only**: it reports, it never edits.

Cost: four subagents per run. Use it on changes where a silent failure is expensive, not on
every edit.

## Procedure

1. **Fix the scope.** Uncommitted work: `git diff` plus `git diff --cached`. A commit or range:
   `git diff A..B`. Use `git diff`, never `git show` or `git log`: the commit message is the
   author's intent, and intent is what the agents must not see. Paths with no diff: the files
   themselves.

2. **Seal your own prediction.** Before launching anything, write one sentence in chat: the
   failure you would bet on for this change, and the line it starts at. Do not pass it to any
   agent. It is the control: step 6 reports whether a blind agent reached it independently
   (`doc/claude/j-space.md`, verbalize to load).

3. **Launch the three predictors in parallel**, one `Agent` call each in a single message,
   read-only general-purpose subagents. Each gets the **Blind brief** below, its one lens, and
   the diff or file list. Nothing else.

4. **Launch one refuter** with every prediction's Mechanism section (not the narrative around
   it) and the **Refuter brief**. It has not seen the predictors' reasoning and is told that
   most predictions are wrong.

5. **Decide the survivors with ground truth.** For each prediction the refuter could not kill,
   name the cheapest check that settles it and run it if it is sanctioned here:
   `scripts/syntax-check.py`, an existing ctest binary in a build dir, `pytest tests/scripts/`,
   a probe of a running app on `localhost:7777`, or a throwaway Node/Python sim in the
   scratchpad. Never configure, compile or launch the app. A survivor with no check you can run
   stays "standing", with the deciding check named for the maintainer.

6. **Report** in the Output format. Say plainly when nothing survived; do not promote a
   standing prediction to fill the report.

## Blind brief (pass verbatim, then the lens)

> You are investigating a change to Serial Studio (Qt 6 / C++20 telemetry dashboard) that
> shipped and was later found to be defective. You have the diff and read access to the
> repository. You do not know who wrote it or what it was meant to do, and you must not look:
> do not run `git log`, `git show` or `git blame`, and do not read anything under
> `doc/claude/specs/`. Work only from what the code does.
>
> Write the artifact your lens names. Then add a `Mechanism` section: the numbered chain of
> steps from the changed line to the visible failure, each step with a `file:line` you read.
> If a step is a guess you could not trace, mark that step `UNTRACED`. Commit to the single
> most likely failure; a list of possible concerns is not an answer. Do not edit or write any
> file. Report only the artifact and its `Mechanism`.

**Lens 1, the incident report.** Six months from now a user files a bug against this change.
Write the report: their hardware and project, the data they were receiving, what they saw, and
the root cause the maintainer found. Look at runtime behavior under real traffic: high rates,
disconnects mid-frame, malformed or truncated input, a second device, a long session.

**Lens 2, the revert commit.** The maintainer reverts this change. Write the commit subject and
body: what existing behavior regressed and who depended on it. Look at what the change's
callers, QML bindings, API commands, saved projects and other threads assumed before it.

**Lens 3, the failing test.** Write the body of the one ctest or pytest that fails against this
change and passed before it, as text in your report. Look at boundaries: empty, zero, one,
maximum, wrapped, reordered, repeated, and the call made at the wrong moment in the lifecycle.

Keep the lenses disjoint and pass each one verbatim. Merging them, or adding a hint about where
you think the bug is, turns three independent samples into one.

## Refuter brief (pass verbatim, then the mechanisms)

> Below are predicted failure mechanisms for a change to Serial Studio, written by reviewers
> who were told the change is defective. Most of them are wrong. For each one, try to find the
> code that makes it impossible: a guard, a caller that never passes that value, a type, a
> thread-affinity rule, an existing test. Read the cited lines yourself; a citation is a claim,
> not evidence. Return one verdict per prediction: `REFUTED` with the `file:line` that blocks
> it, `STANDS` with the step you tried hardest to break, or `UNDECIDED` with what you could not
> read. Any mechanism with an `UNTRACED` step is `REFUTED` unless you can trace that step
> yourself. Keep each verdict to its evidence. Do not edit or write any file.

## Output format

```
## Pre-mortem: <scope>

Sealed prediction: <your step 2 sentence> -> <reached independently by lens N | not reached>

### Confirmed (decided by a check)
#### [P-NNN] <short title>
- File: `path/to/file.cpp:42`
- Lens: <incident | revert | test>
- Mechanism: <the traced chain, compressed>
- Decided by: <the check that was run and its output>
- Mitigation: <what to do, in prose>

### Standing (unrefuted, not yet decided)
#### [S-NNN] <short title>
- File / Lens / Mechanism: as above
- Deciding check: <what the maintainer would run to settle it>

### Refuted
- <title>: blocked by `path/to/file.cpp:17`
```

## Don't

- Tell an agent what the change is for, who wrote it, or what you suspect. An agent handed a
  hypothesis returns it confirmed.
- Report a predictor's narrative as a bug. The narrative is a sampling device; the traced
  mechanism and the check are the finding.
- Soften a confirmed finding, or pad a clean result. "Three predictions, all refuted" is a
  complete report.
- Add the predicted failing test to the tree from this skill. Quote it and offer it as its own
  pass.
