using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;
using System.Threading.Tasks;
using UnityEditor;
using UnityEngine;
using UnityEngine.SceneManagement;
using UnityEngine.UIElements;

[CustomPropertyDrawer(typeof(DLMusicTracks))]
public class DLMusicTrackDrawer : PropertyDrawer
{
    private static readonly GUIContent[] Labels;
    private static readonly int[] TrackIds;

    static DLMusicTrackDrawer()
    {
        var tracks = Enum.GetValues(typeof(DLMusicTracks)).Cast<DLMusicTracks>()
            .Select(track => (Id: (int)track, Path: GetMenuPath(track)))
            .OrderBy(track => !track.Path.Contains("/"))
            .ThenBy(track => track.Path.Contains("/") ? track.Path : "", StringComparer.Ordinal)
            .ToArray();

        Labels = tracks.Select(track => new GUIContent(track.Path)).ToArray();
        TrackIds = tracks.Select(track => track.Id).ToArray();
    }

    private static string GetMenuPath(DLMusicTracks track)
    {
        var name = ObjectNames.NicifyVariableName(track.ToString());
        switch (track)
        {
            case DLMusicTracks.OnlineLobby:
            case DLMusicTracks.GameLobby:
                return $"Lobby/{name}";
            case DLMusicTracks.Victory:
            case DLMusicTracks.Loss:
                return name;
            case DLMusicTracks.MarauderAdvancedQualifier:
            case DLMusicTracks.AvengerTowerOfPower:
                return $"Dreadzone/{name}";
            case DLMusicTracks.KronosEnemiesAreSuchAGrind:
                return "Kronos/Enemies Are Such A Grind";
        }

        var split = name.StartsWith("Ghost Station ", StringComparison.Ordinal)
            ? "Ghost Station".Length
            : name.IndexOf(' ');
        return split < 0 ? name : name.Substring(0, split) + "/" + name.Substring(split + 1);
    }

    public override void OnGUI(Rect position, SerializedProperty property, GUIContent label)
    {
        EditorGUI.IntPopup(position, property, Labels, TrackIds, label);
    }
}

[CustomEditor(typeof(RaidsModeData))]
public class RaidsModeDataEditor : Editor
{
    private SerializedProperty m_DebugEnabledProperty;
    private SerializedProperty m_DebugMenuProperty;
    private SerializedProperty m_DebugPathProperty;
    private SerializedProperty m_DebugMoveProperty;
    private SerializedProperty m_PartyScalingProperty;
    private int m_PreviewPartySize = 3;
    private readonly Vector3[] m_PartyRampPoints = new Vector3[65];
    private bool m_PartyRampHovered;
    private bool m_PartyPreviewPinned;

    public override bool RequiresConstantRepaint() => m_PartyRampHovered;

    private void OnEnable()
    {
        m_DebugEnabledProperty = serializedObject.FindProperty("DebugEnabled");
        m_DebugMenuProperty = serializedObject.FindProperty("DebugMenu");
        m_DebugPathProperty = serializedObject.FindProperty("DebugPath");
        m_DebugMoveProperty = serializedObject.FindProperty("DebugMove");
        m_PartyScalingProperty = serializedObject.FindProperty("PartyScaling");
    }

