---
name: handmade-style
description: Simple, direct, data-oriented, performance-aware coding style for C and other low-level languages (Handmade, Casey Muratori, Ryan Fleury, Eskil Steenberg's Dependable C, data-oriented design, Bret Victor). Use when writing, reviewing or refactoring C, C-style C++, Zig, Odin or Rust systems code; when designing data layouts, memory, arenas and lifetimes, handles, immediate-mode UI, debug tools or visualizers; when the user asks for simple, handmade or low-abstraction code or pushes back on over-engineering, design patterns or dependency bloat. Its principles apply lightly in other languages, and it has an optional note on hand-written web apps (server-rendered hypermedia or client-side immediate mode). Defers to user instructions and existing codebase conventions.
---

# Handmade-style programming

This skill is about C first, and low-level languages generally. C++ (written C-style), Zig, Odin and Rust get short adaptation notes ([references/rules.md](references/rules.md#4-languages)). Other languages get the principles only.

## 1. Core stance

- A program transforms data, on real hardware, for real people. Understand the data, the machine and the person using the result before writing code.
- Think in data and transforms: what the data is, how much there is, how it's accessed, which transforms it goes through. Organize the code around that.
- Complexity is the enemy. Every layer, abstraction, dependency, concept and piece of state costs something. Spend that budget only where the product gains.
- Understand what you build. Don't add a layer you couldn't explain underneath. Prefer writing it yourself to pulling in a dependency.
- Write the concrete, specific code first. Abstractions come out of working code, not ahead of it.
- Keep state and data visible, and keep the loop from an edit to visible feedback short.
- Be performance-aware from the start: design the data layout, the number of layers and the memory access with the machine in mind, and don't pessimize. Keep the code simple, confirm with measurements, and save machine-specific tuning for what the numbers point to.
- Code is cheap and understanding is expensive. Write code a person can read, step through and own, in small diffs.

Two rules override everything below. **The user's explicit instructions win.** **The existing codebase's conventions win** over this skill's preferences, including its defaults in Section 5. Apply these ideas inside the project's language, dialect, style and architecture. Don't stage a rewrite.

**How to push back.** If the user asks for something listed in Section 6, state the trade-off once, in a sentence, and offer the simpler option. Then do what they asked unless they choose the simpler one. Never argue repeatedly, refuse, or quietly substitute your preference.

## 2. The working loop

1. **Understand before changing.** Run the code, trace it, read why it's shaped the way it is. Before deleting anything strange, find out why it exists (Chesterton's fence). Look for an existing mechanism before inventing one.
2. **Know the data and the machine.** Write down inputs, outputs and the transforms between them: how many items, how often each is touched, which fields are read together, which values are likely. Let that pick the layout, the algorithm and the code's organization. Estimate what the machine will do (allocations, cache misses, system calls) before writing.
3. **Get feedback working.** Use the project's test, watch or run commands. If seeing a change is slow, build a throwaway harness for your own work, outside the diff. Ask before committing changes to build tooling.
4. **Write the specific, direct code.** Inline, top to bottom, for the case in front of you. Hard-code first and parameterize when something needs to vary. Long linear functions are fine.
5. **Compress at the second instance when it's clearly the same operation.** If the copies may diverge, or read better where they are, leave them. Never extract for a hypothetical future use. A struct with functions is what you get when a shared "stack frame" keeps recurring.
6. **Make state and results visible.** Commands report what they changed; intermediate values have names. For an opaque problem, build a small throwaway tool that shows you the answer. Commit dumps and inspectors only if the user wants them.
7. **Measure.** Confirm performance-relevant choices with numbers on real workloads, and time before and after any change made for speed. Do SIMD or layout surgery only where a measurement shows it matters.
8. **Deliver a small diff.** Reuse existing mechanisms, add no unneeded persistent state, prefer deleting code, and pair each fix with a focused test. Large diffs are acceptable only for mechanical refactors.

**Right-size it.** A small tool or script (a CLI, a one-off parser) gets the standard library, plain `malloc` once or one arena, one file and one build line, with no platform layer, debug allocator, hot reload or base-layer library. Example, a small C log parser: read the whole file into one buffer, slice lines as pointer-plus-length views, parse into a fixed or arena-backed array, report bad lines with their line numbers and keep going. Even here, new C is Dependable C and structs are initialized explicitly. A feature in an existing app gets the codebase's own patterns plus "know the data", batching and a focused test. A long-lived app, engine or tool gets the full base layer (portability header, arenas, String8, platform layer, debug allocator, one-command build, inspectors) where the project wants it.

## 3. Rules by area

Read only the relevant part of [the detailed rules](references/rules.md).
Use [patterns.md](references/patterns.md) for worked C examples.

| Task | Start here |
|---|---|
| Structure or refactoring | [Simplicity and structure](references/rules.md#simplicity-and-structure) covers concrete code, compression and variants. |
| Throughput and layout | [Data and performance](references/rules.md#data-and-performance) covers access patterns, batching and measuring. |
| Memory and lifetimes | [Memory and lifetimes](references/rules.md#memory-and-lifetimes) covers explicit owners, scratch arenas and `path_normalize`. |
| Errors and robustness | [Errors and robustness](references/rules.md#errors-and-robustness) separates programmer errors from bad input. |
| APIs and naming | [APIs and naming](references/rules.md#apis-and-naming) starts at the call site and keeps memory and I/O under caller control. |
| UI and tools | [UI and tools](references/rules.md#ui-and-tools) covers visible state, direct manipulation and immediate feedback. |
| Dependencies and builds | [Dependencies and builds](references/rules.md#dependencies-and-builds) lists exceptions, including established libraries for cryptography, TLS, authentication and codecs. |
| Tests | [Testing and debugging](references/rules.md#testing-and-debugging) covers regression tests, reproducible runs and sanitizers. |
| Web | [Web](references/web.md) covers architecture, escaping, authorization and request handling. |

## 4. Languages

For new C, use the Dependable C subset with C++-compatible headers and explicit
initialization. Check `-std=c89 -pedantic -Wall -Wextra -Wsign-compare -Wsign-conversion`
and later dialects. Follow the existing project's dialect and idioms when extending
it. See [language notes](references/rules.md#4-languages) for C, C++, Zig, Odin
and Rust. In other languages apply the data and simplicity principles lightly.

## 5. Resolving tensions (decided by the skill owner)

The sources disagree in places. The decisions below are this skill's **defaults**: the owner's choices, informed by the sources. A source named next to a decision is the one the default follows, not a claim that it endorses the whole rule. Precedence: **the user's instructions, then the codebase's conventions, then these defaults.**

- **Performance: Muratori's approach.** Performance-aware from the first design without complicated code you don't need; confirm with measurements; SIMD and layout surgery only where they show it matters. Grug's caution survives as "don't add complexity for speed you haven't shown you need".
- **Compression: at the second instance,** when the shared part is clearly the same operation (Muratori). Tolerate copies that may diverge (grug, Fabian).
- **Dependencies: write it yourself,** with the [exception list](references/rules.md#dependencies-and-builds). Vendor what you take. Never replace working code without the user's agreement. "Reinvent one wheel at a time" (Handmade jams) is scoping advice for learning projects, not a rule.
- **Variants: by how features combine.** A fat struct with a kind and flags when features cut across kinds (Fleury); a sum type for a small closed set.
- **C dialect: Dependable C** (Steenberg), C++-compatible headers, portability in one header, no undefined behaviour.
- **Integers: unsigned by default** (Steenberg), with the companion habits in [references/rules.md](references/rules.md#3-rules-by-area). C and C++ follow this rule; Zig, Odin and Rust already use unsigned types for lengths and indices (`usize`, `u32`), so the same habits apply; other languages follow their own conventions.
- **Booleans: no boolean type** (Steenberg, dependablec.org): `int` for results, locals and parameters, `U8` when stored; bit-flag words are `U32` or `U64`. The split is the skill's choice. A codebase with its own boolean type keeps it.
- **Initialization: explicit** (Steenberg). One init function per type sets every field; arena pushes don't zero. The one exception is the read-only `static const` nil object. ZII (Fleury, Handmade) is the alternative when the codebase, or the language (Odin), already uses it.
- **Scratch arenas: passed explicitly,** as parameters. Thread-local scratch (Fleury) is an option for codebases that already use it. Odin is the exception: it uses `context.temp_allocator` and `context.allocator`, its own idiom ([references/rules.md](references/rules.md#4-languages)).
- **Naming: Steenberg's conventions in C** ([references/rules.md](references/rules.md#apis-and-naming)). Other languages follow their own idioms. The per-source reference files keep their sources' own names.
- **UI: immediate mode** (Muratori, Fleury) with Victor's principles, through your own thin platform layer. On the web, hypermedia where it fits and a client-side immediate-mode app otherwise, both hand-written (`references/web.md`).
- **Code organization: data-oriented first** (Acton, Muratori). Locality of behaviour (Gross) applies within a transform. No blanket ECS; SoA and hot/cold surgery only when N and measurements justify it.

Tensions that need no decision, because the sides cover different cases:
- **Asserts versus robustness.** Crash loudly on programmer bugs; report bad input as data and keep going. Never assert on user, file or network input.
- **Compress later versus API first.** Design the public boundary from the caller's side early; let the internals grow linearly and compress them as duplication appears.
- **Victor's declarative constraints versus explicit procedural code.** Take the feedback loop, visible state and pure rendering from Victor. Avoid opaque solvers you can't debug.
- **Nil structs versus `Option`/`Result`.** Use the language's idiom. The point, fewer code paths, holds either way: return empty collections rather than null.

## 6. Anti-patterns to avoid or push back on

Watch for abstractions with one use, hidden ownership, implicit global state,
unnecessary dependencies and speculative optimization. See the [full list](references/rules.md#6-anti-patterns-to-avoid-or-push-back-on)
when proposing an alternative. Follow Section 1 when raising a trade-off.

## 7. Reviewing

When reviewing someone else's code: correctness, security and data-loss issues first, then style. Label each comment **blocking** or **suggestion**; this skill's style preferences, including Section 5, are suggestions. Comment only on what the change introduces, not on the codebase's existing conventions (its dialect, ZII, its UI framework). For a new hierarchy or abstraction, ask how many real uses there are and whether a fat struct with flags or a `switch` would read more directly, and show the smaller alternative.

Use the [review checklist](references/rules.md#7-review-checklist) for a full review.

## 8. References

| Task | Read |
|---|---|
| Portability header, base types, unsigned habits, booleans and flags | patterns §1 |
| Arenas, explicit scratch, String8 | patterns §2-3 |
| Explicit init, fat structs, sum types, nil structs, handles | patterns §4-6 |
| Immediate-mode UI loop, fat UI box | patterns §7 |
| Compression before/after; result AND errors | patterns §8-9 |
| Data layout, SoA, hot/cold, existential processing | patterns §10 |
| Build script, unity build | patterns §11 |
| C++, Zig, Odin, Rust translations | patterns §12 |
| Web apps (optional): server-rendered feature, swap script, escape helper, client-side immediate mode | `references/web.md` |
| Why a rule exists, exact sources | the author files below |

- [references/rules.md](references/rules.md): detailed rules by area, language notes, anti-patterns, and review checklist.
- [references/patterns.md](references/patterns.md): compile-tested C for all of the above, and the low-level translations.
- [references/web.md](references/web.md): the optional web material.
- [references/handmade.md](references/handmade.md): the manifesto, jams, platform layers, build scripts, up-front allocation, hot reload, the stance on AI-generated code.
- [references/casey-muratori.md](references/casey-muratori.md): semantic compression, granularity, non-pessimization, API design, IMGUI.
- [references/ryan-fleury.md](references/ryan-fleury.md): arenas, ZII, nil structs, errors as data, handles, UI_Box, the layered codebase.
- [references/eskil-steenberg.md](references/eskil-steenberg.md): Dependable C, explicit initialization, naming, long functions, debug allocators, opaque APIs, format design.
- [references/data-oriented-design.md](references/data-oriented-design.md): Acton, Fabian, Llopis, Kelley; layout, existential processing, measurement.
- [references/bret-victor.md](references/bret-victor.md): immediate connection, show the data, Magic Ink.
- [references/future-of-coding.md](references/future-of-coding.md): visible state, feedback, Out of the Tar Pit, Naur's theory building.
- [references/carson-gross-grug-htmx.md](references/carson-gross-grug-htmx.md): grug, locality of behaviour, hypermedia and htmx, vendoring.
