# Working on motor

motor is a hand-written C++20 engine. Follow the author's [AI policy](README.md#ai-usage).
Discuss technical choices, investigate bugs and help with documentation. Do not
implement new production features. For bugs, explain the cause and propose a
minimal fix first. Edit engine code only on explicit request.

## Getting oriented

- Confirm the checkout, branch and local changes with `git status -sb`.
  motor may be a submodule in several independent worktrees. Never assume
  that another suite has the same revision or that its build tests this code.
- Read [the handoff](HANDOFF.md) when resuming work. Check it against the
  current diff; a previous session's conclusions may be out of date.
- Use [architecture](docs/architecture.md) to locate the relevant code.
  Read the implementation and one caller before proposing a change.
- Consult [build and verification](docs/build.md) before running tests,
  [conventions](docs/conventions.md) before edits and
  [decisions](docs/decisions.md) before revisiting design choices.

## Finishing

Report what was verified, what remains uncertain and the next useful check.
On a handoff request, replace the working notes in HANDOFF.md with the current
state. Keep lasting rationale in docs/decisions.md only after confirmation
by the author. Do not record secrets, private conversations or machine paths.
