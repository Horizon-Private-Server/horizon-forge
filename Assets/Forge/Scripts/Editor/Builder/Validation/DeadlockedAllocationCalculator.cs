using System;
using System.Collections.Generic;
using System.IO;
using System.Text;
using UnityEngine;

// EE allocation arithmetic from NTSC-U LoadLevelData (004e9d18), the level
// parser (004ea128), world parser (004ee8f8), and gameplay parser (004ee560).
// This models the multiplayer custom-map loader, independently of custom mode.
public static class DeadlockedAllocationCalculator
{
    public const long SeparateCodeStart = 0x01B80000;
    public const long SeparateCodeEnd = 0x01BFF000;

    public sealed class Options
    {
        // InitMemSlots has two executable-dependent low-memory bases. Use the
        // larger one for the build report; callers with a captured layout can
        // supply the exact base (the inspected MP dump uses 00630000).
        public long MemoryBase = 0x00638000;
        public long RenderBufferBytes = 0x120000;
        public long UpperBoundary = 0x01BFF000;
        public int LocalPlayers = 1;
        public bool SeparateCodeFile;
    }

    public sealed class Allocation
    {
        public string Name;
        public long Start;
        public long End;
        public bool Temporary;
    }

    public sealed class Result
    {
        public readonly List<Allocation> Allocations = new List<Allocation>();
        public readonly List<string> Errors = new List<string>();
        public readonly List<string> Warnings = new List<string>();
        public readonly List<string> Notes = new List<string>();
        public long End;
        public long Limit;
        public bool Success => Errors.Count == 0;
        public string BudgetSummary => End > Limit
            ? $"{(End - Limit) / 1024.0:N2} KiB over maximum bounds"
            : $"{(Limit - End) / 1024.0:N2} KiB headroom";

        public string Format()
        {
            var text = new StringBuilder("Deadlocked multiplayer load allocation report\n");
            text.AppendLine($"Predicted persistent end: 0x{End:X8}; limit: 0x{Limit:X8}; {BudgetSummary}");
            text.AppendLine("Ranges are [start, end). Temporary ranges are reused during loading.");
            foreach (var a in Allocations)
                text.AppendLine($"0x{a.Start:X8}..0x{a.End:X8} {a.End - a.Start,12:N0} bytes  {a.Name}{(a.Temporary ? " (temporary)" : "")}");
            foreach (var error in Errors) text.AppendLine("ERROR: " + error);
            foreach (var warning in Warnings) text.AppendLine("WARNING: " + warning);
            foreach (var note in Notes) text.AppendLine("NOTE: " + note);
            text.AppendLine("Predicts native load allocations, not allocations made later by custom code or gameplay. Does not prove streaming decompression is safe at every intermediate input position.");
            return text.ToString();
        }
    }

    // Read the final artifact, not loose inputs that may be stale after a partial
    // build. The packer supplies the decompressed sections in a private folder.
    public static void ValidateBuild(ForgeBuilder.RebuildContext ctx, string binFolder, int baseMap)
    {
        if (ctx.RacVersion != RCVER.DL) return;
        var wad = Path.Combine(binFolder, FolderNames.GetLevelWadFilename(baseMap, RCVER.DL));
        var temporary = Path.Combine(Path.GetTempPath(), "forge-dl-allocation-" + Guid.NewGuid().ToString("N"));
        Directory.CreateDirectory(temporary);
        try
        {
            var status = PackerHelper.RunPacker(new[] { "unpack", "-i", wad, "-o", temporary }, true, out var output);
            if (status != PackerHelper.PACKER_STATUS_CODES.SUCCESS)
                throw new InvalidDataException($"Cannot calculate Deadlocked allocations: unpack returned {status}.\n{output}");

            var options = new Options { SeparateCodeFile = UsesSeparateCode(ctx) };
            var result = Calculate(File.ReadAllBytes(wad), ReadSection(temporary, "10"),
                ReadSection(temporary, "50"), ReadSection(temporary, "58"), ReadSection(temporary, "60"), options);
            if (baseMap < 40 || baseMap >= 80)
                result.Warnings.Add("This report uses the multiplayer custom-map memory layout. Native single-player transitions and mission allocations are not modeled.");

            var reportPath = Path.Combine(binFolder, "allocation-report.txt");
            File.WriteAllText(reportPath, result.Format());
            Debug.Log($"DL allocations: {result.BudgetSummary}. Report: {reportPath}");
            foreach (var warning in result.Warnings) Debug.LogWarning("DL allocations: " + warning);
            foreach (var error in result.Errors) Debug.LogError("DL allocations: " + error);
            if (!result.Success)
                throw new InvalidDataException($"Deadlocked allocation validation failed{(result.End > result.Limit ? $": {result.BudgetSummary}" : "")}. See {reportPath}.");
        }
        finally
        {
            Directory.Delete(temporary, true);
        }
    }

