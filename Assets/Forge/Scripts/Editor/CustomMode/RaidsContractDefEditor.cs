using System;
using UnityEditor;
using UnityEngine;

[CustomEditor(typeof(RaidsContractDef))]
public class RaidsContractDefEditor : Editor
{
    private sealed class RewardField
    {
        public readonly string Name;
        public readonly Func<RaidsCompletionContractDefaults, uint> DefaultValue;

        public RewardField(string name, Func<RaidsCompletionContractDefaults, uint> defaultValue)
        {
            Name = name;
            DefaultValue = defaultValue;
        }
    }

    private static readonly GUIContent[] DifficultyLabels = {
        new GUIContent("1 Star", "Contract rewards for a successful 1-star raid completion."),
        new GUIContent("2 Stars", "Contract rewards for a successful 2-star raid completion."),
        new GUIContent("3 Stars", "Contract rewards for a successful 3-star raid completion."),
        new GUIContent("4 Stars", "Contract rewards for a successful 4-star raid completion."),
        new GUIContent("5 Stars", "Contract rewards for a successful 5-star raid completion.")
    };
    private static readonly GUIContent TotalHeader = new GUIContent("Full Rewards", "Total contract rewards earned when the target time is met, or on completion when the target time is disabled.");
    private static readonly RewardField[] TotalRewards = {
        new RewardField("TotalBolts", defaults => defaults.Bolts),
        new RewardField("TotalHeroXp", defaults => defaults.HeroXp),
        new RewardField("TotalWeaponXp", defaults => defaults.WeaponXp),
        new RewardField("TotalClassXp", defaults => defaults.ClassXp)
    };

    private SerializedProperty _type;
    private SerializedProperty[] _killProperties;
    private SerializedProperty _difficulties;
    private SerializedProperty _bonusRewardFactor;
    private RaidsModeData _raidsData;

    private void OnEnable()
    {
        _type = serializedObject.FindProperty("Type");
        _killProperties = new[] {
            serializedObject.FindProperty("MobDefinitions"),
            serializedObject.FindProperty("MinHeroLevel"),
            serializedObject.FindProperty("MinCount"),
            serializedObject.FindProperty("MaxCount"),
            serializedObject.FindProperty("BaseXpPerMob"),
            serializedObject.FindProperty("BaseClassXpPerMob"),
            serializedObject.FindProperty("BaseBoltsPerMob")
        };
        _difficulties = serializedObject.FindProperty("Difficulties");
        _bonusRewardFactor = serializedObject.FindProperty("BonusRewardFactor");
    }

    public override void OnInspectorGUI()
    {
        serializedObject.Update();
        EditorGUILayout.PropertyField(_type);
        if (_type.intValue == (int)RaidsContractType.Kill)
        {
            foreach (var property in _killProperties) EditorGUILayout.PropertyField(property, true);
        }
        else if (_type.intValue == (int)RaidsContractType.RaidCompletion)
        {
            DrawCompletionDifficulties();
        }
        serializedObject.ApplyModifiedProperties();
    }

    private void DrawCompletionDifficulties()
    {
        if (_difficulties.arraySize != DifficultyLabels.Length)
        {
            EditorGUILayout.HelpBox("Completion contracts require one section for each of the five star difficulties.", MessageType.Error);
            if (GUILayout.Button("Restore Five Difficulty Sections")) _difficulties.arraySize = DifficultyLabels.Length;
            return;
        }

        var rule = (RaidsContractDef)target;
        if (!_raidsData || _raidsData.gameObject.scene != rule.gameObject.scene)
        {
            _raidsData = null;
            foreach (var mode in UnityEngine.Object.FindObjectsOfType<RaidsModeData>(true))
                if (mode.gameObject.scene == rule.gameObject.scene) { _raidsData = mode; break; }
        }
        if (!_raidsData)
            EditorGUILayout.HelpBox("Add RaidsModeData to this scene to resolve the travel-cost and map-specific Class XP defaults.", MessageType.Warning);
        EditorGUILayout.PropertyField(_bonusRewardFactor);
        var factor = _bonusRewardFactor.floatValue;
        if (float.IsNaN(factor) || float.IsInfinity(factor) || factor < 0 || factor > 1)
            EditorGUILayout.HelpBox("Bonus reward factor must be finite and between 0 and 1.", MessageType.Error);
        else
            EditorGUILayout.HelpBox($"Completion earns {(1 - factor) * 100:0.##}% of the listed totals. Meeting the target time earns 100%. With the target disabled, completion earns 100%. Amounts round to whole units; completion Class XP rounds to the nearest 5, capped at the total. Unchecked fields use defaults.", MessageType.Info);
        for (var i = 0; i < DifficultyLabels.Length; ++i)
        {
            var difficulty = _difficulties.GetArrayElementAtIndex(i);
            var defaults = RaidsCompletionContractDifficulty.GetDefaults(i, _raidsData);
            EditorGUILayout.Space();
            difficulty.isExpanded = EditorGUILayout.BeginFoldoutHeaderGroup(difficulty.isExpanded, DifficultyLabels[i]);
            if (difficulty.isExpanded)
            {
                EditorGUI.indentLevel++;
                EditorGUILayout.LabelField(TotalHeader, EditorStyles.boldLabel);
                DrawRewards(difficulty, TotalRewards, defaults);

                EditorGUILayout.Space();
                UnityHelper.FloatOverride(difficulty, "TargetTimeMinutes", defaults.TargetTimeMinutes, label: "Target Time (minutes)");
                var time = difficulty.FindPropertyRelative("TargetTimeMinutes");
                var minutes = defaults.TargetTimeMinutes;
                if (time.FindPropertyRelative("HasOverride").boolValue)
                {
                    minutes = time.FindPropertyRelative("OverrideValue").floatValue;
                }
                if (float.IsNaN(minutes) || float.IsInfinity(minutes) || minutes < 0 || (double)minutes * 60000 > uint.MaxValue)
                    EditorGUILayout.HelpBox("Target time must be finite, nonnegative and fit in milliseconds. Use 0 to award the full reward on completion.", MessageType.Error);
                EditorGUI.indentLevel--;
            }
            EditorGUILayout.EndFoldoutHeaderGroup();
        }
    }

    private void DrawRewards(SerializedProperty difficulty, RewardField[] fields, RaidsCompletionContractDefaults defaults)
    {
        foreach (var field in fields)
        {
            var defaultValue = field.DefaultValue(defaults);
            UnityHelper.UInt32Override(difficulty, field.Name, defaultValue);
        }
    }
}
