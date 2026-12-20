#!/usr/bin/env python3
"""Regenerate the standalone current-grid documentation from the game's C sources.

Requires Python 3 and a host C99 compiler (cc, or set CC). Use --check to verify
that skill-grids.html is current. This does not build maps or launch Unity.
"""

import argparse
import hashlib
import html
import json
import os
from pathlib import Path
import re
import shlex
import subprocess
import tempfile

DOCS = Path(__file__).resolve().parent
RAIDS = DOCS.parent
FORGE = RAIDS.parents[2]
HUB = FORGE / "Assets/Maps/raids_hub/Source/rc4/classvendor.c"
INPUTS = [
    RAIDS / "classes/classes.c", RAIDS / "classes/classes.h",
    RAIDS / "classes/skills.c", RAIDS / "classes/skills.h",
    RAIDS / "bank/bank.h", RAIDS / "game.h", RAIDS / "menus/menu.h", HUB,
]

# Embedded presentation and exporter keep the standalone docs reproducible with
# one generator; grid data, formulas, labels and colors still come from C.

EXPORT_C = r'''/***************************************************
 * FILENAME :    export_skill_grids.c
 *
 * DESCRIPTION :
 *      Host-only JSON export of resolved skill grids and menu presentation.
 */

//--------------------------------------------------------------------------
void docsPrintString(const char* value)
{
  putchar('"');
  while (*value) {
    unsigned char c = (unsigned char)*value++;
    if (c == '"' || c == '\\') putchar('\\');
    if (c < 32) printf("\\u%04x", c);
    else putchar(c);
  }
  putchar('"');
}

//--------------------------------------------------------------------------
void docsPrintWeaponRarities(const RaidsClassDef_t* def)
{
  putchar('[');
  int slot, cell;
  for (slot = 0; slot < COUNT_OF(def->WeaponMaxRarities); ++slot) {
    enum RaidsClassSkillId skillId = skillsGetWeaponRaritySkillId(slot);
    int starting = def->WeaponMaxRarities[slot];
    int maximum = starting;
    for (cell = 0; cell < RAIDS_MAX_CLASS_SKILLS; ++cell) {
      if (def->Skills[cell].SkillId == skillId) ++maximum;
    }
    if (maximum > RAIDS_ITEM_RARITY_MYTHIC) maximum = RAIDS_ITEM_RARITY_MYTHIC;

    char name[64];
    snprintf(name, sizeof(name), "%s", skillsGetName(skillId));
    char* suffix = strstr(name, " Max Rarity");
    if (suffix) *suffix = 0;
    if (slot) putchar(',');
    printf("{\"name\":"); docsPrintString(name);
    printf(",\"starting\":%d,\"maximum\":%d}", starting, maximum);
  }
  putchar(']');
}

//--------------------------------------------------------------------------
int main(void)
{
  classesInit();
  if (!classesDefinitionsValid) return 1;
  printf("{\"grid_size\":%d,\"center\":%d,\"levels_per_tier\":%d,\"tier_levels\":[0,%d,%d],",
    RAIDS_CLASS_GRID_SIZE, RAIDS_CLASS_GRID_CENTER, RAIDS_CLASS_LEVELS_PER_TIER,
    CLASS_GRID_TIER_LIMITS_ENABLED ? RAIDS_CLASS_LEVELS_PER_TIER + 1 : 0,
    CLASS_GRID_TIER_LIMITS_ENABLED ? 2 * RAIDS_CLASS_LEVELS_PER_TIER + 1 : 0);
  printf("\"start_color\":%u,\"colors\":{\"Weapon rarity\":%u,\"Alpha mods\":%u,\"Ammo / supplies\":%u,\"Stats\":%u,\"Class abilities\":%u},\"classes\":[",
    CLASSVENDOR_SKILL_RARITY_COLOR, CLASSVENDOR_SKILL_RARITY_COLOR, CLASSVENDOR_SKILL_ALPHA_COLOR,
    CLASSVENDOR_SKILL_AMMO_COLOR, CLASSVENDOR_SKILL_STAT_COLOR, CLASSVENDOR_SKILL_SPECIAL_COLOR);
  int i, j;
  char value[128], compact[64];
  for (i = 0; i < RAIDS_MAX_CLASSES; ++i) {
    const RaidsClassDef_t* def = classesGetDefinitionByIdx(i);
    if (i) putchar(',');
    printf("{\"id\":%d,\"name\":", def->ClassType);
    docsPrintString(def->Name);
    printf(",\"hero_level\":%d,\"base_rarities\":[", def->RequiredHeroLevel);
    for (j = 0; j < COUNT_OF(def->WeaponMaxRarities); ++j) {
      if (j) putchar(',');
      printf("%d", def->WeaponMaxRarities[j]);
    }
    printf("],\"weapons\":");
    docsPrintWeaponRarities(def);
    printf(",\"titles\":[");
    for (j = 0; j < RAIDS_CLASS_DISPLAY_TIERS; ++j) {
      if (j) putchar(',');
      docsPrintString(classDisplayNames[i][j]);
    }
    printf("],\"cells\":[");
    int first = 1;
    for (j = 0; j < RAIDS_MAX_CLASS_SKILLS; ++j) {
      const RaidsClassSkillDef_t* skill = &def->Skills[j];
      if (!skill->SkillId) continue;
      if (!first) putchar(',');
      first = 0;
      float multiplier = classesGetSkillMultiplier(skill);
      skillsFormatRank(skill->SkillId, 1, multiplier, value, sizeof(value));
      classvendorFormatSkillBonus(skill, compact, sizeof(compact));
      printf("{\"index\":%d,\"x\":%d,\"y\":%d,\"skill\":%d,\"multiplier\":%.4g,\"required\":%d,\"color\":%u,\"name\":",
        j, j % RAIDS_CLASS_GRID_SIZE - RAIDS_CLASS_GRID_CENTER,
        j / RAIDS_CLASS_GRID_SIZE - RAIDS_CLASS_GRID_CENTER, skill->SkillId,
        multiplier, classesGridGetRequiredLevel(j), classvendorGetSkillColor(skill->SkillId));
      docsPrintString(skillsGetName(skill->SkillId));
      printf(",\"label\":"); docsPrintString(classvendorGetSkillLabel(skill->SkillId));
      printf(",\"value\":"); docsPrintString(value);
      printf(",\"compact\":"); docsPrintString(compact);
      printf(",\"description\":"); docsPrintString(skillsGetDescription(skill->SkillId));
      putchar('}');
    }
    printf("]}");
  }
  printf("],\"skills\":[");
  for (i = 1; i < RAIDS_CLASS_SKILL_COUNT; ++i) {
    if (i > 1) putchar(',');
    const struct ClassSkillProfile* profile = &classSkillProfiles[i];
    int strength;
    for (strength = 0; strength < COUNT_OF(profile->Multipliers); ++strength) {
      if (!profile->Multipliers[strength]) return 2;
    }
    skillsFormatRank(i, 1, 1, value, sizeof(value));
    printf("{\"id\":%d,\"color\":%u,\"name\":", i, classvendorGetSkillColor(i));
    docsPrintString(skillsGetName(i));
    printf(",\"value\":"); docsPrintString(value);
    printf(",\"profile\":\"%.4gx / %.4gx / %.4gx / %.4gx\",\"description\":",
      profile->Multipliers[0] * 0.25f, profile->Multipliers[1] * 0.25f,
      profile->Multipliers[2] * 0.25f, profile->Multipliers[3] * 0.25f);
    docsPrintString(skillsGetDescription(i));
    putchar('}');
  }
  printf("]}\n");
  return 0;
}
'''


