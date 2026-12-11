# Extras

Optional, out-of-band tooling. Nothing here is part of `library-gate.ps1` or the
static library release package.

## signing/

- `sign-artifacts.ps1` — Authenticode signing helper (PFX/thumbprint + timestamp).
- `package-msix.ps1` — full-trust MSIX packaging, optional signing.
- `test-sign-msix.ps1` — self-signed MSIX signing/verification smoke.

These scripts require a real code-signing certificate / Windows SDK and are only
needed when distributing an application. For the library product, code signing is
explicitly out of scope (see docs/55 and docs/57).
