# Skill grid reference

Open `skill-grids.html` directly in a browser. It is standalone, works offline,
and shows the current five class grids. Hover or focus a cell for its value,
multiplier and description. Matching skills in that grid receive a bold gold diamond
border while hovering or focusing a cell. Select a class level to preview tier access.
Each class lists starting and maximum rarity caps for weapons it can use or
unlock. Fully locked weapons are omitted. Each maximum includes that weapon's
rarity upgrades individually; weapon paths share the same 30 points.

For PDF export, use A3 landscape, 100% scale, background graphics enabled, and
browser headers/footers disabled. Each class occupies one page.

From the Forge repository root:

```sh
python3 codegen/rc4/raids/docs/generate_skill_grids.py
python3 codegen/rc4/raids/docs/generate_skill_grids.py --check
```

Requires Python 3 and a host C99 compiler (`cc`, or set `CC`). The generator
contains the HTML, CSS, JavaScript and host exporter. It reads the actual C
catalog, resolves multipliers and rarity routes, validates the grids, and uses
the hub menu's labels, colors and value formatters. It does not build PS2 maps
or launch Unity. Edit the C sources or generator, then regenerate the HTML.

Only this README, the generator, the final HTML and `.gitignore` belong in Git.
Local comparison tooling, snapshots and previews belong in ignored `.dev/`.
The existing local tool is `.dev/generate_preview.py`; run it with Python 3
(or `--check`) to update the current delta review. That optional tool is not
part of a fresh checkout. Keep its current baseline unchanged during review.
