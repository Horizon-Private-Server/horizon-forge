# Custom raids mobs

1. In Unity's Project window, open or right-click the destination folder and choose
   **Create > Forge > Raids > Custom Mob**. Enter the mob's name in the inline
   naming field. This creates a reusable asset and matching `.c` and `.h` starter
   files in that folder. Spaces and punctuation in the name become underscores
   in source filenames and C symbols.
   For example, `Spitter` generates `mobSpitter_Create`, `mobSpitter_OnSpawn`
   and `mobSpitter_VTable`.
2. Import the mob's model into the map using its own OClass. Set that OClass on
   the asset's Normal variant. Configure render cost, collision dimensions,
   sprites, stats and rewards on the asset. Add variants as needed.
3. Add a Raids Mob Definition to the scene, select **Mob: Custom**, and assign
   the asset. Select it in a spawner as usual. Scene definitions can override
   stats, colors, drops and difficulty values independently.
4. Implement the mob in the generated C source. The starter stands in place,
   takes damage and dies through the standard raids systems. Replace its idle
   animation and add movement, attacks, sounds and death animations for your model.

## Sources and dependencies

The asset's Files list automatically copies and compiles C files and copies
headers. Use unique filenames within an asset; separate mob assets may reuse
filenames. Enabled definitions sharing an asset compile it and run its lifecycle
hooks once. Disabled definitions do not compile the asset.

Files are copied to `src/custommobs/<vtable symbol>/`. Headers are also exposed
under `include/custommobs/<vtable symbol>/` for other map modules. Within the mob,
include headers by filename. Include all required local C/header files in Files.
Do not also register those C files in CustomCodeGen or the map's automatic ModCode
source folder, or they will be compiled twice. The creation menu registers the
files on the asset for you.

Variants' Dependencies describe assets that Forge can extract from the game.
The main OClass can also have a game-extracted dependency if you use a stock model.
Additional OClasses lists already-imported map assets, such as custom projectiles.
Local models must be imported separately in every map that uses the mob. The
raids inspector reports missing local models without trying to extract them.

## Behavior and state

Behavior, action and parameter indices follow their asset list order. Keep C enums
in sync when changing those lists. The starter reserves parameters 0 and 1 for
Model Scale and Target Height. Scene size multipliers apply on top of them.
Configurable actions describe attack cooldown/probability slots; these are
separate from the mob's animation/state action IDs. The current limits remain
16 definitions per map, 8 configurable actions and 16 parameters per definition.

`mobCreateWithExtraVars(args, sizeof(MyMobVars_t))` allocates `MobPVar` plus aligned
extra state and writes the existing replicated spawn event at the authored spawn
position. `AdditionalMobVarsPtr` points to that extra state. Initialize it in
OnSpawn on every client; the runtime clears only the shared MobPVar. Keep fields
ordered by alignment, with vectors first and bytes last.

Optional InitFunctionName and CleanupFunctionName must name `void function(void)`
functions in the asset's sources. Init runs after the raids modules initialize;
reset module-owned runtime state there because raw map code does not initialize
BSS. Cleanup runs before raids cleanup and should release only external
registrations and malloc allocations. Map mobys and their PVars unload themselves.

Use existing ownership, movement and state synchronization helpers. Extra PVar
fields do not replicate automatically. Reserve custom events for state that cannot
be expressed through existing updates, and keep their rate and payload small.

## Review in Unity and in game

Create a custom mob, assign an imported model and configure its scale and idle
animation. Add two definitions using that asset with different difficulty stats,
plus a definition using a second custom asset and a built-in mob. Verify the
behavior dropdown, variant sprites and boss meter, and inspect generated config
and object lists. Each enabled asset should compile once without enabling an
unrelated built-in mob. Disable all definitions of one custom asset and verify
that its sources and lifecycle hooks disappear from the build.

Rebuild the map and check spawning, movement/position, incoming damage, death,
rewards and contract kills with two clients. Verify any custom mechanics across
ownership changes. This feature does not change the raids version or wire ABI.