STYLESHEET = r''':root {
  color-scheme: dark;
  font-family: system-ui, -apple-system, BlinkMacSystemFont, "Segoe UI", sans-serif;
  color: #eef0f4;
  background: #171b21;
  --tier-1: #244e79;
  --tier-2: #503365;
  --tier-3: #71363e;
}
* { box-sizing: border-box; }
body { margin: 0; padding: 24px; }
.toolbar, main, body > footer { max-width: 1760px; margin: auto; }
.toolbar { display: flex; flex-wrap: wrap; align-items: center; gap: 12px 32px; margin-bottom: 28px; }
h1 { font-size: 25px; margin: 0 0 5px; }
p { line-height: 1.5; }
.toolbar p { color: #adb7c5; margin: 0; }
.controls { margin-left: auto; display: flex; align-items: end; gap: 14px; }
label { font-size: 12px; display: grid; gap: 5px; color: #bac3d0; }
select, button { padding: 9px 12px; color: #fff; border: 1px solid #606a79; border-radius: 5px; background: #303743; font: inherit; }
button { cursor: pointer; }
button:hover { background: #475166; }
nav { display: flex; flex-wrap: wrap; gap: 12px 22px; flex-basis: 100%; }
a { color: #bdd8fc; }
.toolbar .print-tip { font-size: 12px; }
.class-page { margin-bottom: 50px; scroll-margin-top: 15px; }
h2 { margin: 0 0 12px; background: #7c2020; padding: 17px; text-align: center; text-transform: uppercase; font-size: 25px; letter-spacing: .5px; border-radius: 7px; }
.summary { display: flex; justify-content: space-between; align-items: center; gap: 15px; padding: 13px 17px; margin-bottom: 20px; background: #303743; border-radius: 5px; }
.summary span { color: #bac3d0; font-size: 12px; }
.class-layout { display: grid; grid-template-columns: minmax(0, 1.15fr) minmax(360px, 1fr); gap: 25px; align-items: stretch; }
.grid-wrap { min-width: 0; }
.grid { display: block; width: 100%; height: auto; }
.slot { stroke: #66707c; stroke-width: .65; }
.tier-1 { fill: var(--tier-1); background: var(--tier-1); }
.tier-2 { fill: var(--tier-2); background: var(--tier-2); }
.tier-3 { fill: var(--tier-3); background: var(--tier-3); }
.unused { fill: #3d424b; }
.connections { stroke: #858c96; stroke-width: 1.5; }
.node { cursor: pointer; outline: none; }
.node path { stroke: #d5dbe466; stroke-width: 1; }
.node text { text-anchor: middle; fill: #fff; font-weight: 700; pointer-events: none; }
.node.locked { opacity: .42; }
.node.skill-match { opacity: 1; }
.node.skill-match path { stroke: #ffdb62; stroke-width: 4; filter: drop-shadow(0 0 2px #111822); }
.node.skill-match.locked path { fill-opacity: .42; }
.node.skill-match.locked text { opacity: .42; }
.node:hover path, .node:focus path, .node.selected path { stroke: #fff; stroke-width: 4.5; }
.axis { fill: #aeb9c8; font-size: 10px; text-anchor: middle; }
.coordinate { color: #b7c2d1; font-size: 12px; margin: 6px 0 0 20px; }
aside { padding: 25px; border: 1px solid #596474; border-radius: 12px; background: #242b35; font-size: 13px; }
h3 { margin: 0 0 25px; text-transform: uppercase; font-size: 22px; }
h4 { font-size: 11px; text-transform: uppercase; color: #aeb9c8; margin: 24px 0 8px; letter-spacing: .35px; }
aside p { margin: 6px 0; }
ul { margin: 0; padding: 0; }
.tiers, .legend { list-style: none; }
.tiers li { margin: 9px 0; display: flex; gap: 9px; align-items: center; flex-wrap: wrap; }
.badge { border: 1px solid #ffffff55; border-radius: 4px; padding: 5px 10px; font-weight: bold; }
.tier-status { margin-left: auto; font-size: 11px; color: #f0d694; }
.legend { display: grid; grid-template-columns: 1fr 1fr; gap: 12px; }
.legend li { display: flex; align-items: center; gap: 9px; }
.legend i, .swatch { display: inline-block; width: 16px; height: 16px; border: 1px solid #ffffff66; transform: rotate(45deg); flex-shrink: 0; }
.cell-details { border: 1px solid #5c687a; border-radius: 6px; padding: 0 12px 10px; margin-top: 22px; min-height: 115px; }
.cell-details h4 { margin-top: 12px; }
.cell-details strong { color: #fff1ba; }
details { margin-top: 20px; }
summary { font-weight: 700; cursor: pointer; }
.notes { padding-left: 17px; color: #c5cdd8; font-size: 11px; }
.notes li { margin-top: 7px; line-height: 1.4; }
.planned-page { padding-top: 8px; margin-bottom: 35px; }
table { border-collapse: collapse; width: 100%; font-size: 13px; margin: 25px 0; }
th, td { text-align: left; padding: 15px; border: 1px solid #596474; vertical-align: top; line-height: 1.5; }
th { background: #303743; }
td:first-child { min-width: 190px; font-weight: 700; }
.weapon-rarities { table-layout: fixed; font-size: 12px; margin: 8px 0; }
.weapon-rarities th, .weapon-rarities td { padding: 5px 7px; line-height: 1.35; }
.weapon-rarities th:first-child { width: 44%; }
.weapon-rarities tbody th { background: transparent; font-weight: 500; }
.weapon-rarities .rarity-locked { color: #98a3b2; }
.swatch { width: 12px; height: 12px; margin-right: 10px; }
body > footer { color: #acb7c6; font-size: 11px; padding-bottom: 16px; }
@media (max-width: 900px) {
  body { padding: 12px; }
  .class-layout { grid-template-columns: 1fr; }
  .summary { align-items: start; flex-direction: column; }
  .controls { margin-left: 0; }
  table { font-size: 11px; }
  th, td { padding: 7px; }
}
@page { size: A3 landscape; margin: 10mm; }
@media print {
  :root { print-color-adjust: exact; -webkit-print-color-adjust: exact; }
  body { padding: 0; }
  .toolbar, body > footer { display: none; }
  main { max-width: none; }
  .class-page { break-after: page; break-inside: avoid; margin: 0; }
  h2 { font-size: 17pt; padding: 3mm; margin-bottom: 3mm; }
  .summary { margin-bottom: 3mm; padding: 2mm 4mm; font-size: 11pt; }
  .summary span { font-size: 8pt; }
  .class-layout { grid-template-columns: minmax(0, 1.15fr) minmax(0, 1fr); gap: 5mm; }
  .grid { width: 100%; height: 231mm; }
  .coordinate { font-size: 7pt; margin-top: 1mm; }
  aside { padding: 5mm; font-size: 8pt; border-radius: 3mm; }
  h3 { font-size: 13pt; margin-bottom: 4mm; }
  h4 { font-size: 7pt; margin-top: 4mm; }
  .badge { padding: 1mm 2mm; }
  .tiers li { margin: 2mm 0; }
  .legend { gap: 3mm; }
  .cell-details { display: none; }
  details { margin-top: 4mm; }
  .notes { font-size: 7pt; }
  .notes li { margin-top: 1.5mm; }
  .planned-page { break-before: page; }
  table { font-size: 10pt; }
  th, td { padding: 4mm; }
  .weapon-rarities { font-size: 7pt; margin: 2mm 0; }
  .weapon-rarities th, .weapon-rarities td { padding: 1mm 1.5mm; }
}
'''


