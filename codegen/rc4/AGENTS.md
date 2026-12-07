# Custom map C

## Scope and source files

- Edit templates here or original map sources in `Assets/Maps/<map>/ModCode/rc4`, not generated build copies. Register new modules and lifecycle hooks through the existing codegen/CustomCodeGen configuration.
- Some maps keep original sources in `Assets/Maps/<map>/Source/rc4`; edit the source directory actually registered with CustomCodeGen. The same C style applies to these handwritten map sources.
- Use the conventions below for new files and sections. Preserve existing line endings and unrelated code; do not reformat an entire existing module unless requested. When editing a section, use the standard dividers rather than introducing another scheme.

## File organization

- Start new `.c` and `.h` files with this short banner, using the real filename and a one-line description of the module's responsibility. Preserve existing banners when editing files.

```c
/***************************************************
 * FILENAME :    banktitles.c
 *
 * DESCRIPTION :
 *      Shared title names, colors and bank requests.
 */
```

- In headers, put the include guard after the banner and close it with `#endif // GUARD_NAME`. Match the module's existing guard naming convention.
- Order sections by dependency: `includes`, `defines`, `enums`, `structs`, any additional `typedefs` or compile-time layout checks, then data declarations and functions. Omit empty sections.
- Group SDK/system includes before project includes, with a blank line between the groups. Include the declaring header for every API used; do not rely on unrelated transitive includes.
- In `.h` files, expose public types, necessary shared constants, genuinely shared `extern` data under `globals`, and public prototypes under `function declarations`. Keep implementation details in `.c` files.
- In `.c` files, group shared data under `globals` and implementation-owned data under `locals`. A descriptive lowercase section such as `title catalog` is appropriate for a substantial related table group. Put helper functions near the functions that use them and keep lifecycle functions grouped in the module's existing order. Add forward declarations only when necessary.
- Keep private lookup tables private and expose module-prefixed accessors instead of exporting arrays. File-scope `static` with `const` is appropriate for these private tables. Otherwise, do not introduce file-scope `static` functions or mutable state; use function-local `static` only when state must persist between calls.
- Use enum-indexed designated initializers for catalogs and configuration tables so entries remain readable and safe to reorder. Give repeated colors, limits and durations named macros; parenthesize macro values and expressions.

## Dividers

Use this exact three-line divider for named sections, with a lowercase label:

```c
//--------------------------------------------------------------------------
// structs
//--------------------------------------------------------------------------
```

Use one divider directly above each function definition, with no repeated function-name heading. Put any useful function comment between the divider and the signature:

```c
//--------------------------------------------------------------------------
// return the default color for unknown title ids
u32 bankGetTitleColor(int title)
{
  if (title < 0 || title >= RAIDS_PLAYER_TITLE_COUNT) title = RAIDS_PLAYER_TITLE_NONE;
  return bankTitleColors[title];
}
```

Leave one blank line between the preceding declaration or function and its next divider. Do not mix dashed dividers with equals-sign dividers, decorative block-comment section headings or different separator widths. Public header prototypes are grouped under `function declarations`; they do not each need a divider.

## Formatting and naming

- Use two spaces per indentation level, no tabs, no trailing whitespace and a final newline. Separate logical blocks with one blank line.
- Put function, enum and struct opening braces on their own line. Put control-flow opening braces on the same line as `if`, `for`, `while` or `switch`, and use `} else {` for alternatives. Short single-statement guards may stay on one line, as in the example above; use braces for multi-statement branches.
- Prefer short early-return guards for independent preconditions. Split long, wrapped `&&`/`||` validation chains into separate guards so each failure is easy to read:

  ```c
  if (!predicateThatMustBeTrue) return;
  if (count <= 0) return;
  if (idx >= count) return;
  ```

- Extract a cohesive helper when it creates a useful boundary for these guards. Keep ordinary conditional blocks when the work belongs in the current function or later work must still run; do not extract helpers solely to enable early returns.
- Closely related predicates may share a short guard: lower/upper bounds form one range check, and a pointer check may accompany its sole dependent dereference. This is optional; split the checks when the combined line becomes long or the pointer is needed for several subsequent checks. For example:

  ```c
  if (!definition) return 0;
  if (type < DZO_CUSTOM_STAT_TYPE_ADD || type > DZO_CUSTOM_STAT_TYPE_SET) return 0;
  if (!PATCH_DZO_INTEROP_FUNCS || !PATCH_DZO_INTEROP_FUNCS->SendCustomCommandToClient) return 0;
  ```

- Put array/table initializer opening braces on the declaration line, use one designated entry per line, and retain trailing commas in multiline initializers and enums.
- Prefer `Type* name` pointer declarations and `void` parameter lists for functions with no arguments. Preserve unrelated existing declaration formatting.
- Use module-prefixed lower-camel-case functions and variables, descriptive PascalCase struct/enum names, the existing `_t` convention for typedefs, and uppercase underscore-separated macros and enum values. Match neighboring prefixes rather than inventing a parallel naming scheme.
- Use PS2 types such as `u8`, `u32`, `u64` and `u128` for SDK and wire data. Prefer fixed-size tables/buffers and bounded strings. Keep shared struct layouts ordered by alignment and field size as instructed by the root `AGENTS.md`; update matching serializers and layout checks together.

## Comments

- Use short lowercase `//` notes above logical blocks, usually without a trailing period, such as `// find free slot`. File banners retain the format shown above.
- Explain intent, ordering requirements, engine quirks or non-obvious constraints. Do not narrate obvious assignments, repeat function names, add change-history notes or write formal paragraphs above routine helpers.
- Use a second short comment line when a constraint needs more explanation. Keep protocol size, alignment, units, zero-based indices and timer semantics explicit when they affect correctness.
- Document public behavior and constraints near the header declaration when callers need them; keep implementation explanations next to the relevant code.

## Runtime and ABI

- Raw map `.code` files do not initialize BSS, and the custom entrypoint does not run normal C startup. Explicitly reset module-owned runtime state in Init, including pending flags, cached replies and timer baselines; register the Init call through the owning module or codegen lifecycle. Do not rely on implicit zero initialization or clear live request state every frame.
- Use PS2 types from `<tamtypes.h>` and APIs from `<libdl/...>`. Clone `https://github.com/Dnawrkshp/libdl.git` into a temporary folder for reference; check its `include/` and `src/` and include each API's declaring header.
- Reuse `base/` and `common/` helpers.
- Hooks at instruction addresses inside the game's map code overlay reset when the overlay reloads on map changes. Install them directly in Init without installed flags, saved instructions, or cleanup restoration. Check the hook site's address against the map's `code.*.def` ranges; the callback's location does not determine the hook's lifetime.
- Cleanup runs when the map unloads. Mobys, their Gubers/PVars, and map overlay state are automatically unloaded; do not destroy mobys or reset overlay-owned state in Cleanup. Use Cleanup only to undo hooks/registrations stored outside the code overlay that persist after map unload (including network handlers and shared callbacks), restoring hooks only if still owned by the map, or to free memory allocated with `malloc`.
- Treat shared structs/messages/function tables as ABI: synchronize matching C/C# definitions, preserve field order/types, and append function-table entries. Keep custom message payloads within 504 bytes; paginate larger data.
- Leave builds and Unity Editor automation to the user unless explicitly requested; ask them to rebuild and verify affected maps.