    private static byte[] ReadSection(string directory, string name)
    {
        var path = Path.Combine(directory, name + ".bin");
        if (!File.Exists(path)) path = Path.Combine(directory, name + ".wad");
        if (!File.Exists(path)) throw new InvalidDataException($"Missing unpacked DL section {name}.");
        var bytes = File.ReadAllBytes(path);
        // The packer keeps the .wad extension for decoded sections that will
        // be compressed again on pack. Only the WAD magic denotes compression.
        if (bytes.Length >= 3 && bytes[0] == 'W' && bytes[1] == 'A' && bytes[2] == 'D')
        {
            var decoded = Path.Combine(directory, name + ".decompressed.bin");
            var status = PackerHelper.RunPacker(new[] { "decompress", "-i", path, "-o", decoded }, true, out var output);
            if (status != PackerHelper.PACKER_STATUS_CODES.SUCCESS || !File.Exists(decoded))
                throw new InvalidDataException($"Cannot decompress DL section {name}: {status}.\n{output}");
            return File.ReadAllBytes(decoded);
        }
        return bytes;
    }

    private static bool UsesSeparateCode(ForgeBuilder.RebuildContext ctx)
    {
        var manager = UnityEngine.Object.FindObjectOfType<CodeManager>();
        if (!manager || !manager.Enabled) return false;
        if (ctx.SeparateCodeFile.HasValue) return ctx.SeparateCodeFile.Value;

        // When code regeneration is disabled, inspect the generated linker
        // configuration used by the existing code instead of rerunning hooks.
        var linkfile = Path.Combine(FolderNames.GetMapCodeBuildFolder(ctx.MapSceneName, RCVER.DL), "linkfile");
        return File.Exists(linkfile) && File.ReadAllText(linkfile).IndexOf("0x01B80000", StringComparison.OrdinalIgnoreCase) >= 0;
    }

