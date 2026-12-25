# Proposed codebase improvements

Checklist of improvements proposed for Aisle. Items are grouped by risk. Tick as implemented.

## Low risk

- [x] Cap concurrency in `AurClient::fetchFiles()` (limit parallel cgit requests).
- [x] Invalidate `m_scanCache` entries when a fetch errors in `Backend::applyScanResults()`.
- [x] Validate file paths in `AurClient::fetchFiles()` (reject traversal/absolute paths).
- [x] Add `qt6-base` to `makedepends` in `pkgbuild/PKGBUILD`.
- [x] Make `CachedFile` 304 handling tolerate a failed mtime touch (best effort).

## Medium risk

- [ ] Recover from `m_scanAfterResolve` when dependency resolution errors out.
- [ ] Make `CachedFile` 304 handling check `setFileTime()` result.
- [ ] Move `Catalog::build()` off the GUI thread.
- [ ] Cache `Facts` in `ListingModel::refresh()`.

## Larger refactors

- [ ] Extract AUR review/scan flow from `Backend` into a controller.
- [ ] Replace magic strings (kinds, actions) with enums.
- [ ] Automate companion plugin copy after transactions.
- [ ] Add i18n key-parity check (da/de/en).

## Tests to add

- [x] Tests for `fetchFiles` concurrency cap and path validation.
- [ ] Tests for scan cache invalidation on fetch error.
- [ ] Tests for `CachedFile` 304 robustness.
