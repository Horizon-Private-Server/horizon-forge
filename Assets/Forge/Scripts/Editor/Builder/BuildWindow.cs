using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Threading;
using System.Threading.Tasks;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEditor.UIElements;
using UnityEngine;
using UnityEngine.UIElements;


public class BuildWindow : EditorWindow
{
    [Flags]
    enum ForgeBuildTargets
    {
        DL_NTSC = 1,
        UYA_NTSC = 2,
        RAC3_PAL = 4
    }

    static readonly Dictionary<ForgeBuildTargets, int> BuildTargetRacVersions = new Dictionary<ForgeBuildTargets, int>()
    {
        { ForgeBuildTargets.DL_NTSC, RCVER.DL },
        { ForgeBuildTargets.UYA_NTSC, RCVER.UYA },
        { ForgeBuildTargets.RAC3_PAL, RCVER.UYA },
    };

    static readonly Dictionary<ForgeBuildTargets, GameRegion> BuildTargetGameRegions = new Dictionary<ForgeBuildTargets, GameRegion>()
    {
        { ForgeBuildTargets.DL_NTSC, GameRegion.NTSC },
        { ForgeBuildTargets.UYA_NTSC, GameRegion.NTSC },
        { ForgeBuildTargets.RAC3_PAL, GameRegion.PAL },
    };

    // rebuild
    DropdownField dropdownBuildCode;
    Toggle toggleRebuildSky;
    Toggle toggleRebuildCollision;
    Toggle toggleRebuildTfrags;
    Toggle toggleRebuildTies;
    Toggle toggleRebuildShrubs;
    Toggle toggleRebuildMobys;
    Toggle toggleRebuildCuboidsSplinesAreas;
    Toggle toggleRebuildLighting;
    Toggle toggleRebuildSprites;
    Toggle toggleRebuildDZO;

    // pack
    Toggle togglePackAssets;
    Toggle togglePackWorldInstances;
    Toggle togglePackOcclusion;
    Toggle togglePackLevel;
    Toggle togglePackGameplay;
    Toggle togglePackSound;

    // games
    EnumFlagsField flagsGames;

    Toggle togglePatch;
    Toggle toggleCopy;
    Button buildButton;
    Button patchButton;

    [MenuItem("Forge/Builder/Open Build Window")]
    public static void CreateNewWindow()
    {
        var wnd = GetWindow<BuildWindow>();
        wnd.titleContent = new GUIContent("Builder");
    }

    public void CreateGUI()
    {
        // Each editor window contains a root VisualElement object
        VisualElement root = rootVisualElement;

        root.Clear();

        // VisualElements objects can contain other VisualElement following a tree hierarchy
        var titleLabel = new Label("Build Level");
        titleLabel.style.unityTextAlign = TextAnchor.MiddleCenter;
        titleLabel.style.fontSize = 18;
        root.BuildPadding();
        root.Add(titleLabel);
        root.BuildPadding();

        CreateGUI_Rebuild(root);
        root.BuildPadding();
        CreateGUI_Pack(root);
        root.BuildPadding();

        root.BuildPadding();
        CreateGUI_Build(root);

        ValidateControls();
    }

    void CreateGUI_Rebuild(VisualElement root)
    {
        root.BuildLabel("Rebuild");
        root.BuildPadding();

        CreateGUI_Dropdown(ref dropdownBuildCode, "Custom Code", new List<string>() { "Off", "Release", "Debug" }, 1);
        CreateGUI_Toggle(ref toggleRebuildSky, "Sky", true);
        CreateGUI_Toggle(ref toggleRebuildCollision, "Collision", true);
        CreateGUI_Toggle(ref toggleRebuildCuboidsSplinesAreas, "Cuboids/Splines/Areas/Cameras/Ambient Sounds", true);
        CreateGUI_Toggle(ref toggleRebuildDZO, "DZO", true);
        CreateGUI_Toggle(ref toggleRebuildMobys, "Mobys", true);
        CreateGUI_Toggle(ref toggleRebuildShrubs, "Shrubs", true);
        CreateGUI_Toggle(ref toggleRebuildTfrags, "Tfrags", true);
        CreateGUI_Toggle(ref toggleRebuildTies, "Ties", true);
        CreateGUI_Toggle(ref toggleRebuildLighting, "World Lighting", true);
        CreateGUI_Toggle(ref toggleRebuildSprites, "Sprites", true);
        
        root.Add(dropdownBuildCode);
        root.Add(toggleRebuildCollision);
        root.Add(toggleRebuildCuboidsSplinesAreas);
        root.Add(toggleRebuildDZO);
        root.Add(toggleRebuildMobys);
        root.Add(toggleRebuildShrubs);
        root.Add(toggleRebuildSky);
        root.Add(toggleRebuildSprites);
        root.Add(toggleRebuildTfrags);
        root.Add(toggleRebuildTies);
        root.Add(toggleRebuildLighting);
    }