JAVASCRIPT = r'''"use strict";
const catalog = JSON.parse(document.querySelector("#grid-data").textContent);
const cells = new Map();
for (const definition of catalog.classes) {
  for (const cell of definition.cells) {
    cells.set(`${definition.id}:${cell.x}:${cell.y}`, cell);
  }
}

function previewLevel() {
  const level = Number(document.querySelector("#preview-level").value);
  for (const node of document.querySelectorAll(".node")) {
    node.classList.toggle("locked", Number(node.dataset.required) > level);
  }
  for (const status of document.querySelectorAll(".tier-status")) {
    status.textContent = Number(status.dataset.required) > level ? "LOCKED" : "OPEN";
  }
}

function inspect(node) {
  const page = node.closest(".class-page");
  const cell = cells.get(node.dataset.cell);
  const details = page.querySelector(".cell-details");
  const coordinate = page.querySelector(".coordinate");
  for (const other of page.querySelectorAll(".selected")) other.classList.remove("selected");
  node.classList.add("selected");
  for (const other of page.querySelectorAll(".node")) {
    const otherCell = cells.get(other.dataset.cell);
    other.classList.toggle("skill-match", Boolean(cell && otherCell && other !== node && otherCell.skill === cell.skill));
  }
  details.replaceChildren();
  const heading = document.createElement("h4");
  heading.textContent = cell ? cell.name : "Class start";
  const value = document.createElement("strong");
  value.textContent = cell ? `${cell.value} · ${cell.multiplier}× strength` : "Free center tile";
  const description = document.createElement("p");
  description.textContent = cell ? cell.description : "Learn a neighboring cell to start your path.";
  const access = document.createElement("p");
  access.textContent = !cell || !cell.required ? "No tier level requirement." : `Tier opens at class level ${cell.required}.`;
  details.append(heading, value, description, access);
  coordinate.textContent = `From center: (${cell ? cell.x : 0}, ${cell ? cell.y : 0}) · X right, Y down`;
}

document.querySelector("#preview-level").addEventListener("change", previewLevel);
document.querySelector("#print").addEventListener("click", () => window.print());
for (const node of document.querySelectorAll(".node")) {
  for (const event of ["mouseenter", "focus", "click"]) node.addEventListener(event, () => inspect(node));
  for (const event of ["mouseleave", "blur"]) node.addEventListener(event, () => {
    for (const other of node.closest(".class-page").querySelectorAll(".skill-match")) other.classList.remove("skill-match");
  });
  node.addEventListener("keydown", event => {
    if (event.key === "Enter" || event.key === " ") {
      event.preventDefault();
      inspect(node);
    }
  });
}
previewLevel();
'''