    public override void OnInspectorGUI()
    {
        var manager = (target as RaidsModeData);
        base.OnInspectorGUI();

        serializedObject.Update();
        EditorGUILayout.Space();
        EditorGUILayout.PropertyField(m_DebugEnabledProperty, new GUIContent("Debug"));
        if (m_DebugEnabledProperty.boolValue)
        {
            EditorGUI.indentLevel++;
            EditorGUILayout.PropertyField(m_DebugMenuProperty, new GUIContent("Debug Menu", "Open with L1 + R1 + L2 + R2."));
            EditorGUILayout.PropertyField(m_DebugPathProperty, new GUIContent("Mob Pathfinding"));
            EditorGUILayout.PropertyField(m_DebugMoveProperty, new GUIContent("Mob Move"));
            EditorGUI.indentLevel--;
        }
        serializedObject.ApplyModifiedProperties();

        if (manager.MissionType == RaidsModeData.RAIDS_MISSION_TYPES.Raid)
        {
            serializedObject.Update();
            EditorGUILayout.Space();
            EditorGUILayout.LabelField("Class XP", EditorStyles.boldLabel);
            var rewards = serializedObject.FindProperty("ClassXpOverrides");
            var fields = new[] { "OneStar", "TwoStars", "ThreeStars", "FourStars", "FiveStars" };
            for (var difficulty = 0; difficulty < fields.Length; ++difficulty)
            {
                UnityHelper.Int32Override(rewards, fields[difficulty], RaidsModeData.DEFAULT_CLASS_XP_REWARDS[difficulty],
                    label: difficulty == 0 ? "1 Star" : $"{difficulty + 1} Stars",
                    tooltip: "Class XP awarded on successful raid completion. Leave unchecked for the normal reward; override with 0 for no completion XP.");
                var value = rewards.FindPropertyRelative(fields[difficulty]);
                if (value.FindPropertyRelative("HasOverride").boolValue && value.FindPropertyRelative("OverrideValue").intValue < 0)
                    EditorGUILayout.HelpBox("Class XP rewards must be nonnegative.", MessageType.Error);
            }
            serializedObject.ApplyModifiedProperties();
        }

        serializedObject.Update();
        DrawPartyScaling();
        serializedObject.ApplyModifiedProperties();

        if (manager.GetMobs().Count > 16)
            EditorGUILayout.HelpBox("Raids supports at most 16 mob definitions, including disabled mobs. Builds will be rejected until the count is reduced.", MessageType.Error);
        CheckForMissingMobAssets(manager);
    }

    private void DrawPartyScaling()
    {
        EditorGUILayout.Space();
        EditorGUILayout.LabelField("Spawner Party Scaling", EditorStyles.boldLabel);
        EditorGUILayout.HelpBox("Map defaults for all difficulties. Spawners can use these defaults, provide a custom profile, or disable scaling. Every factor starts at x1 for solo and reaches its configured value at five players. Ramp 0 disables scaling.", MessageType.Info);

        var fields = new[] { "Count", "Rate", "AliveLimit", "Health", "Damage", "Speed" };
        var rampProperty = m_PartyScalingProperty.FindPropertyRelative("Ramp");
        EditorGUILayout.PropertyField(rampProperty);
        foreach (var field in fields)
        {
            EditorGUILayout.PropertyField(m_PartyScalingProperty.FindPropertyRelative(field));
        }

        EditorGUILayout.Space();
        var ramp = rampProperty.floatValue;
        if (float.IsNaN(ramp) || float.IsInfinity(ramp) || ramp < 0)
        {
            m_PartyRampHovered = false;
            EditorGUILayout.HelpBox("Party scaling ramp must be finite and nonnegative.", MessageType.Error);
            return;
        }

        DrawPartyScalingCurve(ramp);
        EditorGUI.BeginChangeCheck();
        m_PreviewPartySize = EditorGUILayout.IntSlider("Preview Party Size", m_PreviewPartySize, 1, 5);
        if (EditorGUI.EndChangeCheck())
        {
            m_PartyPreviewPinned = true;
            Repaint();
        }

        var adjustment = RaidsPartyScaling.GetFactor(2, m_PreviewPartySize, ramp) - 1;
        EditorGUILayout.LabelField($"Adjustment toward five-player factors: {adjustment:P1}", EditorStyles.miniLabel);
        foreach (var field in fields)
        {
            var value = m_PartyScalingProperty.FindPropertyRelative(field).floatValue;
            if (float.IsNaN(value) || float.IsInfinity(value) || value < 0)
            {
                EditorGUILayout.HelpBox("Party scaling values must be finite and nonnegative.", MessageType.Error);
            }
            else
            {
                EditorGUILayout.LabelField($"{m_PreviewPartySize}-player {ObjectNames.NicifyVariableName(field)}", $"x{RaidsPartyScaling.GetFactor(value, m_PreviewPartySize, ramp):0.###}");
            }
        }
    }