    void CreateGUI_Pack(VisualElement root)
    {
        root.BuildLabel("Pack");
        root.BuildPadding();

        CreateGUI_Toggle(ref togglePackAssets, "Assets", true);
        CreateGUI_Toggle(ref togglePackWorldInstances, "World Instances", true);
        CreateGUI_Toggle(ref togglePackOcclusion, "Occlusion", true);
        CreateGUI_Toggle(ref togglePackLevel, "Level WAD", true);
        CreateGUI_Toggle(ref togglePackGameplay, "Gameplay WAD", true);
        CreateGUI_Toggle(ref togglePackSound, "Sound WAD", true);

        root.Add(togglePackAssets);
        root.Add(togglePackWorldInstances);
        root.Add(togglePackOcclusion);
        root.Add(togglePackLevel);
        root.Add(togglePackGameplay);
        root.Add(togglePackSound);
    }

    void CreateGUI_Build(VisualElement root)
    {
        var defaultGameFlags = SessionState.GetInt(nameof(flagsGames), (int)(ForgeBuildTargets.DL_NTSC | ForgeBuildTargets.UYA_NTSC | ForgeBuildTargets.RAC3_PAL));
        flagsGames = flagsGames ?? new EnumFlagsField("Game(s)", (ForgeBuildTargets)defaultGameFlags);
        flagsGames.RegisterValueChangedCallback((e) => { SessionState.SetInt(nameof(flagsGames), (int)(ForgeBuildTargets)e.newValue); ValidateControls(); });
        root.Add(flagsGames);

        CreateGUI_Toggle(ref togglePatch, "Patch ISO(s)", true);
        root.Add(togglePatch);

        CreateGUI_Toggle(ref toggleCopy, "Copy to Build Folder(s)", true);
        root.Add(toggleCopy);

        VisualElement buttonContainer = new VisualElement();
        buttonContainer.style.flexDirection = FlexDirection.Row;
        buttonContainer.style.flexGrow = 1;
        root.Add(buttonContainer);

        buildButton = new Button(OnBuild);
        buildButton.text = "Build";
        buildButton.style.flexGrow = 1;
        buildButton.style.maxHeight = 30;
        buttonContainer.Add(buildButton);

        patchButton = new Button(OnPatch);
        patchButton.text = "Repatch";
        patchButton.style.flexGrow = 1;
        patchButton.style.maxHeight = 30;
        buttonContainer.Add(patchButton);
    }

    void CreateGUI_Dropdown(ref DropdownField dropdown, string name, List<string> choices, int defaultIndex)
    {
        if (dropdown != null) return;

        var key = $"FORGE_BUILDER_{name}";
        dropdown = new DropdownField(name, choices, defaultIndex) { index = SessionState.GetInt(key, defaultIndex) };
        dropdown.RegisterValueChangedCallback((e) => SessionState.SetInt(key, choices.IndexOf(e.newValue)));
    }

    void CreateGUI_Toggle(ref Toggle toggle, string name, bool defaultValue)
    {
        if (toggle != null) return;

        var key = $"FORGE_BUILDER_{name}";
        toggle = new Toggle(name) { value = SessionState.GetBool(key, defaultValue) };
        toggle.RegisterValueChangedCallback((e) => SessionState.SetBool(key, e.newValue));
    }

    void ValidateControls()
    {
        var games = (ForgeBuildTargets)flagsGames.value;
        patchButton.SetEnabled(games != 0 && (games == ForgeBuildTargets.DL_NTSC || (games.HasFlag(ForgeBuildTargets.UYA_NTSC) ^ games.HasFlag(ForgeBuildTargets.RAC3_PAL))));
    }