TEMPLATE = r'''<!doctype html>
<html lang="en">
<head>
  <meta charset="utf-8">
  <meta name="viewport" content="width=device-width, initial-scale=1">
  <title>Raids — Class Skill Grids</title>
  <style>@@CSS@@</style>
</head>
<body>
  <header class="toolbar">
    <div><h1>Raids class skill grids</h1><p>Current authored layouts · menu colors and resolved cell bonuses</p></div>
    <div class="controls"><label>Preview class level <select id="preview-level">
      <option value="0">0 — Tier 1</option><option value="10">10 — Tier 1</option>
      <option value="11">11 — Tier 2</option><option value="20">20 — Tier 2</option>
      <option value="21">21 — Tier 3</option><option value="30" selected>30 — All tiers</option>
    </select></label><button type="button" id="print">Print / Save PDF</button></div>
    <nav aria-label="Classes">@@NAV@@</nav>
    <p class="print-tip">PDF: A3 landscape, 100% scale, background graphics on, browser headers/footers off. One class per page.</p>
    
  </header>
  <main>
    @@CLASSES@@
    
  </main>
  <footer>Generated from C sources · source fingerprint @@HASH@@ · Regenerate: <code>python3 codegen/rc4/raids/docs/generate_skill_grids.py</code></footer>
  <script type="application/json" id="grid-data">@@DATA@@</script>
  <script>@@JS@@</script>
</body>
</html>
'''


