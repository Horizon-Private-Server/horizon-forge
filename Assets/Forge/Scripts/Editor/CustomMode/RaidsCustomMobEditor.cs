using System;
using System.Collections.Generic;
using System.IO;
using System.Text.RegularExpressions;
using UnityEditor;
using UnityEditor.ProjectWindowCallback;
using UnityEngine;

[CustomEditor(typeof(RaidsCustomMob))]
public class RaidsCustomMobEditor : Editor
{
    public override void OnInspectorGUI()
    {
        serializedObject.Update();
        DrawPropertiesExcluding(serializedObject, "m_Script", "Config");
        EditorGUILayout.Space();
        EditorGUILayout.LabelField("Mob Defaults", EditorStyles.boldLabel);
        var config = serializedObject.FindProperty("Config");
        var child = config.Copy();
        var end = config.GetEndProperty();
        if (child.NextVisible(true))
        {
            do
            {
                if (SerializedProperty.EqualContents(child, end)) break;
                if (child.name != "Mob") EditorGUILayout.PropertyField(child, true);
            }
            while (child.NextVisible(false));
        }
        serializedObject.ApplyModifiedProperties();

        EditorGUILayout.HelpBox("Import each variant's model into the map under its OClass, or enable Is Empty Moby if its C code supplies visuals and collision from other classes. Variants can also declare dependencies extracted from the game. Behavior, action and parameter indices follow their list order and must match your C enums.", MessageType.Info);
        try
        {
            ((RaidsCustomMob)target).ValidateConfig();
        }
        catch (InvalidOperationException exception)
        {
            EditorGUILayout.HelpBox(exception.Message, MessageType.Error);
        }
    }

    [MenuItem("Assets/Create/Forge/Raids/Custom Mob")]
    public static void CreateCustomMob()
    {
        ProjectWindowUtil.StartNameEditingIfProjectWindowExists(0, CreateInstance<RaidsCustomMobNameEditAction>(),
            "CustomMob.asset", EditorGUIUtility.IconContent("ScriptableObject Icon").image as Texture2D, null);
    }

    public static void CreateCustomMobAtPath(string path)
    {
        if (string.IsNullOrEmpty(path)) return;
        var mobName = Path.GetFileNameWithoutExtension(path);
        var stem = Regex.Replace(mobName, "[^A-Za-z0-9_]", "_");
        var prefix = "mob" + stem;
        var sourcePath = Path.Combine(Path.GetDirectoryName(path), stem + ".c").Replace('\\', '/');
        var headerPath = Path.ChangeExtension(sourcePath, ".h");
        if (File.Exists(path) || File.Exists(sourcePath) || File.Exists(headerPath))
        {
            EditorUtility.DisplayDialog("Custom Mob", "The asset or its starter source files already exist. Choose a new filename.", "OK");
            return;
        }

        var templateFolder = Path.Combine(FolderNames.GetCodeGenFolder(RCVER.DL, "raids"), "templates");
        string Template(string extension) => File.ReadAllText(Path.Combine(templateFolder, "custommob." + extension + ".txt"))
            .Replace("__FILE__", stem).Replace("__PREFIX__", prefix + "_").Replace("__UPPER__", prefix.ToUpperInvariant());
        var source = Template("c");
        var header = Template("h");
        File.WriteAllText(sourcePath, source);
        File.WriteAllText(headerPath, header);
        AssetDatabase.ImportAsset(sourcePath);
        AssetDatabase.ImportAsset(headerPath);

        var mob = CreateInstance<RaidsCustomMob>();
        mob.name = mobName;
        mob.MobVTable = prefix + "_VTable";
        mob.Files.Add(AssetDatabase.LoadAssetAtPath<UnityEngine.Object>(sourcePath));
        mob.Files.Add(AssetDatabase.LoadAssetAtPath<UnityEngine.Object>(headerPath));
        mob.Config.Description = "Stationary, damageable starter mob. Implement movement, attacks and model-specific animations in the generated C source.";
        mob.Config.Parameters = new List<RaidsMobsScriptableObject.RaidsMobParameter>
        {
            new RaidsMobsScriptableObject.RaidsMobParameter
            {
                Name = "Model Scale",
                Description = "Native model scale before the scene definition's size multiplier. Must be positive.",
                DefaultValue = new RaidsDifficultyValues<string>("1")
            },
            new RaidsMobsScriptableObject.RaidsMobParameter
            {
                Name = "Target Height",
                Description = "Targeting height above the mob's origin, before the size multiplier.",
                DefaultValue = new RaidsDifficultyValues<string>("1")
            }
        };
        AssetDatabase.CreateAsset(mob, path);
        AssetDatabase.SaveAssets();
        ProjectWindowUtil.ShowCreatedAsset(mob);
    }
}

public class RaidsCustomMobNameEditAction : EndNameEditAction
{
    public override void Action(int instanceId, string pathName, string resourceFile)
    {
        RaidsCustomMobEditor.CreateCustomMobAtPath(pathName);
    }
}
