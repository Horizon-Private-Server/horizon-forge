# Inventory item types

`RaidsInventoryItem_t` has a shared header and a union for type-specific data.
Keep its definitions in `bank.h` and the patch's `raids/include/bank.h` in sync
with `RaidsInventoryItem` in the server's `CustomModes/RaidsCustomMode.cs`.

Each serialized item is 32 bytes: a 12-byte header and a 20-byte union payload.
`MiscData` uses two unsigned 32-bit values, `Type` and `Count`, followed by 12
padding bytes on the wire. `Count` is the quantity in this inventory entry;
entries have their own UIDs and are not automatically merged into stacks.

For example, future reward code can add three Double XP items to a bank:

```csharp
bank.Add(new RaidsInventoryItem
{
    Type = RaidsItemType.Misc,
    Notify = 1, // new
    MiscData = new RaidsInventoryItem.ItemMiscData
    {
        Type = RaidsMiscItemType.DoubleXp,
        Count = 3,
    },
});
```

The corresponding C payload is:

```c
RaidsInventoryItem_t item = {
  .Type = RAIDS_ITEM_MISC,
  .MiscData = { .Type = RAIDS_MISC_ITEM_DOUBLE_XP, .Count = 3 }
};
```

These are examples, not automatic grants. Double XP has no activation behavior
yet. Add matching subtype IDs to both C headers and the server enum, and names
to `bankGetItemName`, when introducing further misc items.

Inventory filter 0 is Misc; filters 1 through 8 remain weapon slots. The main
inventory supports misc names, quantities, rarity, favorites, paging, and selling
the entire entry. `Price` is the server-assigned sale value for the complete stack
and defaults to zero. The upgrader still uses only weapon filters. Misc items do
not occupy an equipped slot and cannot be equipped or upgraded.

For another top-level item type, add a union member, synchronize the C/C# type
IDs and serializer cases, implement bank naming and validation, and route its
inventory UI without interpreting another union member's fields. Update the
size/offset checks and all serializers together if its payload exceeds 20 bytes.