def block_end(source, opening):
    """Match a C block without treating braces inside comments/strings as syntax."""
    depth = 0
    tokens = r'"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\'|//[^\n]*|/\*.*?\*/|[{}]'
    for token in re.finditer(tokens, source[opening:], re.S):
        if token[0] == "{":
            depth += 1
        elif token[0] == "}":
            depth -= 1
            if depth == 0:
                return opening + token.end()
    raise ValueError("Unterminated C block")


def function(source, name):
    match = re.search(r"^[A-Za-z_][\w *]*\b" + re.escape(name) + r"\s*\([^;{}]*?\)\s*\{", source, re.M)
    if not match:
        raise ValueError(f"Missing source function: {name}")
    return source[match.start():block_end(source, match.end() - 1)] + "\n"


def without_includes(source):
    return re.sub(r"^\s*#include[^\n]*", "", source, flags=re.M)


def export_catalog():
    """Compile only host-safe catalog/display code; never build or run map code."""
    sources = {path: path.read_text() for path in INPUTS}
    classes = sources[RAIDS / "classes/classes.c"]
    skills = sources[RAIDS / "classes/skills.c"]
    bank = sources[RAIDS / "bank/bank.h"]
    rarity = re.search(r"enum RaidsItemRarity\s*\{", bank)
    if not rarity:
        raise ValueError("Missing rarity enum")
    rarity_enum = bank[rarity.start():block_end(bank, rarity.end() - 1)] + ";\n"
    pieces = [
        "#include <stdio.h>\n#include <string.h>\n#include <math.h>\n#include <float.h>\n",
        "#include <stdint.h>\n#include <stddef.h>\n",
        "typedef uint8_t u8; typedef int8_t s8; typedef uint16_t u16; typedef uint32_t u32;\n",
        "typedef struct Player Player; typedef struct Moby Moby;\n#define TPS (60)\n",
        "#define COUNT_OF(a) (sizeof(a) / sizeof((a)[0]))\n",
        "#define minf(a,b) fminf(a,b)\n#define maxf(a,b) fmaxf(a,b)\n",
        "#define DPRINTF(...) fprintf(stderr, __VA_ARGS__)\n",
        without_includes(sources[RAIDS / "classes/skills.h"]),
        without_includes(sources[RAIDS / "classes/classes.h"]),
        "#define WEAPON_SLOT_COUNT (sizeof(((RaidsClassDef_t*)0)->WeaponMaxRarities) + 1)\n",
        rarity_enum,
    ]
    for source, pattern in [
        (sources[RAIDS / "game.h"], r"LEVELUP_MAX_PLAYER_LEVEL"),
        (skills, r"SKILLS_(?:HEALTH_PICKUP_FRACTION|SUPPLIES_AMMO_BONUS|DAMAGE_FIELD_BONUS_PER_STACK)"),
        (sources[RAIDS / "menus/menu.h"], r"RAIDS_MENU_\w+"),
        (sources[HUB], r"CLASSVENDOR_(?:SKILL|GRID)_\w+"),
    ]:
        pieces.extend(re.findall(r"^#define " + pattern + r"[ \t]+[^\n]+", source, re.M))
        pieces.append("\n")
    for name in [
        "skillsGetFactor", "skillsGetHealthPickupFraction", "skillsGetBonus",
        "skillsIsValid", "skillsIsUnlock", "skillsGetWeaponRaritySkillId",
        "skillsFormatRank", "skillsGetName", "skillsGetDescription",
    ]:
        pieces.append(function(skills, name))
    pieces.append(without_includes(classes))
    for name in ["classvendorGetSkillLabel", "classvendorFormatSkillBonus", "classvendorGetSkillColor"]:
        pieces.append(function(sources[HUB], name))
    pieces.append(EXPORT_C)
    with tempfile.TemporaryDirectory(prefix="raids-grid-docs-") as folder:
        folder = Path(folder)
        source = folder / "catalog.c"
        binary = folder / "catalog"
        source.write_text("\n".join(pieces))
        command = shlex.split(os.environ.get("CC", "cc"))
        command += ["-std=c99", "-Wall", "-Wextra", "-Werror", "-Wno-sign-compare",
                    str(source), "-lm", "-o", str(binary)]
        subprocess.run(command, check=True)
        result = subprocess.run([str(binary)], check=True, capture_output=True, text=True)
    data = json.loads(result.stdout)
    digest = hashlib.sha256()
    for path in INPUTS:
        digest.update(path.relative_to(FORGE).as_posix().encode())
        digest.update(sources[path].encode())
    data["source_hash"] = digest.hexdigest()[:16]
    data["sources"] = [path.relative_to(FORGE).as_posix() for path in INPUTS]
    for definition in data["classes"]:
        marker = f'.Name = "{definition["name"]}",'
        start = classes.index(".Skills = {", classes.index(marker))
        end = classes.index("// row", start)
        definition["notes"] = re.findall(r"^\s*// (.+)$", classes[start:end], re.M)
    return data


