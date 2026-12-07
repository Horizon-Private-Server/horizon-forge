using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;
using System.Text.RegularExpressions;
using UnityEngine;

public static class ControllerCodeGen
{
    // Owned by one build; Inspector edits and subsequent builds get fresh tables.
    public sealed class CallbackIndices
    {
        private readonly Lazy<Dictionary<string, int>> conditions;
        private readonly Lazy<Dictionary<string, int>> targets;

        public CallbackIndices(Moby[] mobys)
        {
            conditions = new Lazy<Dictionary<string, int>>(() => CreateIndices(GetNames(true, mobys)));
            targets = new Lazy<Dictionary<string, int>>(() => CreateIndices(GetNames(false, mobys)));
        }

        private static Dictionary<string, int> CreateIndices(string[] names)
        {
            var indices = new Dictionary<string, int>(StringComparer.Ordinal);
            for (int i = 0; i < names.Length; ++i)
                indices.Add(names[i], i + 1);
            return indices;
        }

        public int GetIndex(string name, bool condition)
        {
            if (string.IsNullOrWhiteSpace(name)) return 0;
            var indices = condition ? conditions.Value : targets.Value;
            if (!indices.TryGetValue(name.Trim(), out var index))
                throw new InvalidOperationException($"Controller callback '{name}' is not in this map's callback table.");
            return index;
        }
    }

    public static string[] GetNames(bool condition)
    {
        var mapConfig = GameObject.FindObjectOfType<MapConfig>();
        if (!mapConfig) return Array.Empty<string>();

        return GetNames(condition, mapConfig.GetMobys(RCVER.DL));
    }

    private static string[] GetNames(bool condition, IEnumerable<Moby> mobys)
    {
        // keep callback indices consistent between pvars and generated tables
        var names = new SortedSet<string>(StringComparer.Ordinal);
        foreach (var moby in mobys)
        {
            var overlay = moby.GetPVarOverlay();
            if (overlay == null) continue;

            foreach (var path in overlay.GetPVarPaths(moby))
            {
                var field = overlay.GetPVarMetadata(path)?.Field;
                var expectedDataType = condition ? "controllerconditionfunction" : "controllertargetfunction";
                if (field?.DataType?.ToLowerInvariant() != expectedDataType) continue;

                var parent = path.Substring(0, path.LastIndexOf('.'));
                if (field.DisplayIf != null && !field.DisplayIf.All(x => x.IsMatch(overlay, moby, field, parent))) continue;

                var name = moby.GetPVarValues()[path]?.Trim();
                if (string.IsNullOrEmpty(name)) continue;

                if (!Regex.IsMatch(name, @"^[A-Za-z_][A-Za-z0-9_]*$"))
                    throw new InvalidOperationException($"Invalid controller function '{name}' on {moby.name} ({path}).");

                names.Add(name);
            }
        }

        return names.ToArray();
    }

    public static int GetIndex(string name, bool condition, CallbackIndices cachedIndices = null)
    {
        if (cachedIndices != null) return cachedIndices.GetIndex(name, condition);
        if (string.IsNullOrWhiteSpace(name)) return 0;

        var index = Array.IndexOf(GetNames(condition), name.Trim());
        if (index < 0)
            throw new InvalidOperationException($"Controller callback '{name}' is not in this map's callback table.");

        // index zero is reserved for unassigned callbacks
        return index + 1;
    }

    public static void Generate(string srcFolder, CodeGenState state)
    {
        var conditions = GetNames(true);
        var targets = GetNames(false);
        if (conditions.Intersect(targets).Any())
            throw new InvalidOperationException("A controller function cannot be used with both condition and target signatures.");

        var sb = new StringBuilder("#include \"controller.h\"\n\n");

        // declare referenced functions
        foreach (var name in conditions)
            sb.AppendLine($"extern void {name}(struct ControllerConditionCallbackArgs* args);");
        foreach (var name in targets)
            sb.AppendLine($"extern void {name}(struct ControllerTargetCallbackArgs* args);");

        // write callback tables
        sb.AppendLine("ControllerConditionCallback controllerConditionCallbacks[] = {");
        sb.AppendLine("  0,");
        foreach (var name in conditions)
            sb.AppendLine($"  &{name},");
        sb.AppendLine("};");

        sb.AppendLine("ControllerTargetCallback controllerTargetCallbacks[] = {");
        sb.AppendLine("  0,");
        foreach (var name in targets)
            sb.AppendLine($"  &{name},");
        sb.AppendLine("};");

        sb.AppendLine($"const u32 controllerConditionCallbackCount = {conditions.Length + 1};");
        sb.AppendLine($"const u32 controllerTargetCallbackCount = {targets.Length + 1};");

        File.WriteAllText(Path.Combine(srcFolder, "controllercallbacks.c"), sb.ToString());
        state.ObjectFiles.Add($"{FolderNames.CodeBuildSrcFolder}/controllercallbacks.o");
    }
}