    private void DrawPartyScalingCurve(float ramp)
    {
        EditorGUILayout.LabelField("Party Scaling Ramp", EditorStyles.boldLabel);
        var rect = GUILayoutUtility.GetRect(0, 130, GUILayout.ExpandWidth(true));
        var plot = new Rect(rect.x + 34, rect.y + 8, Mathf.Max(1, rect.width - 42), rect.height - 30);
        var currentEvent = Event.current;
        var hovered = currentEvent.type != EventType.MouseLeaveWindow && rect.Contains(currentEvent.mousePosition);
        if (hovered != m_PartyRampHovered || (hovered && currentEvent.type == EventType.MouseMove))
        {
            Repaint();
        }
        m_PartyRampHovered = hovered;
        EditorGUIUtility.AddCursorRect(rect, MouseCursor.SlideArrow);

        if (hovered)
        {
            var position = Mathf.InverseLerp(plot.xMin, plot.xMax, currentEvent.mousePosition.x);
            var partySize = Mathf.Clamp(1 + Mathf.RoundToInt(position * 4), 1, 5);
            if (currentEvent.type == EventType.MouseDown && currentEvent.button == 0)
            {
                m_PreviewPartySize = partySize;
                m_PartyPreviewPinned = true;
                currentEvent.Use();
                Repaint();
            }
            else if (!m_PartyPreviewPinned)
            {
                m_PreviewPartySize = partySize;
            }
        }

        if (currentEvent.type == EventType.Repaint)
        {
            EditorGUI.DrawRect(rect, new Color(0.12f, 0.12f, 0.12f));
            GUI.Label(new Rect(rect.x + 2, plot.y - 5, 32, 18), "100%", EditorStyles.whiteMiniLabel);
            GUI.Label(new Rect(rect.x + 2, plot.yMax - 12, 32, 18), "0%", EditorStyles.whiteMiniLabel);
            for (var partySize = 1; partySize <= 5; ++partySize)
            {
                var x = plot.x + (partySize - 1) / 4f * plot.width;
                EditorGUI.DrawRect(new Rect(x, plot.y, 1, plot.height), new Color(1, 1, 1, 0.12f));
                GUI.Label(new Rect(x - 5, plot.yMax + 3, 16, 18), partySize.ToString(), EditorStyles.whiteMiniLabel);
            }

            for (var i = 0; i < m_PartyRampPoints.Length; ++i)
            {
                var t = i / (double)(m_PartyRampPoints.Length - 1);
                var weight = ramp == 0 ? 0 : Math.Pow(t, ramp);
                m_PartyRampPoints[i] = new Vector3(plot.x + (float)t * plot.width, plot.yMax - (float)weight * plot.height);
            }
            var previousColor = Handles.color;
            Handles.color = new Color(0.3f, 0.85f, 0.5f);
            Handles.DrawAAPolyLine(2, m_PartyRampPoints);
            Handles.color = previousColor;

            for (var partySize = 1; partySize <= 5; ++partySize)
            {
                var x = plot.x + (partySize - 1) / 4f * plot.width;
                var y = plot.yMax - (RaidsPartyScaling.GetFactor(2, partySize, ramp) - 1) * plot.height;
                var selected = partySize == m_PreviewPartySize;
                var color = selected && m_PartyPreviewPinned ? new Color(1, 0.75f, 0.2f) : Color.white;
                if (selected)
                {
                    EditorGUI.DrawRect(new Rect(x, plot.y, 1, plot.height), new Color(color.r, color.g, color.b, 0.4f));
                }
                var size = selected ? 6 : 4;
                EditorGUI.DrawRect(new Rect(x - size / 2f, y - size / 2f, size, size), color);
            }
        }

        EditorGUILayout.LabelField("Party size (1–5) versus adjustment from solo to five-player settings.", EditorStyles.wordWrappedMiniLabel);
        EditorGUILayout.BeginHorizontal();
        EditorGUILayout.LabelField("Hover to preview; click to pin or move the pin.", EditorStyles.miniLabel);
        using (new EditorGUI.DisabledScope(!m_PartyPreviewPinned))
        {
            if (GUILayout.Button("Unpin", EditorStyles.miniButton, GUILayout.Width(50)))
            {
                m_PartyPreviewPinned = false;
                Repaint();
            }
        }
        EditorGUILayout.EndHorizontal();
    }