    public static Result Calculate(byte[] level, byte[] metadata, byte[] assets, byte[] world, byte[] gameplay, Options options)
    {
        if (options == null) throw new ArgumentNullException(nameof(options));
        if (options.LocalPlayers < 1 || options.LocalPlayers > 4) throw new ArgumentOutOfRangeException(nameof(options.LocalPlayers));
        if (options.MemoryBase < 0 || options.RenderBufferBytes <= 0 || options.UpperBoundary > 0x02000000)
            throw new ArgumentOutOfRangeException(nameof(options));
        var result = new Result { Limit = options.SeparateCodeFile ? Math.Min(options.UpperBoundary, SeparateCodeStart) : options.UpperBoundary };
        var header = new Blob(level, "level WAD");
        var meta = new Blob(metadata, "asset metadata (10)");
        var asset = new Blob(assets, "expanded assets (50)");
        var instances = new Blob(world, "world instances (58)");
        var objects = new Blob(gameplay, "gameplay (60)");
        header.Require(0, 0x70);
        meta.Require(0, 0xb8);
        instances.Require(0, 0x24);
        objects.Require(0, 0x80);
        for (int i = 0x10; i <= 0x68; i += 8)
        {
            int length = header.Size(i + 4);
            // Empty level entries use -1 as their offset.
            if (length > 0) header.Require(header.Int(i), length);
        }

        var scratchEnd = options.MemoryBase + 2 * options.RenderBufferBytes;
        var assetStart = scratchEnd + 0x1C4500;
        if (assetStart >= options.UpperBoundary) throw new ArgumentOutOfRangeException(nameof(options), "Memory slots leave no room for assets.");
        var arena = new Arena(result, options, assetStart);
        arena.Add("Expanded assets", assets.LongLength);

        // 004ea128: optional full-terrain texture/occlusion tables.
        // These metadata fields address section 50, not metadata itself.
        // Terrain may begin at offset zero in the expanded asset block.
        int terrain = meta.Size(8);
        if (asset.Int(terrain + 4) != asset.Int(terrain + 12))
        {
            arena.Add("Full terrain texture table", meta.Size(0x30) * 0x10L, 1);
            arena.Add("Full terrain occlusion indices", asset.Size(terrain + 12) * 2L + 0x40);
        }
        int sprites = meta.Offset(0x70);
        if (sprites >= 0) arena.Add("Sprite definitions", meta.Short(sprites + 2) * 0x20L, 1);
        int remap = meta.Offset(0xb4);
        if (remap >= 0) arena.Add("Sound remapping", meta.Size(remap));

        long parsedAssetsEnd = arena.Position;
        AddWorld(arena, meta, asset, instances, options.LocalPlayers);
        AddGameplay(arena, objects);
        result.End = arena.Position;

        // Both world and gameplay expand into the two reusable rendering
        // buffers. Gameplay's packed bytes are stashed at their upper end
        // before world instances are decompressed (004eafxx).
        long gameplayPacked = header.Size(0x64);
        var stash = scratchEnd - Align(gameplayPacked, 0x100);
        Temporary(result, "Packed gameplay stash", stash, gameplayPacked);
        Temporary(result, "World decompression", options.MemoryBase, world.LongLength);
        Temporary(result, "Gameplay decompression", options.MemoryBase, gameplay.LongLength);
        if (stash < options.MemoryBase || options.MemoryBase + world.LongLength > stash)
            result.Errors.Add("World decompression overlaps the packed gameplay stash in the rendering buffers.");
        if (options.MemoryBase + gameplay.LongLength > scratchEnd)
            result.Errors.Add("Expanded gameplay exceeds the two rendering buffers and enters the lighting workspace.");

        // The native mission reserve is not stored in the custom .wad. This
        // placement deliberately omits it: crossing this optimistic address is
        // definitely bad, but staying below it is not a proof of staging safety.
        long wadBytes = Align((level.LongLength / 0x800 + 1) * 0x800, 0x1000);
        long highestWadStart = options.UpperBoundary - 0x100 - wadBytes;
        Temporary(result, "Packed WAD (highest possible placement; mission reserve excluded)", highestWadStart, wadBytes);
        var worldSource = highestWadStart + header.Size(0x58);
        var gameplaySource = highestWadStart + header.Size(0x60);
        long unreadStart = Math.Min(worldSource, gameplaySource);
        if (parsedAssetsEnd > unreadStart)
            result.Errors.Add("Expanded assets reach unread world/gameplay bytes even with no native mission reserve.");
        result.Notes.Add("Packed-WAD staging uses an optimistic upper placement; native mission-table reservations and streaming decompression need runtime verification.");
        result.Notes.Add($"Profile: memory base 0x{options.MemoryBase:X8}, rendering buffers 0x{options.RenderBufferBytes:X} each, {options.LocalPlayers} local view(s). Custom changes to native memory slots are not modeled.");
        if (options.LocalPlayers == 1) result.Notes.Add("Split-screen consumes additional world-instance memory; calculate with LocalPlayers > 1 to check those layouts.");
        if (result.Limit - result.End >= 0 && result.Limit - result.End < 0x40000)
            result.Warnings.Add("Less than 256 KiB of predicted persistent headroom remains.");
        return result;
    }

