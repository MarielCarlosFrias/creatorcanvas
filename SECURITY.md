# Security Policy

## Supported versions

Security fixes are applied to the latest tagged release (`v0.3.0`) and to `main`. Older releases are not maintained.

## Reporting a vulnerability

Please report suspected security issues privately through GitHub Security Advisories:

https://github.com/MarielCarlosFrias/creatorcanvas/security/advisories/new

Do not open a public issue for an unpatched vulnerability. Include, when possible:

- affected version/commit;
- exact file format, import path, or feature involved;
- a minimal reproducer or sample file;
- impact (for example: crash, arbitrary file write, or information disclosure).

CreatorCanvas processes untrusted image/project files locally. Reports about malicious `.creatorcanvas`, PSD, PNG/JPEG/WebP, SVG, or batch inputs are especially welcome.

## Scope notes

- The desktop app performs local AI inference with ONNX Runtime; it does not send project data to a remote service.
- The release workflow downloads pinned third-party artifacts and verifies the AI model by SHA-256.