    private void CheckForMissingMobAssets(RaidsModeData raidsModeData)
    {
        var mobyDir = $"{FolderNames.GetMapFolder(SceneManager.GetActiveScene().name)}/{FolderNames.GetMapMobyFolder(RCVER.DL)}";
        var missingVariants = new List<RaidsMobsScriptableObject.RaidsMobVariant>();
        var mobs = raidsModeData.GetMobs().Where(x => x.isActiveAndEnabled).ToList();
        foreach (var mob in mobs)
        {
            var variant = mob.GetConfig()?.Variants?.ElementAtOrDefault(mob.Variant);
            if (variant == null)
            {
                EditorGUILayout.HelpBox($"Variant {mob.Variant} is not valid for {mob.Name} ({mob.Mob})", MessageType.Error);
                continue;
            }

            var dependencies = variant.Dependencies ?? new List<RaidsMobsScriptableObject.RaidsMobDependency>();
            var localOClasses = new List<int>();
            if (!variant.IsEmptyMoby)
                localOClasses.Add(variant.OClass);
            if (mob.Mob == RaidsMob.Custom && mob.CustomMob)
                localOClasses.AddRange(mob.CustomMob.AdditionalOClasses);
            foreach (var oclass in localOClasses.Distinct().Where(x => !dependencies.Any(d => d.OClass == x)))
            {
                if (!File.Exists(Path.Combine(mobyDir, $"{oclass}", "core.bin")))
                    EditorGUILayout.HelpBox($"{mob.Name}: import moby OClass {oclass} into this map. Local assets cannot be extracted from the game.", MessageType.Error);
            }

            foreach (var dependency in dependencies)
            {
                var mobyAssetPath = Path.Combine(mobyDir, $"{dependency.OClass}", "core.bin");
                if (!File.Exists(mobyAssetPath))
                {
                    missingVariants.Add(variant);
                    continue;
                }
            }
        }

        GUILayout.Space(40);
        if (missingVariants.Any())
        {
            EditorGUILayout.HelpBox($"Some mob mobys are not in your Map yet. Please use the button below to install them.", MessageType.Error);
            if (GUILayout.Button("Extract and Install"))
            {
                foreach (var variant in missingVariants)
                {
                    foreach (var dependency in variant.Dependencies)
                    {
                        ExtractAndInstallMoby(mobyDir, dependency.SourceMapId, dependency.SourceMissionId, dependency.OClass);
                    }
                }
            }
        }

        if (GUILayout.Button("Reinstall All Mobs"))
        {
            foreach (var mob in mobs)
            {
                var variant = mob.GetConfig()?.Variants?.ElementAtOrDefault(mob.Variant);
                if (variant == null) continue;

                foreach (var dependency in variant.Dependencies ?? new List<RaidsMobsScriptableObject.RaidsMobDependency>())
                {
                    ExtractAndInstallMoby(mobyDir, dependency.SourceMapId, dependency.SourceMissionId, dependency.OClass);
                }
            }
        }

    }