    private static void AddWorld(Arena arena, Blob meta, Blob assets, Blob world, int players)
    {
        // Tie classes supply a per-instance lighting allocation (004ee8f8).
        var tieLighting = new Dictionary<int, long>();
        int classes = meta.Offset(0x24);
        for (int i = 0; classes >= 0 && i < meta.Size(0x20); ++i)
        {
            int entry = checked(classes + i * 0x20);
            int model = meta.Size(entry);
            tieLighting[(short)meta.Int(entry + 4)] = ((assets.Short(model + 0x38) + 3L) >> 1) * 4;
        }

        int ties = world.Offset(8);
        int tieCount = ties >= 0 ? Math.Min(0xfff, world.Size(ties)) : 0;
        arena.Add("Tie instances", tieCount * 0x20L);
        arena.Add("Tie matrices", tieCount * 0x40L, 1);
        long lighting = 0;
        for (int i = 0; i < tieCount; ++i)
        {
            int oclass = (short)world.Int(checked(ties + 0x10 + i * 0x60));
            if (!tieLighting.TryGetValue(oclass, out var bytes))
                throw new InvalidDataException($"World tie class {oclass} has no corresponding asset definition.");
            lighting = checked(lighting + bytes);
        }
        arena.Add("Tie lighting", lighting);
        AddOcclusion(arena, world, 0x0c, "Tie occlusion");
        if (players >= 3) arena.Add("Third-view tie workspace", 0x80000, 1);
        if (players == 4) arena.Add("Fourth-view tie workspace", 0x80000, 1);
        for (int i = 1; i < players; ++i)
        {
            arena.Add($"View {i + 1} ties", tieCount * 0x20L);
            arena.Add($"View {i + 1} tie lists", 0x2000, 1);
        }

        int shrubs = world.Offset(0x14);
        int shrubCount = shrubs >= 0 ? world.Size(shrubs) : 0;
        arena.Add("Shrub instances", shrubCount * 0x20L);
        arena.Add("Shrub matrices", shrubCount * 0x40L, 1);
        arena.Add("Shrub lighting", shrubCount * 0x60L);
        AddOcclusion(arena, world, 0x18, "Shrub occlusion");
        // Sky absence bypasses this allocation in the native parser.
        int occlusion = world.Offset(0x1c);
        if (meta.Size(0x0c) != 0 && occlusion >= 0)
            arena.Add("World occlusion indices", world.Size(occlusion + 8) * 4L);
    }

    private static void AddOcclusion(Arena arena, Blob world, int headerOffset, string name)
    {
        int section = world.Offset(headerOffset);
        if (section < 0) return;
        arena.Add(name + " pointers", world.Size(section) * 4L);
        arena.Add(name + " data", world.Size(section + 4));
    }

