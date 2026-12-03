## What changed

<!-- One or two sentences. -->

## Why

<!-- Link the milestone, issue or ADR. -->

## Verification

- [ ] `cmake --build --preset dev` succeeds
- [ ] `ctest --preset dev` passes
- [ ] New behaviour has unit tests (or explains why not)
- [ ] Desktop shell builds if QML changed

## Honesty checklist

- [ ] No claim of GPU acceleration without a validated renderer
- [ ] No claim of game compatibility from installation alone
- [ ] Unmeasured metrics are labelled as not measured
- [ ] No silent Windows/hypervisor/security changes

## Licensing

- [ ] No new dependency without a `docs/LICENSING.md` row
- [ ] No guest images, logs or personal data committed