    private void ExtractAndInstallMoby(string destMobyFolder, DLMapIds map, int mission, int oclass)
    {
        try
        {
            EditorUtility.DisplayProgressBar($"Install Moby {oclass}", $"Preparing", 0);

            var forgeSettings = ForgeSettings.Load();
            var levelFolder = Path.Combine(FolderNames.GetTempFolder(), $"rc4-{(int)map}");
            var imports = new List<PackerImporterWindow.PackerAssetImport>();

            // reset temp folder
            if (Directory.Exists(levelFolder)) Directory.Delete(levelFolder, true);
            Directory.CreateDirectory(levelFolder);

            EditorUtility.DisplayProgressBar($"Install Moby {oclass}", $"Extracting {map}", 0.1f);
            if (PackerHelper.ExtractLevelWads(forgeSettings.PathToCleanDeadlockedIso, levelFolder, (int)map, RCVER.DL) != PackerHelper.PACKER_STATUS_CODES.SUCCESS)
                return;

            EditorUtility.DisplayProgressBar($"Install Moby {oclass}", $"Unpacking {map}", 0.2f);
            if (PackerHelper.DecompressAndUnpackLevelWad(Path.Combine(levelFolder, "core_level.wad"), levelFolder) != PackerHelper.PACKER_STATUS_CODES.SUCCESS)
                return;

            EditorUtility.DisplayProgressBar($"Install Moby {oclass}", $"Unpacking Sounds {map}", 0.3f);
            if (PackerHelper.UnpackSounds(Path.Combine(levelFolder, "sound.bnk"), Path.Combine(levelFolder, FolderNames.BinarySoundsFolder), RCVER.DL) != PackerHelper.PACKER_STATUS_CODES.SUCCESS)
                return;

            EditorUtility.DisplayProgressBar($"Install Moby {oclass}", $"Unpacking Assets {map}", 0.4f);
            if (PackerHelper.UnpackAssets(levelFolder, Path.Combine(levelFolder, FolderNames.BinaryAssetsFolder), RCVER.DL) != PackerHelper.PACKER_STATUS_CODES.SUCCESS)
                return;

            var mobyAssetPath = Path.Combine(levelFolder, FolderNames.BinaryMobyFolder, PackerHelper.GetAssetOClassFolderName(oclass));
            if (mission >= 0)
            {
                EditorUtility.DisplayProgressBar($"Install Moby {oclass}", $"Unpacking Mission #{mission}", 0.5f);
                var missionsPath = Path.Combine(levelFolder, FolderNames.BinaryMissionsFolder);
                PackerHelper.UnpackMission(missionsPath, mission);
                mobyAssetPath = Path.Combine(missionsPath, $"{mission:0000}", FolderNames.BinaryMobyFolder, PackerHelper.GetAssetOClassFolderName(oclass));
            }

            if (!Directory.Exists(mobyAssetPath))
            {
                Debug.LogError($"Unable to find moby class {oclass} in {map} (mission:{mission})");
                return;
            }

            EditorUtility.DisplayProgressBar($"Install Moby {oclass}", $"Preprocessing", 0.7f);
            PreprocessMoby(imports, levelFolder, mobyAssetPath, oclass, RCVER.DL);

            EditorUtility.DisplayProgressBar($"Install Moby {oclass}", $"Importing", 0.9f);
            ImportMoby(imports, destMobyFolder, mobyAssetPath, oclass, RCVER.DL, true);

            if (imports.Any())
                PackerImporterWindow.Import(imports, true);
        }
        finally
        {
            EditorUtility.ClearProgressBar();
        }
    }

    private void ImportMoby(List<PackerImporterWindow.PackerAssetImport> imports, string destMobyFolder, string srcMobyFolder, int oClass, int racVersion, bool overwrite)
    {
        // recreate moby asset dir
        var localMobyAssetDir = Path.Combine(destMobyFolder, oClass.ToString());
        if (Directory.Exists(localMobyAssetDir))
        {
            if (!overwrite) return;

            Directory.Delete(localMobyAssetDir, true);
        }
        Directory.CreateDirectory(localMobyAssetDir);

        // import sounds
        var soundsFolder = Path.Combine(srcMobyFolder, FolderNames.BinarySoundsFolder);
        if (Directory.Exists(soundsFolder))
        {
            var mobyAssetSoundsFolder = Path.Combine(localMobyAssetDir, FolderNames.SoundsFolder);
            if (!Directory.Exists(mobyAssetSoundsFolder)) Directory.CreateDirectory(mobyAssetSoundsFolder);

            var soundsInFolder = Directory.GetDirectories(soundsFolder);
            foreach (var soundFolder in soundsInFolder)
            {
                var idxStr = Path.GetFileName(soundFolder);
                if (Directory.Exists(soundFolder))
                {
                    PackerHelper.PackSound(soundFolder, Path.Combine(mobyAssetSoundsFolder, $"{idxStr}.sound"));
                }
            }
        }

        // add import
        imports.Add(new PackerImporterWindow.PackerAssetImport()
        {
            AssetFolder = srcMobyFolder,
            DestinationFolder = localMobyAssetDir,
            Name = oClass.ToString(),
            AssetType = FolderNames.MobyFolder,
            PrependModelNameToTextures = true,
            RacVersion = racVersion,
            AdditionalTags = new string[] { Constants.GameAssetTag[racVersion] }
        });
    }

