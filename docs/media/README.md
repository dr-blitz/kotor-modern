# Media slots

The front-page README points at these files. Drop the screenshots in with these names; nothing else
references the folder.

| File | What to show |
|---|---|
| `hero.png` | the best modern frame in the set, wide crop, no HUD |
| `classic-vs-modern-endar-classic.png` / `-modern.png` | Endar Spire corridor, classic then modern |
| `classic-vs-modern-dantooine-classic.png` / `-modern.png` | Dantooine daylight, classic then modern |
| `classic-vs-modern-cantina-classic.png` / `-modern.png` | Taris cantina, classic then modern |
| `classic-vs-modern-undercity-classic.png` / `-modern.png` | Taris undercity, classic then modern |
| `classic-vs-modern-closeup-classic.png` / `-modern.png` | robe close-up, classic then modern |

## Recording them

`modern\benchmark-suite.ps1` already produces exactly this framing twice per scene — `classic` at
`modern\run\benchmark\<stamp>\classic\<scene>\shots\` and `showcase` at
`...\showcase\<scene>\shots\` — as PNG next to the TGA.

1. Run the pair for one scene: `.\modern\benchmark-suite.ps1 -Scenes 05-colour-bounce -Profiles classic,showcase`
2. Open `report.html` in that run, drag the split to taste, screenshot the figure, or take the pair of PNG
   directly and crop the HUD.
3. Name the files as above, keeping the two sides from the same viewpoint.
4. Keep each side under roughly 300 KB (`Get-FileHash` the archive afterwards, the release packager does not
   carry these).

Screenshots of modded scenes are welcome too, but the gallery pairs must stay classic against modern on the
same frame.