    async void OnBuild()
    {
        if (await RebuildLevel(EditorSceneManager.GetActiveScene(), (ForgeBuildTargets)flagsGames.value))
        {
            if (toggleCopy.value) ForgeBuilder.CopyToBuildFolders(EditorSceneManager.GetActiveScene());
        }
    }

    void OnPatch()
    {
        var mapConfig = GameObject.FindObjectOfType<MapConfig>();
        if (!mapConfig)
        {
            EditorUtility.DisplayDialog("Cannot patch", $"Scene does not have a map config", "Ok");
            return;
        }

        var scene = EditorSceneManager.GetActiveScene();
        foreach (ForgeBuildTargets buildTarget in Enum.GetValues(typeof(ForgeBuildTargets)))
        {
            if (flagsGames.value.HasFlag(buildTarget))
            {
                var racVersion = BuildTargetRacVersions[buildTarget];
                var region = BuildTargetGameRegions[buildTarget];

                if (racVersion == RCVER.DL && !mapConfig.HasDeadlockedBaseMap()) continue;
                if (racVersion == RCVER.UYA && !mapConfig.HasUYABaseMap()) continue;

                PatchLevel(scene, racVersion, region);
            }
        }
    }

    async Task<bool> RebuildLevel(UnityEngine.SceneManagement.Scene scene, ForgeBuildTargets buildTargets)
    {
        if (scene == null || !scene.isLoaded) return false;

        var mapConfig = GameObject.FindObjectOfType<MapConfig>();
        if (!mapConfig)
        {
            EditorUtility.DisplayDialog("Cannot build", $"Scene does not have a map config", "Ok");
            return false;
        }

        var forceRebuildAll = false;
        var buildBothRC3Regions = buildTargets.HasFlag(ForgeBuildTargets.UYA_NTSC) && buildTargets.HasFlag(ForgeBuildTargets.RAC3_PAL);

        // rebuild
        foreach (ForgeBuildTargets buildTarget in Enum.GetValues(typeof(ForgeBuildTargets)))
        {
            if (!buildTargets.HasFlag(buildTarget)) continue;

            var racVersion = BuildTargetRacVersions[buildTarget];
            var region = BuildTargetGameRegions[buildTarget];
            var baseMap = racVersion == RCVER.DL ? (int)mapConfig.DLBaseMap : (int)mapConfig.UYABaseMap;

            var resourcesFolder = FolderNames.GetMapFolder(scene.name);
            var binFolder = FolderNames.GetMapBinFolder(scene.name, racVersion);

            // skip if not configured
            if (racVersion == RCVER.DL && !mapConfig.HasDeadlockedBaseMap()) continue;
            if (racVersion == RCVER.UYA && !mapConfig.HasUYABaseMap()) continue;

            // validate resources folder
            if (!Directory.Exists(resourcesFolder))
            {
                EditorUtility.DisplayDialog($"Cannot build (rc{racVersion} {region})", $"Scene does not have matching resources folder \"{scene.name}\"", "Ok");
                return false;
            }

            // validate level folder
            if (!Directory.Exists(binFolder))
            {
                // prompt user to import base maps again
                var baseMapsStr = (mapConfig.HasDeadlockedBaseMap() ? $"dl:{mapConfig.DLBaseMap} " : string.Empty) + (mapConfig.HasUYABaseMap() ? $"uya:{mapConfig.UYABaseMap}" : string.Empty);
                if (!EditorUtility.DisplayDialog($"Cannot build (rc{racVersion} {region})", $"Scene does not have matching level folder \"{scene.name}\".\n\nWould you like to rebuild the missing level folder from the base map ({baseMapsStr.Trim()})?", "Continue", "Cancel"))
                    return false;

                // extract base map(s) into level folder
                LevelImporterWindow importerWindow = new LevelImporterWindow();
                if (mapConfig.HasDeadlockedBaseMap())
                    importerWindow.ReimportBaseMap(mapConfig, (int)mapConfig.DLBaseMap, RCVER.DL);
                if (mapConfig.HasUYABaseMap())
                    importerWindow.ReimportBaseMap(mapConfig, (int)mapConfig.UYABaseMap, RCVER.UYA);

                // we have to do a full rebuild to write back the custom level data
                forceRebuildAll = true;
                //return false;
            }

            // validate build dir
            var buildPath = FolderNames.GetMapBuildFolder(scene.name, racVersion);
            if (!Directory.Exists(buildPath)) Directory.CreateDirectory(buildPath);

            var state = new BuildState(scene.name, racVersion, region);
            try
            {
                var ctx = new ForgeBuilder.RebuildContext()
                {
                    MapSceneName = scene.name,
                    RacVersion = racVersion,
                    Region = region,
                    IsFullRebuild = forceRebuildAll
                };

                // run generators
                UnityHelper.RunGeneratorsPreBake(BakeType.BUILD);

                // build list of mobys to export
                // start with default list of mobys
                // then add the mobys in the scene that aren't already in the list
                var mobysToExport = ctx.RacVersion == RCVER.DL ? mapConfig.DLMobysIncludedInExport.ToList() : mapConfig.UYAMobysIncludedInExport.ToList();
                var mobys = mapConfig.GetMobys(ctx.RacVersion);
                foreach (var moby in mobys)
                    if (!mobysToExport.Contains(moby.OClass))
                        mobysToExport.Add(moby.OClass);
                state.MobyOClasses.AddRange(mobysToExport);

                // pass to build hook
                IBuildHook.Run(state, BuildStateStage.BeforeBuild);
                ctx.MobyOClasses = state.MobyOClasses;

                // build dzo
                if (region == GameRegion.NTSC && racVersion == RCVER.DL)
                {
                    if (toggleRebuildDZO.value && buildTargets.HasFlag(ForgeBuildTargets.DL_NTSC)) await ForgeBuilder.BuildDZOFiles(scene);
                }

                // PAL is always built after NTSC
                // PAL only needs to be rebuilt with new PAL code segment
                // unless we didn't build the NTSC version previously, then rebuild
                if (region == GameRegion.PAL && buildBothRC3Regions)
                {
                    // we need to rebuild code if PAL otherwise we 
                    await ForgeBuilder.RebuildCode(ctx, resourcesFolder, binFolder, buildCodeGen: forceRebuildAll || dropdownBuildCode.index > 0, codeGenBuildDebug: dropdownBuildCode.index == 2); if (ctx.Cancel) return false;
                }
                else
                {
                    // always rebuild code
                    // to account for NTSC/PAL using different code segments
                    // we must always keep the build folder's code up-to-date
                    await ForgeBuilder.RebuildCode(ctx, resourcesFolder, binFolder, buildCodeGen: forceRebuildAll || dropdownBuildCode.index > 0, codeGenBuildDebug: dropdownBuildCode.index == 2); if (ctx.Cancel) return false;

                    if (forceRebuildAll || toggleRebuildSky.value) ForgeBuilder.RebuildSky(ctx, resourcesFolder, binFolder); if (ctx.Cancel) return false;
                    if (forceRebuildAll || toggleRebuildCollision.value) await ForgeBuilder.RebuildCollision(ctx, resourcesFolder, binFolder); if (ctx.Cancel) return false;
                    if (forceRebuildAll || toggleRebuildTfrags.value) ForgeBuilder.RebuildTfrags(ctx, resourcesFolder, binFolder); if (ctx.Cancel) return false;
                    if (forceRebuildAll || toggleRebuildTies.value) ForgeBuilder.RebuildTies(ctx, resourcesFolder, binFolder); if (ctx.Cancel) return false;
                    if (forceRebuildAll || toggleRebuildTies.value) ForgeBuilder.RebuildTieInstances(ctx, resourcesFolder, binFolder); if (ctx.Cancel) return false;
                    if (forceRebuildAll || toggleRebuildShrubs.value) await ForgeBuilder.RebuildShrubs(ctx, resourcesFolder, binFolder); if (ctx.Cancel) return false;
                    if (forceRebuildAll || toggleRebuildShrubs.value) ForgeBuilder.RebuildShrubInstances(ctx, resourcesFolder, binFolder); if (ctx.Cancel) return false;
                    if (forceRebuildAll || toggleRebuildMobys.value) ForgeBuilder.RebuildMobys(ctx, resourcesFolder, binFolder, state.MobyOClasses); if (ctx.Cancel) return false;
                    if (forceRebuildAll || toggleRebuildMobys.value) ForgeBuilder.RebuildMobyInstances(ctx, resourcesFolder, binFolder); if (ctx.Cancel) return false;
                    if (forceRebuildAll || toggleRebuildCuboidsSplinesAreas.value) ForgeBuilder.RebuildCuboids(ctx, resourcesFolder, binFolder); if (ctx.Cancel) return false;
                    if (forceRebuildAll || toggleRebuildCuboidsSplinesAreas.value) ForgeBuilder.RebuildSplines(ctx, resourcesFolder, binFolder); if (ctx.Cancel) return false;
                    if (forceRebuildAll || toggleRebuildCuboidsSplinesAreas.value) ForgeBuilder.RebuildCameras(ctx, resourcesFolder, binFolder); if (ctx.Cancel) return false;
                    if (forceRebuildAll || toggleRebuildCuboidsSplinesAreas.value) ForgeBuilder.RebuildAmbientSounds(ctx, resourcesFolder, binFolder); if (ctx.Cancel) return false;
                    if (forceRebuildAll || toggleRebuildCuboidsSplinesAreas.value) ForgeBuilder.RebuildAreas(ctx, resourcesFolder, binFolder); if (ctx.Cancel) return false;
                    if (forceRebuildAll || toggleRebuildLighting.value) ForgeBuilder.RebuildWorldLighting(ctx, resourcesFolder, binFolder); if (ctx.Cancel) return false;
                    if (forceRebuildAll || toggleRebuildSprites.value) ForgeBuilder.RebuildSprites(ctx, resourcesFolder, binFolder); if (ctx.Cancel) return false;
                }

                EditorUtility.ClearProgressBar();
                EditorUtility.DisplayProgressBar($"Rebuilding Level (rc{racVersion} {region})", "Packing", 0);

                // pass to build hook
                IBuildHook.Run(state, BuildStateStage.AfterBuild);

                PackerHelper.PACKER_PACK_OPS packOps = PackerHelper.PACKER_PACK_OPS.PACK_CODE;
                if (forceRebuildAll || togglePackOcclusion.value) packOps |= PackerHelper.PACKER_PACK_OPS.PACK_OCCLUSION;
                if (forceRebuildAll || togglePackWorldInstances.value) packOps |= PackerHelper.PACKER_PACK_OPS.PACK_WORLD_INSTANCES;
                if (forceRebuildAll || togglePackAssets.value) packOps |= PackerHelper.PACKER_PACK_OPS.PACK_ASSETS;
                if (forceRebuildAll || togglePackGameplay.value) packOps |= PackerHelper.PACKER_PACK_OPS.PACK_GAMEPLAY;
                if (forceRebuildAll || toggleRebuildSprites.value) packOps |= PackerHelper.PACKER_PACK_OPS.PACK_SPRITES;
                if (forceRebuildAll || togglePackLevel.value) packOps |= PackerHelper.PACKER_PACK_OPS.PACK_LEVEL_WAD;
                if (forceRebuildAll || togglePackSound.value) packOps |= PackerHelper.PACKER_PACK_OPS.PACK_SOUND_WAD;

                var result = PackerHelper.Pack(binFolder, baseMap, racVersion, packOps,
                    (p) => EditorUtility.DisplayProgressBar($"Rebuilding Level (rc{racVersion} {region})", "Packing", p),
                    occlusionBudgetBytes: OcclusionBakeSettings.GetBudgetBytes(scene));

                // pass to build hook
                IBuildHook.Run(state, BuildStateStage.AfterPack);

                if (result != PackerHelper.PACKER_STATUS_CODES.SUCCESS)
                {
                    Debug.LogError($"Pack returned {result}");
                    return false;
                }

                ForgeBuilder.RebuildMapFiles(ctx, resourcesFolder, binFolder);
                Debug.Log($"Rebuild (rc{racVersion} {region}) complete");

                if (togglePatch.value) PatchLevel(scene, racVersion, region);
            }
            catch (Exception ex)
            {
                Debug.LogError(ex);
                return false;
            }
            finally
            {
                // cleanup generators
                UnityHelper.RunGeneratorsPostBake(BakeType.BUILD);

                // pass to build hook
                IBuildHook.Run(state, BuildStateStage.Cleanup);

                EditorUtility.ClearProgressBar();
            }
        }

        return true;
    }