def rgb(color):
    # PS2 menu constants use ABGR, not CSS's RGB byte order.
    return f"#{color & 255:02x}{color >> 8 & 255:02x}{color >> 16 & 255:02x}"


def esc(value):
    return html.escape(str(value), quote=True)



def render_cell_text(label, value):
    lines = [label]
    words = label.split()
    if len(label) > 12 and len(words) > 1:
        candidates = [(" ".join(words[:i]), " ".join(words[i:])) for i in range(1, len(words))]
        # Keep the rarity suffix together so weapon names remain easy to scan.
        lines = min(candidates, key=lambda pair: (pair[1] != "Max Rarity", max(map(len, pair)), len(pair[0])))
    wrapped = len(lines) == 2
    label_size = min(8, (80 if wrapped else 61 * 1.65) / max(1, max(map(len, lines))))
    positions = (-8, 2) if wrapped else (-4,)
    name = "".join(f'<tspan x="0" y="{y}">{esc(line)}</tspan>' for line, y in zip(lines, positions))
    value_size = min(8, 61 / max(1, len(value)) * 1.65)
    return (f'<text class="cell-label" font-size="{label_size:.2f}">{name}</text>'
            f'<text y="{15 if wrapped else 11}" font-size="{value_size:.2f}">{esc(value)}</text>')


