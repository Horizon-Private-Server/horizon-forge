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
    private static readonly string[] TargetTimeFields = {
        "TargetTimeMinutes", "TwoPlayerTargetTimeMinutes", "ThreePlayerTargetTimeMinutes",
        "FourPlayerTargetTimeMinutes", "FivePlayerTargetTimeMinutes"
    };

    private SerializedProperty _type;
    private SerializedProperty[] _countProperties;
    private SerializedProperty _difficulties;
    private SerializedProperty _bonusRewardFactor;
    private RaidsModeData _raidsData;
    private SerializedProperty _minCount, _maxCount, _countIncrement, _rewardRamp, _partyHeroLevelRamp;
    private SerializedProperty _heroXpRate, _classXpRate, _boltRate;
    private float _previewAverageHeroLevel = 50;
    private readonly Vector3[] _rewardCurvePoints = new Vector3[65];
    private int _rewardPreviewCount;
    private bool _rewardPreviewPinned;
    private bool _rewardCurveHovered;

    public override bool RequiresConstantRepaint() => _rewardCurveHovered && _type != null && (_type.intValue == (int)RaidsContractType.Kill || _type.intValue == (int)RaidsContractType.Task);

    private void OnEnable()
    {
        _type = serializedObject.FindProperty("Type");
        _countProperties = new[] {
            serializedObject.FindProperty("MobDefinitions"),
            serializedObject.FindProperty("MinHeroLevel"),
            serializedObject.FindProperty("MinCount"),
            serializedObject.FindProperty("MaxCount"),
            serializedObject.FindProperty("CountIncrement"),
            serializedObject.FindProperty("RewardRamp"),
            serializedObject.FindProperty("PartyHeroLevelRamp"),
            serializedObject.FindProperty("BaseXpPerCount"),
            serializedObject.FindProperty("BaseClassXpPerCount"),
            serializedObject.FindProperty("BaseBoltsPerCount")
        };
        _difficulties = serializedObject.FindProperty("Difficulties");
        _bonusRewardFactor = serializedObject.FindProperty("BonusRewardFactor");
        _minCount = serializedObject.FindProperty("MinCount");
        _maxCount = serializedObject.FindProperty("MaxCount");
        _countIncrement = serializedObject.FindProperty("CountIncrement");
        _rewardRamp = serializedObject.FindProperty("RewardRamp");
        _partyHeroLevelRamp = serializedObject.FindProperty("PartyHeroLevelRamp");
        _heroXpRate = serializedObject.FindProperty("BaseXpPerCount");
        _classXpRate = serializedObject.FindProperty("BaseClassXpPerCount");
        _boltRate = serializedObject.FindProperty("BaseBoltsPerCount");
    }

    public override void OnInspectorGUI()
    {
        serializedObject.Update();
        EditorGUILayout.PropertyField(_type);
        if ((_type.intValue == (int)RaidsContractType.Kill || _type.intValue == (int)RaidsContractType.Task))
        {
            foreach (var property in _countProperties)
            {
                if (_type.intValue == (int)RaidsContractType.Task && property.name == "MobDefinitions") continue;
                var label = _type.intValue == (int)RaidsContractType.Task
                    ? new GUIContent(ObjectNames.NicifyVariableName(property.name).Replace("Per Count", "Per Completion"), property.tooltip)
                    : new GUIContent(property.displayName, property.tooltip);
                EditorGUILayout.PropertyField(property, label, true);
            }
            DrawCountPreview();
        }
        else if (_type.intValue == (int)RaidsContractType.RaidCompletion)
        {
            DrawCompletionDifficulties();
        }
        serializedObject.ApplyModifiedProperties();
    }

    private string CountUnit => _type.intValue == (int)RaidsContractType.Task ? "completions" : "kills";

    private void DrawCountPreview()
    {
        var min = _minCount.intValue;
        var max = _maxCount.intValue;
        var increment = _countIncrement.intValue;
        var ramp = _rewardRamp.floatValue;
        var levelRamp = _partyHeroLevelRamp.floatValue;
        try
        {
            RaidsContractDef.ValidateCountScaling(min, max, increment, ramp, levelRamp);
            foreach (var rate in new[] { _heroXpRate.floatValue, _classXpRate.floatValue, _boltRate.floatValue })
                if (float.IsNaN(rate) || float.IsInfinity(rate) || rate < 0)
                    throw new InvalidOperationException("Reward rates must be finite and nonnegative.");
        }
        catch (InvalidOperationException exception)
        {
            _rewardCurveHovered = false;
            EditorGUILayout.HelpBox(exception.Message, MessageType.Error);
            return;
        }

        var options = (max - min) / increment + 1;
        var reachableMax = min + (options - 1) * increment;
        EditorGUILayout.Space();
        EditorGUILayout.LabelField("Computed Count Rewards", EditorStyles.boldLabel);
        EditorGUILayout.HelpBox($"{options:N0} possible counts: {min:N0} to {reachableMax:N0}, in steps of {increment:N0}. Reward = [min + (max - min) × t^{ramp:0.###}] × rate, where t = (count - min) / (max - min). Endpoint rewards stay fixed; equal min/max uses that fixed count. Whole rewards truncate and cap at {uint.MaxValue:N0}; Weapon XP is 30% of whole Hero XP.", MessageType.Info);
        if (reachableMax != max)
            EditorGUILayout.HelpBox($"Max Count {max:N0} is not reachable with this increment. The highest roll is {reachableMax:N0}.", MessageType.Warning);

        EditorGUILayout.BeginHorizontal();
        EditorGUILayout.LabelField("Total Reward", GUILayout.MinWidth(80));
        EditorGUILayout.LabelField($"Min ({min:N0} {CountUnit})", GUILayout.MinWidth(65));
        EditorGUILayout.LabelField($"Max ({reachableMax:N0} {CountUnit})", GUILayout.MinWidth(65));
        EditorGUILayout.EndHorizontal();
        var minHeroXp = RaidsContractDef.GetCountReward(min, min, max, ramp, _heroXpRate.floatValue);
        var maxHeroXp = RaidsContractDef.GetCountReward(reachableMax, min, max, ramp, _heroXpRate.floatValue);
        DrawCountRewardRange("Hero XP", minHeroXp, maxHeroXp);
        DrawCountRewardRange("Weapon XP", (uint)((ulong)minHeroXp * 3 / 10), (uint)((ulong)maxHeroXp * 3 / 10));
        DrawCountRewardRange("Class XP", RaidsContractDef.GetCountReward(min, min, max, ramp, _classXpRate.floatValue), RaidsContractDef.GetCountReward(reachableMax, min, max, ramp, _classXpRate.floatValue));
        DrawCountRewardRange("Bolts", RaidsContractDef.GetCountReward(min, min, max, ramp, _boltRate.floatValue), RaidsContractDef.GetCountReward(reachableMax, min, max, ramp, _boltRate.floatValue));
        DrawRewardCurve(min, max, increment, ramp);

        EditorGUILayout.Space();
        EditorGUILayout.LabelField("Count Probability", EditorStyles.boldLabel);
        _previewAverageHeroLevel = EditorGUILayout.Slider(new GUIContent("Average Hero Level", "Preview only. The server uses the average displayed Hero level of the current party."), _previewAverageHeroLevel, 1, 99);
        var low = RaidsContractDef.GetTargetCount(min, max, increment, 0.1, _previewAverageHeroLevel, levelRamp);
        var median = RaidsContractDef.GetTargetCount(min, max, increment, 0.5, _previewAverageHeroLevel, levelRamp);
        var high = RaidsContractDef.GetTargetCount(min, max, increment, 0.9, _previewAverageHeroLevel, levelRamp);
        EditorGUILayout.LabelField($"10th percentile: {low:N0}    Median: {median:N0}    90th: {high:N0}", EditorStyles.miniLabel);
        var medianHeroXp = RaidsContractDef.GetCountReward(median, min, max, ramp, _heroXpRate.floatValue);
        EditorGUILayout.LabelField($"Median rewards: {medianHeroXp:N0} Hero XP, {(ulong)medianHeroXp * 3 / 10:N0} Weapon XP", EditorStyles.miniLabel);
        EditorGUILayout.LabelField($"{RaidsContractDef.GetCountReward(median, min, max, ramp, _classXpRate.floatValue):N0} Class XP, {RaidsContractDef.GetCountReward(median, min, max, ramp, _boltRate.floatValue):N0} bolts", EditorStyles.miniLabel);
        DrawCountProbability(min, reachableMax, options, levelRamp);
        EditorGUILayout.HelpBox("Each bar shows the chance of rolling a count in that bucket. Positive ramp favors low counts below average Hero level 50 and high counts above it; negative ramp reverses this. Ramp 0 or level 50 gives equal probability to every count. Party size has no additional effect.", MessageType.Info);
    }

    private static void DrawCountRewardRange(string label, uint min, uint max)
    {
        EditorGUILayout.BeginHorizontal();
        EditorGUILayout.LabelField(label, GUILayout.MinWidth(80));
        EditorGUILayout.LabelField(min.ToString("N0"), GUILayout.MinWidth(65));
        EditorGUILayout.LabelField(max.ToString("N0"), GUILayout.MinWidth(65));
        EditorGUILayout.EndHorizontal();
    }

    private void DrawRewardCurve(int min, int max, int increment, float ramp)
    {
        if (min == max)
        {
            _rewardCurveHovered = false;
            return;
        }
        EditorGUILayout.LabelField("Reward Curve (before rates)", EditorStyles.boldLabel);
        var rect = GUILayoutUtility.GetRect(0, 100, GUILayout.ExpandWidth(true));
        var plot = new Rect(rect.x + 5, rect.y + 5, rect.width - 10, rect.height - 10);
        var currentEvent = Event.current;
        var hovered = currentEvent.type != EventType.MouseLeaveWindow && rect.Contains(currentEvent.mousePosition);
        if (hovered != _rewardCurveHovered || (hovered && currentEvent.type == EventType.MouseMove)) Repaint();
        _rewardCurveHovered = hovered;
        EditorGUIUtility.AddCursorRect(rect, MouseCursor.SlideArrow);

        if (hovered)
        {
            var position = Mathf.InverseLerp(plot.xMin, plot.xMax, currentEvent.mousePosition.x);
            var count = SnapRewardPreviewCount(min + (max - min) * (double)position, min, max, increment);
            if (currentEvent.type == EventType.MouseDown && currentEvent.button == 0)
            {
                _rewardPreviewCount = count;
                _rewardPreviewPinned = true;
                currentEvent.Use();
                Repaint();
            }
            else if (!_rewardPreviewPinned)
            {
                _rewardPreviewCount = count;
            }
        }
        _rewardPreviewCount = SnapRewardPreviewCount(_rewardPreviewCount, min, max, increment);

        if (Event.current.type == EventType.Repaint)
        {
            EditorGUI.DrawRect(rect, new Color(0.12f, 0.12f, 0.12f));
            for (var i = 0; i < _rewardCurvePoints.Length; ++i)
            {
                var count = min + (int)Math.Round((max - min) * i / (double)(_rewardCurvePoints.Length - 1));
                var x = (float)(count - min) / (max - min);
                var y = (float)((RaidsContractDef.GetRewardCount(count, min, max, ramp) - min) / (max - min));
                _rewardCurvePoints[i] = new Vector3(plot.x + x * plot.width, plot.yMax - y * plot.height);
            }
            var previousColor = Handles.color;
            Handles.color = new Color(0.3f, 0.85f, 0.5f);
            Handles.DrawAAPolyLine(2, _rewardCurvePoints);
            Handles.color = previousColor;

            var previewX = plot.x + (float)(_rewardPreviewCount - min) / (max - min) * plot.width;
            var previewY = plot.yMax - (float)((RaidsContractDef.GetRewardCount(_rewardPreviewCount, min, max, ramp) - min) / (max - min)) * plot.height;
            var markerColor = _rewardPreviewPinned ? new Color(1, 0.75f, 0.2f) : Color.white;
            EditorGUI.DrawRect(new Rect(previewX, plot.y, 1, plot.height), new Color(markerColor.r, markerColor.g, markerColor.b, 0.4f));
            EditorGUI.DrawRect(new Rect(previewX - 3, previewY - 3, 6, 6), markerColor);
        }
        EditorGUILayout.LabelField($"Left to right: {min:N0} to {max:N0} {CountUnit}; bottom to top: {min:N0} to {max:N0} reward count.", EditorStyles.wordWrappedMiniLabel);
        EditorGUILayout.LabelField("Hover to preview; click to pin or move the pin. Counts snap to the contract increment.", EditorStyles.wordWrappedMiniLabel);
        EditorGUILayout.BeginHorizontal();
        EditorGUILayout.LabelField($"{(_rewardPreviewPinned ? "Pinned" : "Preview")}: {_rewardPreviewCount:N0} {CountUnit}", EditorStyles.boldLabel);
        using (new EditorGUI.DisabledScope(!_rewardPreviewPinned))
        {
            if (GUILayout.Button("Unpin", EditorStyles.miniButton, GUILayout.Width(50)))
            {
                _rewardPreviewPinned = false;
                Repaint();
            }
        }
        EditorGUILayout.EndHorizontal();
        var heroXp = RaidsContractDef.GetCountReward(_rewardPreviewCount, min, max, ramp, _heroXpRate.floatValue);
        EditorGUILayout.LabelField("Hero XP", heroXp.ToString("N0"));
        EditorGUILayout.LabelField("Weapon XP", ((ulong)heroXp * 3 / 10).ToString("N0"));
        EditorGUILayout.LabelField("Class XP", RaidsContractDef.GetCountReward(_rewardPreviewCount, min, max, ramp, _classXpRate.floatValue).ToString("N0"));
        EditorGUILayout.LabelField("Bolts", RaidsContractDef.GetCountReward(_rewardPreviewCount, min, max, ramp, _boltRate.floatValue).ToString("N0"));
    }

    private static int SnapRewardPreviewCount(double count, int min, int max, int increment)
    {
        var steps = (max - min) / increment;
        var step = (int)Math.Round((count - min) / increment, MidpointRounding.AwayFromZero);
        return min + Math.Max(0, Math.Min(steps, step)) * increment;
    }

    private void DrawCountProbability(int min, int max, int options, float levelRamp)
    {
        var rect = GUILayoutUtility.GetRect(0, 130, GUILayout.ExpandWidth(true));
        var bars = Math.Min(options, 48);
        var cdfExponent = 1 / RaidsContractDef.GetCountRollExponent(_previewAverageHeroLevel, levelRamp);
        double peak = 0;
        for (var i = 0; i < bars; ++i)
            peak = Math.Max(peak, GetBucketProbability(i, bars, options, cdfExponent));
        if (Event.current.type == EventType.Repaint)
        {
            EditorGUI.DrawRect(rect, new Color(0.12f, 0.12f, 0.12f));
            var plot = new Rect(rect.x + 5, rect.y + 20, rect.width - 10, rect.height - 25);
            for (var i = 0; i < bars; ++i)
            {
                var height = (float)(GetBucketProbability(i, bars, options, cdfExponent) / peak) * plot.height;
                EditorGUI.DrawRect(new Rect(plot.x + plot.width * i / bars, plot.yMax - height,
                    Mathf.Max(1, plot.width / bars - 1), height), new Color(0.25f, 0.65f, 0.95f));
            }
            GUI.Label(new Rect(rect.x + 5, rect.y, rect.width - 10, 20), $"Peak bucket: {peak:P1}", EditorStyles.whiteMiniLabel);
        }
        EditorGUILayout.BeginHorizontal();
        GUILayout.Label(min.ToString("N0"), EditorStyles.miniLabel);
        GUILayout.FlexibleSpace();
        GUILayout.Label(bars == options ? $"Required {CountUnit}" : $"Required {CountUnit} ({bars} grouped buckets)", EditorStyles.miniLabel);
        GUILayout.FlexibleSpace();
        GUILayout.Label(max.ToString("N0"), EditorStyles.miniLabel);
        EditorGUILayout.EndHorizontal();
    }

    private static double GetBucketProbability(int index, int bars, int options, double exponent)
    {
        // The CDF is the inverse of the server's powered uniform roll, at discrete count boundaries.
        var start = index * options / bars;
        var end = (index + 1) * options / bars;
        return Math.Pow((double)end / options, exponent) - Math.Pow((double)start / options, exponent);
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
                EditorGUILayout.LabelField("Target Times by Party Size (minutes)", EditorStyles.boldLabel);
                EditorGUILayout.HelpBox("Each party size has an independent target. Unchecked party sizes inherit the solo target. Export rounds to whole seconds (maximum 18:12:15); a positive target always stays at least one second. Use 0 for full rewards without a time requirement.", MessageType.Info);
                var solo = defaults.TargetTimeMinutes;
                for (var party = 0; party < TargetTimeFields.Length; ++party)
                {
                    var defaultMinutes = party == 0 ? defaults.TargetTimeMinutes : solo;
                    UnityHelper.FloatOverride(difficulty, TargetTimeFields[party], defaultMinutes,
                        label: party == 0 ? "1 Player (solo)" : $"{party + 1} Players");
                    var time = difficulty.FindPropertyRelative(TargetTimeFields[party]);
                    var minutes = time.FindPropertyRelative("HasOverride").boolValue
                        ? time.FindPropertyRelative("OverrideValue").floatValue : defaultMinutes;
                    if (party == 0) solo = minutes;
                    var seconds = (double)minutes * 60;
                    if (float.IsNaN(minutes) || float.IsInfinity(minutes) || seconds < 0 || seconds > ushort.MaxValue)
                        EditorGUILayout.HelpBox($"{party + 1}-player target must be between 0 and 65535 seconds (18:12:15).", MessageType.Error);
                }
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