    void PatchLevel(UnityEngine.SceneManagement.Scene scene, int racVersion, GameRegion region)
    {
        if (scene == null) return;

        var mapConfig = GameObject.FindObjectOfType<MapConfig>();
        if (!mapConfig)
        {
            EditorUtility.DisplayDialog("Cannot patch", $"Scene does not have a map config", "Ok");
            return;
        }

        var settings = ForgeSettings.Load();
        if (settings == null)
        {
            EditorUtility.DisplayDialog("Cannot patch", $"Missing ForgeSettings", "Ok");
            return;
        }

        var baseMap = racVersion == RCVER.DL ? (int)mapConfig.DLBaseMap : (int)mapConfig.UYABaseMap;
        var isoPath = settings.PathToOutputDeadlockedIso;
        var cleanIsoPath = settings.PathToCleanDeadlockedIso;
        var regionExt = region == GameRegion.NTSC ? "" : ".pal";

        if (racVersion == RCVER.UYA)
        {
            if (region == GameRegion.NTSC)
            {
                isoPath = settings.PathToOutputUyaNtscIso;
                cleanIsoPath = settings.PathToCleanUyaNtscIso;
            }
            else if (region == GameRegion.PAL)
            {
                isoPath = settings.PathToOutputUyaPalIso;
                cleanIsoPath = settings.PathToCleanUyaPalIso;
            }
        }

        if (racVersion == RCVER.DL && !mapConfig.HasDeadlockedBaseMap())
        {
            return; // skip
        }

        if (racVersion == RCVER.UYA && !mapConfig.HasUYABaseMap())
        {
            return; // skip
        }

        // validate level folder
        var binFolder = FolderNames.GetMapBinFolder(scene.name, racVersion);
        if (!Directory.Exists(binFolder))
        {
            EditorUtility.DisplayDialog("Cannot patch", $"Scene does not have matching level folder \"{scene.name}\"", "Ok");
            return;
        }

        if (String.IsNullOrEmpty(isoPath))
        {
            EditorUtility.DisplayDialog("Cannot patch", $"Missing ForgeSettings PathToOutputIso for rc{racVersion} {region}", "Ok");
            return;
        }

        if (String.IsNullOrEmpty(cleanIsoPath))
        {
            EditorUtility.DisplayDialog("Cannot patch", $"Missing ForgeSettings PathToCleanIso for rc{racVersion} {region}", "Ok");
            return;
        }

        // ensure modded iso exists
        if (!File.Exists(isoPath))
        {
            // clean iso also doesn't exist, exit
            if (!File.Exists(cleanIsoPath))
            {
                EditorUtility.DisplayDialog("Cannot patch", $"Clean iso \"{cleanIsoPath}\" does not exist.", "Okay");
                return;
            }

            // clean iso exists, give option to create modded iso by copy
            if (!EditorUtility.DisplayDialog("Cannot patch", $"Output iso \"{isoPath}\" does not exist.\n\nWould you like to create it?", "Create", "Cancel"))
                return;

            try
            {
                // copy
                EditorUtility.DisplayProgressBar("Copying iso", $"{cleanIsoPath} => {isoPath}...\n\nThis may take awhile...", 0.5f);
                File.Copy(cleanIsoPath, isoPath, true);
            }
            finally
            {
                EditorUtility.ClearProgressBar();
            }
        }

        if (PackerHelper.Patch(binFolder, isoPath, cleanIsoPath, baseMap, racVersion) != PackerHelper.PACKER_STATUS_CODES.SUCCESS)
            Debug.LogError($"Unable to patch {isoPath}. Please make sure PCSX2 is paused/closed.");
        else
            Debug.Log($"{isoPath} patched!");

        // patch minimap
        var mapPath = Path.Combine(FolderNames.GetMapBuildFolder(scene.name, racVersion), $"{mapConfig.MapFilename}{regionExt}.map");
        if (File.Exists(mapPath))
            PackerHelper.PatchMinimap(isoPath, cleanIsoPath, mapPath, baseMap, racVersion);

        // patch transition
        var bgPath = Path.Combine(FolderNames.GetMapBuildFolder(scene.name, racVersion), $"{mapConfig.MapFilename}{regionExt}.bg");
        if (File.Exists(bgPath))
            PackerHelper.PatchTransitionBackground(isoPath, cleanIsoPath, bgPath, baseMap, racVersion);
    }

    static bool CancelProgressBar(ref bool cancel, string title, string info, float progress)
    {
        cancel |= EditorUtility.DisplayCancelableProgressBar(title, info, progress);
        //System.Threading.Thread.Sleep(1);
        return cancel;
    }

}
