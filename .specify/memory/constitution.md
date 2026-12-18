<!--
Sync Impact Report
Version change: unratified scaffold → 1.0.0 (initial adoption)
Modified principles: none previously ratified
Added principles: I. Real-Time Performance, II. Host and Session Stability,
III. Musical Fidelity, IV. Test-Driven Development, V. Automated Validation
Added sections: Performance and Compatibility Criteria, Development and Release Workflow,
Governance
Removed sections: none
Deferred items: none
-->

# Cumulus Constitution

Cumulus brings the musical character of Mutable Instruments Clouds to a VST plug-in
for professional recording, live performance and mixing.

## Core Principles

### I. Real-Time Performance

The audio callback and everything it calls MUST perform bounded work using preallocated
memory. Allocation, deallocation, blocking locks, waits, file or network access, logging
and lazy initialization are prohibited on the audio thread. Communication with the host
and editor MUST have bounded costs and a tested fallback for overload. A stalled editor
MUST never stall audio. A single late block can interrupt a performance even when average
CPU usage is low.

### II. Host and Session Stability

The plug-in MUST handle supported block and sample-rate changes, rapid automation, bypass,
transport changes, repeated initialization and multiple instances without crashes, hangs,
non-finite output or interference between instances. Invalid state MUST be rejected safely.
Released parameter identifiers, automation mappings and saved sounds MUST remain usable.
State changes MUST include automated recall tests against prior releases and migration tests
when the format changes. A musician MUST be able to reopen a session and recover its sound.

### III. Musical Fidelity

Each audible feature MUST define its intended relationship to Clouds, including deliberate
departures and their musical purpose. Tests MUST exercise the sound over time, including
control sweeps and transitions such as entering freeze, changing grain density and releasing
feedback tails where applicable. Specify acceptable gain, timing, pitch, stereo or decay
behavior for each relevant case. Preserve intentional texture while detecting unintended
clicks, level jumps and runaway feedback.

Use repeatable renders of transients, sustained tones and musical passages. Randomized
processing MUST support reproducible test seeds and checks across multiple seeds.
When metrics cannot settle a musical judgment, provide short, aligned, loudness-matched
comparisons and a specific listening question. Retain the original levels for gain checks.

### IV. Test-Driven Development

For each behavior change, write the smallest automated test that demonstrates the missing
behavior or reproduces the defect. Run it and confirm it fails for the intended reason
before changing production code. Implement the minimum change to pass, then refactor with
the suite green. Keep regression cases. DSP tests MUST run without a graphical host.
Host-facing behavior MUST also be tested through the built plug-in so integration faults
cannot hide behind passing DSP tests.

### V. Automated Validation

One documented, noninteractive command MUST prepare fixtures, build, run the selected
checks and return a failing status for failed or missing required checks. Local and
continuous integration runs MUST use the same checks. Generate a concise summary and
machine-readable results with the revision, environment, settings, seeds, measured values,
limits and a command to reproduce each failure. Preserve relevant failure audio and logs.

Routine validation MUST require no manual host setup, repeated listening, screenshot
collection or transcription. Any proposed manual check MUST identify the question that
automation cannot answer, automate preparation and comparison, and specify what changes
would invalidate the result. Reuse evidence while its inputs remain unchanged.

## Performance and Compatibility Criteria

Before implementation, each plan MUST identify the affected support matrix and set numeric
limits for callback time, memory, reported latency and acceptable regression against a
versioned baseline. Record the reference hardware, build configuration, sample rates,
block sizes, channel layouts, instance counts, workload and run duration. Include the
smallest supported block and demanding combinations of processing and automation.

For each nonempty real-time block, the deadline is its frame count divided by sample rate.
The callback budget MUST reserve explicit headroom for the host and other processors.
Automated benchmarks on designated hardware MUST report the 99th percentile, maximum,
deadline misses and memory growth. Qualification requires zero observed deadline misses,
compliance with the declared limits and agreement between measured and reported latency.
Measure offline rendering separately. Baseline or tolerance changes MUST include evidence
and review of the difference before adoption.

## Development and Release Workflow

- **Planning** — Map each acceptance criterion to a test, fixture and pass condition.
  Order test tasks before their implementation tasks. Identify any listening question.
- **Every change** — Run fast regression tests, audio-thread safety checks and relevant
  plug-in smoke tests. Attach generated results to review. Block merging on failures.
- **Scheduled and release runs** — Automate the full supported matrix, plug-in validation,
  session recall, repeated load and unload, extended stress runs, memory and thread
  diagnostics, audio comparisons and performance benchmarks. Run timing checks separately
  from instrumented diagnostics.
- **Release** — Require passing evidence for the candidate build on every supported target.
  Resolve outstanding listening questions and document intentional sonic differences.
  Missing results, unexplained regressions and intermittent failures block release.
  A passing retry alone does not resolve a failure.

## Governance

This constitution takes precedence over conflicting project guidance. Plans and change
reviews MUST check each applicable principle and link to its evidence. Reviewers MUST
record why any principle is inapplicable. The release owner MUST verify the candidate's
results against the declared support matrix.

Amendments require a written rationale, an impact assessment covering existing sessions,
tests and workflows, a migration plan where needed, and project maintainer approval.
Record the new version and amendment date on adoption. Increment the major version for
incompatible changes or removal of obligations, the minor version for new principles or
materially expanded guidance, and the patch version for clarifications without a change
in meaning.

**Version**: 1.0.0 | **Ratified**: 2026-12-16 | **Last Amended**: 2026-12-16