    private static void AddGameplay(Arena arena, Blob game)
    {
        // World configuration has variable-length camera configuration before
        // its allocation settings. 004ec820 walks it rather than using a fixed
        // offset. g_gameType == 1 forces 500 dynamic mobys and 500 buffer bytes.
        long extraMobys = 0, buffer1 = 0, buffer3 = 0;
        int config = game.Offset(0);
        if (config >= 0)
        {
            int p = checked(config + (game.Int(config + 0x68) == 0 ? 0x7c : 0x5c + game.Size(config + 0x68) * 0x20));
            int cameraCount = game.Size(p + 4);
            p = checked(p + (cameraCount == 0 ? 0x20 : cameraCount * 0x10 + 0x20));
            extraMobys = game.Size(p + 4);
            buffer1 = game.Size(p + 8);
            buffer3 = game.Size(p + 0x10);
        }

        int cameras = game.Offset(4), sounds = game.Offset(8);
        int translations = game.Offset(0x0c); // selected language; header index 3 is US English
        if (translations >= 0) arena.Add("Language translations", Align(game.Size(translations + 4), 4));
        AddCount(arena, game, cameras, "Cameras", 0x20);
        AddCount(arena, game, sounds, "Ambient sounds", 0x90);

        int mobys = game.Offset(0x30);
        long mobyCount = mobys >= 0 ? game.Size(mobys) : 0;
        if (mobys >= 0)
        {
            long staticCount = mobyCount + extraMobys;
            arena.Add("Moby instances and dynamic reserve", (staticCount + 500) * 0x100, 1);
            arena.Add("Moby instance backup", mobyCount * 0x100, 1);
            arena.Add("Dynamic moby blocks", 500 * 0x100);
            arena.Add("Dynamic moby variable pointers", 500 * 4);
        }

        int pvarTable = game.Offset(0x40), pvarData = game.Offset(0x44);
        if (pvarTable >= 0 && pvarData >= 0)
        {
            long pvars = 0;
            pvars += PvarBytes(game, pvarTable, pvarData, cameras, 0x20, 0x1c);
            pvars += PvarBytes(game, pvarTable, pvarData, sounds, 0x90, 8);
            arena.Add("Camera and sound PVars", pvars, 1);
            long mobyPvars = 0;
            int entry = mobys >= 0 ? mobys + 0x10 : 0;
            for (int i = 0; i < mobyCount; ++i)
            {
                int size = game.Size(entry);
                if (size < 0x58) throw new InvalidDataException("Moby record is shorter than its PVar index field.");
                mobyPvars = checked(mobyPvars + PvarSize(game, pvarTable, pvarData, game.Int(entry + 0x50)));
                entry = checked(entry + size);
            }
            long pvarStart = arena.Position;
            arena.Add("Moby PVars", mobyPvars);
            // 004ee560 copies the entire aligned live PVar span, including
            // padding, into its restart backup.
            arena.Add("Moby PVar backup", arena.Position - pvarStart, 1);
        }

        arena.Add("Gameplay buffer 1", buffer1, 0x10);
        arena.Add("Gameplay buffer 2", 500, 0x10);
        arena.Add("Gameplay buffer 3", buffer3, 0x10);
        int groups = game.Offset(0x34);
        if (groups >= 0) arena.Add("Moby groups", game.Size(groups + 4));
        int shared = game.Offset(0x38);
        if (shared >= 0) arena.Add("Shared PVars", game.Size(shared));

        int splines = game.Offset(0x5c);
        if (splines >= 0)
        {
            int count = game.Size(splines);
            long dataBytes = game.Size(splines + 8);
            int data = checked(splines + game.Size(splines + 4));
            game.Require(data, dataBytes);
            for (int i = 0; i < count; ++i)
            {
                int relative = game.Size(checked(splines + 0x10 + i * 4));
                if (relative + 0x10L > dataBytes) throw new InvalidDataException("Spline header is outside its data block.");
                int points = game.Size(checked(data + relative));
                if (relative + 0x10L + points * 0x10L > dataBytes)
                    throw new InvalidDataException($"Spline {i} point count exceeds its data block.");
            }
            arena.Add("Splines", dataBytes);
        }
        int areas = game.Offset(0x60);
        if (areas >= 0)
        {
            arena.Add("Areas", game.Size(areas) * 0x20L);
            arena.Add("Area references", game.Size(areas + 8));
        }
        AddCount(arena, game, game.Offset(0x58), "Camera collision", 0x90);
        AddCount(arena, game, game.Offset(0x4c), "Cuboids", 0x80);
        AddCount(arena, game, game.Offset(0x50), "Spheres", 0x80);
        AddCount(arena, game, game.Offset(0x54), "Cylinders", 0x80);
        int misc = game.Offset(0x6c);
        if (misc >= 0) arena.Add("Gameplay scratch", game.Size(misc) + 0x4000L);
        arena.Add("Particle pool", 0x20000, 1);
        int volumes = game.Offset(0x74);
        if (volumes >= 0)
        {
            arena.AlignPosition(0x10);
            arena.Add("Volume definitions", game.Size(volumes), 1);
            int data = checked(volumes + 4);
            arena.Add("Volume runtime data", game.Size(data) * 0xe0L, 1);
        }
    }

