# Raids bank

The bank modules handle account, inventory, progression, titles and consumables.
Shared C types live in `bank.h`; server models and serializers live under
`Horizon.Plugin.Deadlocked/CustomModes/Raids` in the server plugin repository.

## Source locations

- `bankinventory.c`: item names, rarity, inventory requests and optional icons.
- `banktitles.c/.h`: title names, colors, ownership checks and status requests.
- `bankconsumables.c/.h`: consumable mappings, action requests and local countdowns.
- `bankaccount.c`: account synchronization and the shared pending-action guard.
- `Assets/Maps/raids_hub/Source/rc4`: hub titles menu and vendor UI, relative to
  the Forge repository root.
- Server `Models/`: saved data, catalogs and rules. Feature request handlers
  live in the corresponding `RaidsCustomMode.*.cs` partial files; protocol
  requests live in `Messages/`.

## Inventory items

`RaidsInventoryItem_t` uses a shared header and a union for type-specific data.
Misc items use `MiscData.Type` and `Count`; consumables merge into one UID-backed
stack per type. Consumable stacks cannot be sold, equipped or upgraded.

To add a misc subtype, update the IDs in both C `bank.h` copies and the server
`Models/RaidsEnums.cs`, then add its name and validation. Optional texture
IDs belong in `bankGetItemTexIdOverride`; returning zero uses the default icon
in both the inventory grid and store.

For a new top-level item type, add its union payload, synchronize the type IDs
and serializer cases, and implement its inventory behavior. Keep serialization
and layout checks consistent across the client, patch and server.

## Titles

Title names and colors are private to `banktitles.c`; callers use
`bankGetTitleName` and `bankGetTitleColor`. The titles menu belongs to the hub.

To add a title:

1. Append its ID to both C title enums and the server's `Models/RaidsTitles.cs`.
   Keep existing IDs stable. Ownership supports **128 IDs**, including No Title.
2. Add its display name and color in `banktitles.c`.
3. Add its price to the hub's `titlesPrices` and the server's `TitlePrices`.
   Keep these prices in sync.
4. Add its server `TitleRequirements` entry. An empty list allows purchase
   without prerequisites; otherwise **all rules must pass**, with at most
   **four rules per title**. Owned titles remain freely equippable.

Requirement implementations live in server `Models/TitleRequirements/`. New
rules inherit `RaidsTitleRequirement` and supply a target, progress and
description. The existing status response carries eligibility for all titles
and all four requirement slots for the selected title, so new rule types do
not need client-side evaluation or a new protocol field. Lifetime upgrade and
loot counters live in `RaidsBank.PlayerStats`; map progress uses saved map stats.

Contract totals live in `RaidsBank.ContractStore`. Use
`RaidsContractsCompletedRequirement(count, mapFilename: ..., ruleName: ...)`;
omit both filters for all completions, or omit the rule for a map total. Rules
match exact names across tiers, such as `Arena Waves in One Run` on
`raids_catacrom` or `Leviathans` on `raids_sarathos`.
`RaidsContractsExpiredRequirement(count)` counts the player's own expired offers,
including those awaiting dismissal. Completions count when an eligible player
receives a reward receipt, rather than when rewards are claimed.

## Consumables

Purchases create regular inventory stacks. Activation consumes one unused item
immediately; an empty stack remains while its effect is active and is removed
once expired. Unused stock is preserved. Players can view stock and active time
in the inventory, and activate from either the inventory or vendor in the hub.
Double XP is reserved for alpha rewards, cannot be purchased or activated, and
only appears in the store when the player owns some.

Active effects use separate `RaidsPlayerConsumables_t` / `RaidsBank.Consumables`
state, outside the regularly synchronized account. The server saves absolute
UTC deadlines; the client displays remaining time. Timers continue in real time,
including while offline. Each activation adds 30 minutes, up to two hours per
effect.

To add a consumable, append its effect enum on both sides, add a misc subtype,
and register their mapping in `bankGetConsumableType` and server
`Models/RaidsConsumables.cs`. Effect indices and misc subtype IDs are separate.
Add its description, server price and effect behavior. Timer arrays and
serialization iterate over the effect enum; keep their counts synchronized.
Store prices, items and page names come from the server's `RaidsItemStore` and
`RaidsStorePage`.

## Synchronization constraints

Keep shared types in `bank.h` and the patch's `raids/include/bank.h` synchronized
with server models and serializers. Wire layouts and size checks belong beside
those definitions. Protocol changes require rebuilding the patch, server, hub
and raid maps together; bump the Raids Version only when explicitly requested.

Use `bankHasPendingAccountAction()` before starting a conflicting account action
and register new action types in that helper. `bankSendAccountToServer()` coalesces
saves requested during an action and flushes the current account from the bank
tick after reconciliation. World hops wait for `BankVTable.HasPendingAccountAction`
to clear before the final payout, save and map unload.
Initialize module request state explicitly on map load because raw map code
does not clear BSS. Action retries must reuse request IDs to avoid duplicate
charges or consumption.
