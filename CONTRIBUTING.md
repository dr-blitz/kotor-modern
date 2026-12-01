# Contributing

Bug reports and pull requests are welcome. Problems that upstream [reone](https://github.com/modawan/reone) also
has are best reported there too.

- **Build:** see [docs/BUILDING.md](docs/BUILDING.md).
- **Test:** `.\modern\build-x64.ps1 -Tests` must pass. Add a test next to the code you change (`test/`).
- **Style:** follow the code around you; upstream's notes are in [doc/code-style.md](doc/code-style.md). Keep
  changes small and focused, one concern per pull request.
- **License:** fork-specific code is GPL-3.0; you retain copyright in your contribution and agree to license it
  under those terms. Confirm you have the right to contribute the code.
- **No binaries or game data:** do not commit built files (`.exe`, `.dll`), generated output, screenshots larger
  than a few hundred KB, or anything from a KOTOR install. NVIDIA's Streamline files are never committed.
