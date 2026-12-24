using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text.RegularExpressions;
using UnityEditor;
using UnityEngine;

public class RaidsCustomMob : ScriptableObject
{
    #region Configuration

    [Tooltip("C symbol exported by this mob's struct MobVTable.")]
    public string MobVTable;

    [Min(1), Tooltip("Relative rendering budget cost. Zombie uses 85; increase for more expensive models.")]
    public int RenderCost = 85;

    [Tooltip("C and header files compiled automatically when this mob is enabled in a map. Filenames must be unique within this asset. Local header includes use the filename.")]
    public List<UnityEngine.Object> Files = new List<UnityEngine.Object>();

    [Tooltip("Optional void function(void), called once after raids initializes. Reset any module-owned runtime state here.")]
    public string InitFunctionName;

    [Tooltip("Optional void function(void), called on map unload. Only release external registrations or malloc allocations.")]
    public string CleanupFunctionName;

    [Tooltip("Additional moby OClasses already imported into the map, such as custom projectiles. Game-extracted dependencies belong on each variant.")]
    public List<int> AdditionalOClasses = new List<int>();

    public RaidsMobsScriptableObject.RaidsMobsConfig Config = new RaidsMobsScriptableObject.RaidsMobsConfig
    {
        Mob = RaidsMob.Custom,
        Variants = new List<RaidsMobsScriptableObject.RaidsMobVariant>
        {
            new RaidsMobsScriptableObject.RaidsMobVariant { Name = "Normal" }
        },
        Behaviors = new List<RaidsMobsScriptableObject.RaidsMobBehavior>
        {
            new RaidsMobsScriptableObject.RaidsMobBehavior { Name = "Default" }
        }
    };

    #endregion

    #region Validation

    public void ValidateConfig()
    {
        ValidateSymbol(MobVTable, $"{name}: vtable");
        if (!string.IsNullOrWhiteSpace(InitFunctionName))
            ValidateSymbol(InitFunctionName, $"{name}: init function");
        if (!string.IsNullOrWhiteSpace(CleanupFunctionName))
            ValidateSymbol(CleanupFunctionName, $"{name}: cleanup function");

        if (RenderCost <= 0)
            throw new InvalidOperationException($"{name}: render cost must be positive.");
        if (Config == null || Config.Variants == null || Config.Variants.Count == 0)
            throw new InvalidOperationException($"{name}: add at least one variant.");
        if (Config.Actions == null || Config.Parameters == null || Config.Behaviors == null)
            throw new InvalidOperationException($"{name}: action, parameter and behavior lists must be initialized.");
        foreach (var variant in Config.Variants)
        {
            if (variant == null)
                throw new InvalidOperationException($"{name}: a variant is missing.");

            ValidateOClass(variant.OClass);
            foreach (var dependency in variant.Dependencies ?? new List<RaidsMobsScriptableObject.RaidsMobDependency>())
            {
                if (dependency == null)
                    throw new InvalidOperationException($"{name}: a dependency is missing.");

                ValidateOClass(dependency.OClass);
            }
        }

        if (AdditionalOClasses == null)
            throw new InvalidOperationException($"{name}: additional OClasses must be initialized.");
        foreach (var oclass in AdditionalOClasses)
            ValidateOClass(oclass);

        if (Config.Actions.Count > RaidsModeData.MAX_ACTIONS_PER_MOB || Config.Parameters.Count > RaidsModeData.MAX_PARAMS_PER_MOB)
            throw new InvalidOperationException($"{name}: mob config exceeds 8 actions or 16 parameters.");

        ValidateNonnegative(Config.AttackRadius, "attack radius");
        ValidateNonnegative(Config.HitRadius, "hit radius");
        ValidateNonnegative(Config.CollRadius, "collision radius");
        ValidateNonnegative(Config.VisionRange, "vision range");
        ValidateNonnegative(Config.ForceAggroRange, "force aggro range");
        ValidateNonnegative(Config.PeripheralVisionDegrees, "peripheral vision", 360);

        // runtime timers use 60 Hz ticks stored in byte/ushort fields
        ValidateNonnegative(Config.ReactionDelaySeconds, "reaction delay", byte.MaxValue / 60f);
        ValidateNonnegative(Config.AttackCooldownSeconds, "attack cooldown", ushort.MaxValue / 60f);
        ValidateNonnegative(Config.DamageCooldownSeconds, "damage cooldown", ushort.MaxValue / 60f);
        ValidateNonnegative(Config.OutOfSightDeAggroTime, "deaggro time", ushort.MaxValue / 60f);

        var filenames = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
        if (Files == null || Files.Count == 0)
            throw new InvalidOperationException($"{name}: assign the mob's C and header files.");

        foreach (var file in Files)
        {
            var path = file ? AssetDatabase.GetAssetPath(file) : null;
            if (string.IsNullOrEmpty(path) || !File.Exists(path))
                throw new InvalidOperationException($"{name}: a source file is missing.");

            var extension = Path.GetExtension(path);
            if (extension != ".c" && extension != ".h")
                throw new InvalidOperationException($"{name}: {path} must be a .c or .h file.");

            var filename = Path.GetFileName(path);
            if (!Regex.IsMatch(filename, @"\A[A-Za-z0-9_][A-Za-z0-9_.-]*\z") || !filenames.Add(filename))
                throw new InvalidOperationException($"{name}: source filenames must be unique and contain only letters, digits, underscores, dots or hyphens ({filename}).");
        }

        if (!Files.Any(x => Path.GetExtension(AssetDatabase.GetAssetPath(x)) == ".c"))
            throw new InvalidOperationException($"{name}: assign at least one C source file.");
    }

