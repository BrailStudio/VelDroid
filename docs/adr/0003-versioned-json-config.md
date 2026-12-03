# ADR 0003 — Versioned JSON configuration with explicit validation

**Status:** Accepted · **Date:** 2026-12-03

## Context

Instance settings, keymaps and game profiles must survive updates, be diffable,
be importable/exportable and never corrupt a user's setup.

## Decision

- Store configuration as JSON with an integer `schema_version`.
- Parse into structs with safe defaults; ignore unknown fields.
- Refuse documents whose schema is newer than the running build.
- Validate semantic limits separately from parsing and return a
  `ValidationReport` with errors, warnings and stable codes.
- Never clamp user values silently. Out-of-range input is rejected with an
  explanation.

## Consequences

- Adding a field is cheap; removing or changing one requires a new schema
  version and a migration.
- Validation can be unit tested without file I/O.
- IPC messages will use the same pattern: versioned, validated, no arbitrary
  command execution.

## Alternatives considered

- Binary format: smaller, but opaque and hard to support.
- SQLite for everything: good for instance indexes, unnecessary for individual
  profiles; SQLite remains planned for the local catalog.
- QSettings/registry: poor for portable per-game exports.