def render_grid(definition, data):
    cells = {(cell["x"], cell["y"]): cell for cell in definition["cells"]}
    footprint = set(cells) | {(0, 0)}
    cells[(0, 0)] = {"center": True, "required": 0}
    # Keep one empty cell around the authored footprint and label center-relative axes.
    left, right = min(x for x, _ in footprint) - 1, max(x for x, _ in footprint) + 1
    top, bottom = min(y for _, y in footprint) - 1, max(y for _, y in footprint) + 1
    bound = data["center"]
    left, right, top, bottom = max(-bound, left), min(bound, right), max(-bound, top), min(bound, bottom)
    pitch, inset = 72, 28
    width, height = (right - left + 1) * pitch + inset, (bottom - top + 1) * pitch + inset
    backgrounds, connections, nodes = [], [], []
    for y in range(top, bottom + 1):
        for x in range(left, right + 1):
            sx, sy = inset + (x - left) * pitch, inset + (y - top) * pitch
            cell = cells.get((x, y))
            required = cell["required"] if cell else 0
            tier = (required - 1) // data["levels_per_tier"] if required > 0 else 0
            backgrounds.append(f'<rect class="slot {"tier-" + str(tier + 1) if cell else "unused"}" x="{sx}" y="{sy}" width="72" height="72"/>')
            if not cell:
                continue
            for other in [(x + 1, y), (x, y + 1)]:
                if other in cells:
                    ex, ey = inset + (other[0] - left) * pitch + 36, inset + (other[1] - top) * pitch + 36
                    connections.append(f'<line x1="{sx + 36}" y1="{sy + 36}" x2="{ex}" y2="{ey}"/>')
            center = cell.get("center", False)
            color = rgb(data["start_color"] if center else cell["color"])
            label, value = ("CLASS", "START") if center else (cell["label"], cell["compact"])
            title = "Free center" if center else f'{cell["name"]}: {cell["value"]} | {cell["multiplier"]:g}x | Tier {tier + 1} | ({x:+d}, {y:+d})'
            cell_id = f'{definition["id"]}:{x}:{y}'
            nodes.append(
                f'<g class="node" tabindex="0" role="button" aria-label="{esc(title)}" data-cell="{cell_id}" data-required="{required}" transform="translate({sx + 36} {sy + 36})">'
                f'<path fill="{color}" d="M 0 -31 L 31 0 L 0 31 L -31 0 Z"/>'
                + render_cell_text(label, value) + '</g>'
            )
    axes = []
    for x in range(left, right + 1):
        axes.append(f'<text class="axis" x="{inset + (x - left) * pitch + 36}" y="16">{x:+d}</text>')
    for y in range(top, bottom + 1):
        axes.append(f'<text class="axis" x="12" y="{inset + (y - top) * pitch + 39}">{y:+d}</text>')
    return (f'<svg class="grid" viewBox="0 0 {width} {height}" aria-label="{esc(definition["name"])} skill grid">'
            + "".join(backgrounds) + '<g class="connections">' + "".join(connections) + '</g>'
            + "".join(nodes + axes) + '</svg>')


def render_weapon_rarities(definition):
    names = ("Common", "Uncommon", "Rare", "Legendary", "Mythic")
    rows = []
    for weapon in definition["weapons"]:
        if weapon["maximum"] < 0:
            continue
        values = []
        for key in ("starting", "maximum"):
            rarity = weapon[key]
            label = "Locked" if rarity < 0 else names[rarity]
            values.append(f'<td class="{"rarity-locked" if rarity < 0 else ""}">{label}</td>')
        rows.append(f'<tr><th scope="row">{esc(weapon["name"])}</th>{"".join(values)}</tr>')
    return (f'<table class="weapon-rarities" aria-label="{esc(definition["name"])} weapon rarity caps">'
            '<thead><tr><th scope="col">Weapon</th><th scope="col">Starting</th><th scope="col">Maximum</th></tr></thead>'
            '<tbody>' + "".join(rows) + '</tbody></table>')