    private static long PvarBytes(Blob game, int table, int data, int section, int stride, int indexOffset)
    {
        if (section < 0) return 0;
        long bytes = 0;
        for (int i = 0; i < game.Size(section); ++i)
            bytes = checked(bytes + PvarSize(game, table, data, game.Int(checked(section + 0x10 + i * stride + indexOffset))));
        return bytes;
    }

    private static long PvarSize(Blob game, int table, int data, int index)
    {
        if (index < 0) return 0;
        int entry = checked(table + index * 8);
        int offset = game.Size(entry), length = game.Size(entry + 4);
        game.Require(checked(data + offset), length);
        return length;
    }

    private static void AddCount(Arena arena, Blob data, int section, string name, int stride)
    {
        if (section >= 0) arena.Add(name, data.Size(section) * (long)stride);
    }

    private static long Align(long value, long alignment) => checked(value + alignment - 1) & -alignment;

    private static void Temporary(Result result, string name, long start, long bytes)
    {
        result.Allocations.Add(new Allocation { Name = name, Start = start, End = checked(start + bytes), Temporary = true });
        if (start < 0 || start + bytes > 0x02000000) result.Errors.Add(name + " is outside EE main memory.");
    }

    private sealed class Arena
    {
        private readonly Result result;
        private readonly Options options;
        public long Position;
        public Arena(Result result, Options options, long start) { this.result = result; this.options = options; Position = start; }
        public void AlignPosition(long alignment) { Position = Align(Position, alignment); }
        public void Add(string name, long bytes, int alignment = 0x40)
        {
            if (bytes < 0) throw new InvalidDataException("Negative allocation: " + name);
            long start = Position;
            Position = Align(checked(Position + bytes), alignment);
            if (Position == start) return;
            result.Allocations.Add(new Allocation { Name = name, Start = start, End = Position });
            if (start <= options.UpperBoundary && Position > options.UpperBoundary)
                result.Errors.Add($"{name} crosses native level memory boundary 0x{options.UpperBoundary:X8} by {Position - options.UpperBoundary:N0} bytes.");
            if (options.SeparateCodeFile && start < SeparateCodeEnd && Position > SeparateCodeStart)
                result.Errors.Add($"{name} overlaps separate map code at 0x{SeparateCodeStart:X8}..0x{SeparateCodeEnd:X8}.");
            if (Position > 0x02000000 && start <= 0x02000000)
                result.Errors.Add(name + " exceeds EE main memory.");
        }
    }

    private sealed class Blob
    {
        private readonly byte[] bytes;
        private readonly string name;
        public Blob(byte[] bytes, string name) { this.bytes = bytes ?? throw new ArgumentNullException(name); this.name = name; }
        public void Require(long offset, long length)
        {
            if (offset < 0 || length < 0 || offset > bytes.LongLength || length > bytes.LongLength - offset)
                throw new InvalidDataException($"{name}: range 0x{offset:X}+0x{length:X} is outside the section ({bytes.LongLength:N0} bytes).");
        }
        public int Int(int offset)
        {
            Require(offset, 4);
            return bytes[offset] | bytes[offset + 1] << 8 | bytes[offset + 2] << 16 | bytes[offset + 3] << 24;
        }
        public int Size(int offset)
        {
            int value = Int(offset);
            if (value < 0) throw new InvalidDataException($"{name}: negative size/count at 0x{offset:X}.");
            return value;
        }
        public int Short(int offset)
        {
            Require(offset, 2);
            int value = (short)(bytes[offset] | bytes[offset + 1] << 8);
            if (value < 0) throw new InvalidDataException($"{name}: negative count at 0x{offset:X}.");
            return value;
        }
        public int Offset(int headerOffset)
        {
            int value = Int(headerOffset);
            if (value == 0) return -1;
            Require(value, 4);
            return value;
        }
    }
}
