# Contributing

Bug reports and pull requests are welcome. Problems that upstream [reone](https://github.com/modawan/reone) also
has are best reported there too.

- **Build:** see [docs/BUILDING.md](docs/BUILDING.md).
- **Test:** `.\modern\build-x64.ps1 -Tests` must pass. Add a test next to the code you change (`test/`).
- **Style:** follow the code around you; upstream's notes are in [doc/code-style.md](doc/code-style.md). Keep
  changes small and focused, one concern per pull request.
- **Licence:** the project is GPL-3.0. By opening a pull request you agree to license your contribution under it,
  and that you wrote it or may share it under those terms.
- **No binaries or game data:** do not commit built files (`.exe`, `.dll`), generated output, screenshots larger
  than a few hundred KB, or anything from a KOTOR install. NVIDIA's Streamline files are never committed.