def render_class(definition, data):
    counts = [sum(cell["required"] == level for cell in definition["cells"]) for level in data["tier_levels"]]
    progression = " &rsaquo; ".join(map(esc, definition["titles"]))
    tiers = "".join(
        f'<li><span class="badge tier-{i + 1}">Tier {i + 1}</span> {counts[i]} cells &middot; '
        f'{"Open immediately" if level == 0 else "Class level " + str(level)}'
        f' <span class="tier-status" data-required="{level}">OPEN</span></li>'
        for i, level in enumerate(data["tier_levels"])
    )
    legend = "".join(f'<li><i style="background:{rgb(color)}"></i>{esc(name)}</li>' for name, color in data["colors"].items())
    return f'''<article class="class-page" id="class-{definition['id']}">
      <h2>{esc(definition['name'])} &mdash; Class Skill Grid</h2>
      <div class="summary"><strong>{progression}</strong><span>{len(definition['cells'])} cells &middot; Hero level: {definition['hero_level']}</span></div>
      <div class="class-layout"><div class="grid-wrap">{render_grid(definition, data)}
        <p class="coordinate">From center: (0, 0) &middot; X right, Y down</p></div>
        <aside><h3>Tree details</h3><h4>Class progression</h4><p>{progression}</p>
          <h4>Weapon rarity caps</h4>{render_weapon_rarities(definition)}
          <p>Starting caps apply before rarity upgrades. Maximum includes all rarity cells for that weapon; weapon paths share 30 points.</p>
          <h4>Tier access / cell counts</h4><ul class="tiers">{tiers}</ul>
          <h4>Node colors &mdash; from the hub menu</h4><ul class="legend">{legend}</ul>
          <div class="cell-details" aria-live="polite"><h4>Inspect a cell</h4><p>Hover, focus, or select a diamond for its full bonus and multiplier.</p></div>
          <h4>How to read the grid</h4><p>Each diamond costs one point. Repeated skills add their own strengths. Only cardinal neighbors connect to START.</p>
          <p>In the hub, Cross learns a tile or refunds its point. Disconnected learned tiles stay invested and appear red; reconnect a learned path to START to restore their effects.</p>
          <p>Square backgrounds identify tiers: blue 1, purple 2, red 3. Gray squares are unused. Dim diamonds are tier-locked at the preview level. Tier access still requires a learned neighboring cell.</p>
          <p>The four outermost cells at (&plusmn;6, &plusmn;7) use each skill profile's fourth, corner multiplier and open with tier 3 at class level 21. Other cells use the distance profiles and rarity-route adjustment.</p>
          <p>The view includes the occupied footprint and one empty border within the {data['grid_size']}&times;{data['grid_size']} grid.</p>
        </aside></div></article>'''


def render(data):
    classes = "\n".join(render_class(definition, data) for definition in data["classes"])
    navigation = "".join(f'<a href="#class-{definition["id"]}">{esc(definition["name"])}</a>' for definition in data["classes"])
    embedded_data = json.loads(json.dumps(data))
    embedded_data.pop("skills", None)
    for definition in embedded_data["classes"]:
        definition.pop("notes", None)
    embedded = json.dumps(embedded_data, separators=(",", ":"), ensure_ascii=True).replace("<", "\\u003c")
    document = TEMPLATE
    for token, value in {
        "@@CSS@@": STYLESHEET, "@@JS@@": JAVASCRIPT, "@@CLASSES@@": classes,
        "@@NAV@@": navigation, "@@DATA@@": embedded, "@@HASH@@": data["source_hash"],
    }.items():
        document = document.replace(token, value)
    return document


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true", help="Fail if the published HTML is stale")
    parser.add_argument("--output", type=Path, default=DOCS / "skill-grids.html")
    args = parser.parse_args()
    document = render(export_catalog())
    if args.check:
        if not args.output.exists() or args.output.read_text() != document:
            parser.exit(1, "Skill-grid HTML is stale. Run generate_skill_grids.py.\n")
        print("Published skill-grid HTML matches the C sources.")
    else:
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_text(document)
        print(f"Generated {args.output}")


if __name__ == "__main__":
    main()