    public static void ValidateSymbol(string symbol, string label)
    {
        if (string.IsNullOrWhiteSpace(symbol) || !Regex.IsMatch(symbol.Trim(), @"\A[A-Za-z_][A-Za-z0-9_]*\z"))
            throw new InvalidOperationException($"{label} must be a C identifier.");
    }

    private void ValidateOClass(int oclass)
    {
        if (oclass <= 0 || oclass > ushort.MaxValue)
            throw new InvalidOperationException($"{name}: moby OClasses must be between 1 and {ushort.MaxValue}.");
    }

    private void ValidateNonnegative(float value, string label, float maximum = float.MaxValue)
    {
        if (float.IsNaN(value) || float.IsInfinity(value) || value < 0 || value > maximum)
            throw new InvalidOperationException($"{name}: {label} must be between 0 and {maximum}.");
    }

    #endregion

    #region Code Generation

    public static void ConfigureMobs(IEnumerable<RaidsMobDef> mobs, string buildFolder, CodeGenState state)
    {
        // scene definitions can share an asset; compile its sources and register its hooks once
        var assets = mobs
            .Where(x => x.isActiveAndEnabled && x.Mob == RaidsMob.Custom)
            .Select(x => x.CustomMob)
            .Distinct()
            .ToList();

        foreach (var asset in assets)
        {
            if (!asset)
                throw new InvalidOperationException("Assign a custom mob asset to every enabled custom mob definition.");

            asset.ValidateConfig();
        }

        if (assets.GroupBy(x => x.MobVTable.Trim(), StringComparer.OrdinalIgnoreCase).Any(x => x.Count() > 1))
            throw new InvalidOperationException("Custom mob assets in a map must use distinct vtable symbols, including on case-insensitive filesystems.");

        foreach (var asset in assets)
            asset.Configure(buildFolder, state);
    }

    public void Configure(string buildFolder, CodeGenState state)
    {
        ValidateConfig();

        // isolate sources so different mob types can reuse local filenames
        var folder = "custommobs/" + MobVTable.Trim();
        var sourceFolder = Path.Combine(buildFolder, FolderNames.CodeBuildSrcFolder, folder);
        var includeFolder = Path.Combine(buildFolder, FolderNames.CodeBuildIncludeFolder, folder);
        Directory.CreateDirectory(sourceFolder);
        Directory.CreateDirectory(includeFolder);

        foreach (var file in Files)
        {
            var path = AssetDatabase.GetAssetPath(file);
            var filename = Path.GetFileName(path);
            File.Copy(path, Path.Combine(sourceFolder, filename), true);

            // keep headers beside C files for local includes, and expose them to other map modules
            if (Path.GetExtension(path) == ".h")
                File.Copy(path, Path.Combine(includeFolder, filename), true);
            else
                state.ObjectFiles.Add($"{FolderNames.CodeBuildSrcFolder}/{folder}/{Path.GetFileNameWithoutExtension(path)}.o");
        }

        if (!string.IsNullOrWhiteSpace(InitFunctionName))
        {
            state.Declarations.Add($"void {InitFunctionName.Trim()}(void);");
            state.InitBody.Add($"{InitFunctionName.Trim()}();");
        }

        // custom cleanup may still need the raids systems that initialized before it
        if (!string.IsNullOrWhiteSpace(CleanupFunctionName))
        {
            state.Declarations.Add($"void {CleanupFunctionName.Trim()}(void);");
            state.CleanupBody.Insert(0, $"{CleanupFunctionName.Trim()}();");
        }
    }

    #endregion
}