    private void PreprocessMoby(List<PackerImporterWindow.PackerAssetImport> imports, string levelFolder, string srcMobyFolder, int oClass, int racVersion)
    {
        var parentMobyDir = Directory.GetParent(srcMobyFolder).FullName;

        // some mobys need to be tweaked before import
        // swarmers for example store animations in the Orange swarmer
        // so other swarmers need to be rebuilt with a copy of the Orange swarmer's animations
        switch (oClass)
        {
            // rebuild swarmer animations
            case 9877:
            case 9952:
                {
                    var orangeSwarmerOClass = 8273;
                    var orangeSwarmerMobyDir = Path.Combine(parentMobyDir, PackerHelper.GetAssetOClassFolderName(orangeSwarmerOClass));
                    if (!Directory.Exists(orangeSwarmerMobyDir)) orangeSwarmerMobyDir = Path.Combine(levelFolder, FolderNames.BinaryMobyFolder, PackerHelper.GetAssetOClassFolderName(orangeSwarmerOClass));
                    if (!Directory.Exists(orangeSwarmerMobyDir))
                    {
                        Debug.LogError($"Unable to find required swarmer {orangeSwarmerOClass} in {orangeSwarmerMobyDir}");
                        return;
                    }

                    var srcUnpackedDir = Path.Combine(orangeSwarmerMobyDir, "unpacked");
                    if (PackerHelper.UnpackMobyModel(Path.Combine(orangeSwarmerMobyDir, "moby.bin"), srcUnpackedDir, racVersion) != PackerHelper.PACKER_STATUS_CODES.SUCCESS)
                        return;

                    var dstUnpackedDir = Path.Combine(srcMobyFolder, "unpacked");
                    if (PackerHelper.UnpackMobyModel(Path.Combine(srcMobyFolder, "moby.bin"), dstUnpackedDir, racVersion) != PackerHelper.PACKER_STATUS_CODES.SUCCESS)
                        return;

                    var srcAnimationsDir = Path.Combine(srcUnpackedDir, FolderNames.BinaryMobyAnimationsFolder);
                    var dstAnimationsDir = Path.Combine(dstUnpackedDir, FolderNames.BinaryMobyAnimationsFolder);
                    if (Directory.Exists(dstAnimationsDir)) Directory.Delete(dstAnimationsDir, true);
                    if (!Directory.Exists(srcAnimationsDir))
                    {
                        Debug.LogError($"Required swarmer {orangeSwarmerOClass} missing animations");
                        return;
                    }

                    IOHelper.CopyDirectory(srcAnimationsDir, dstAnimationsDir);
                    if (PackerHelper.PackMobyModel(dstUnpackedDir, srcMobyFolder, racVersion) != PackerHelper.PACKER_STATUS_CODES.SUCCESS)
                        return;

                    var srcSoundsDir = Path.Combine(orangeSwarmerMobyDir, FolderNames.BinarySoundsFolder);
                    var dstSoundsDir = Path.Combine(srcMobyFolder, FolderNames.BinarySoundsFolder);
                    if (Directory.Exists(srcSoundsDir))
                    {
                        if (Directory.Exists(dstSoundsDir)) Directory.Delete(dstSoundsDir, true);
                        IOHelper.CopyDirectory(srcSoundsDir, dstSoundsDir);
                    }

                    break;
                }
        }
    }


}
