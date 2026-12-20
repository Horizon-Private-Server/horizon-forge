using System;
using System.Collections;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;
using UnityEditor;
using UnityEngine;
using UnityEngine.Serialization;

public class RaidsModeData : CustomModeData, ICodeGen, IBuildHook
{
    public static readonly int RAIDS_VERSION = 16;
    public const int MAX_ACTIONS_PER_MOB = 8;
    public const int MAX_PARAMS_PER_MOB = 16;
    public static readonly int[] DEFAULT_CLASS_XP_REWARDS = new int[] { 250, 750, 2000, 4000, 7000 };
    [NonSerialized] private SpriteContainer _buildSprites;
    private const string QUAD_ICON_PATH = "Assets/Forge/Textures/Raids/quad.png";
    private const string SHIELD_ICON_PATH = "Assets/Forge/Textures/Raids/shield.png";
    private const string ENERGY_SHIELD_ICON_PATH = "Assets/Forge/Textures/Raids/energy-shield.png";
    private const string SHIELD_FIELD_ICON_PATH = "Assets/Forge/Textures/Raids/shield-field.png";
    private const string DAMAGE_FIELD_ICON_PATH = "Assets/Forge/Textures/Raids/damage-field.png";

    public static readonly int MOB_SPAWNER_OCLASS = 0x4001;
    public static readonly int NPC_OCLASS = 0x4006;
    public static readonly int GOLDBOLT_OCLASS = 0x400E;
    public static readonly int SKILLFIELD_OCLASS = 0x4013;
    public static readonly int DIALOGSEQUENCE_OCLASS = 0x4015;
    public static readonly int REWARD_BANK_OCLASS = 0x4019;

    public enum RAIDS_MISSION_TYPES
    {
        Hub,
        OpenWorld,
        Raid,
        Minigame = 3
    }

    public override DLCustomModeIds CustomMode => DLCustomModeIds.Raids;
    public override bool IsEnabled => Enabled && this.isActiveAndEnabled;
    public int CodeGenOrder => 99999999;
    public int BuildHookOrder => 0;

    public bool Enabled = true;
    public RAIDS_MISSION_TYPES MissionType = RAIDS_MISSION_TYPES.OpenWorld;
    [Tooltip("How much of the render budget to allocate for the map.\n\nThe larger the number, the more mob billboards (shellshock) will appear.")] public int MapBaseComplexity = 5000;
    [Tooltip("Minimum player level required to visit planet.")] public uint MinLevelRequired = 0;
    public int Cost1Star = 0;
    public int Cost2Star = 0;
    public int Cost3Star = 0;
    public int Cost4Star = 0;
    public int Cost5Star = 0;
    [Min(0), Tooltip("Multiplier for bolt rewards from all mobs on this map.")]
    public float MobBoltsMultiplier = 1;
    [Min(0), Tooltip("Multiplier for hero and weapon XP rewards from all mobs on this map.")]
    public float MobXpMultiplier = 1;
    [HideInInspector] public RaidsDifficultyValues<Int32Override> ClassXpOverrides = new RaidsDifficultyValues<Int32Override>();
    [HideInInspector] public RaidsPartyScaling PartyScaling = new RaidsPartyScaling();

    [HideInInspector] public bool DebugEnabled;
    [HideInInspector] public bool DebugMenu;
    [HideInInspector] public bool DebugPath;
    [HideInInspector] public bool DebugMove;

    [Header("Music")]
    public bool OverrideTrackList = false;
    public List<DLMusicTracks> TrackWhitelist = new List<DLMusicTracks>();

    public int GetClassXpReward(int difficulty)
    {
        if (difficulty < 0 || difficulty >= 5) throw new ArgumentOutOfRangeException(nameof(difficulty));
        if (MissionType != RAIDS_MISSION_TYPES.Raid) return 0;

        var reward = ClassXpOverrides.Get(difficulty).GetValue(DEFAULT_CLASS_XP_REWARDS[difficulty]);
        if (reward < 0)
            throw new InvalidOperationException($"Class XP reward must be nonnegative ({difficulty + 1} stars).");
        return reward;
    }

    public T[] GetDefinitions<T>() where T : Component
    {
        return HierarchicalSorting.Sort(FindObjectsOfType<T>(true));
    }

    // Disabled/inactive mobs retain their index slots for spawner PVars.
    public List<RaidsMobDef> GetMobs()
    {
        return GetDefinitions<RaidsMobDef>().ToList();
    }

    public List<RaidsZoneDef> GetZones()
    {
        return GetDefinitions<RaidsZoneDef>().Where(x => x.isActiveAndEnabled).ToList();
    }

    public List<RaidsChallengeDef> GetChallenges()
    {
        return GetDefinitions<RaidsChallengeDef>().Where(x => x.isActiveAndEnabled).ToList();
    }

    public List<RaidsContractDef> GetContractRules()
    {
        return GetDefinitions<RaidsContractDef>().Where(x => x.isActiveAndEnabled).ToList();
    }

    public List<RaidsStatDef> GetStats()
    {
        return GetDefinitions<RaidsStatDef>().Where(x => x.isActiveAndEnabled).ToList();
    }

    public Dictionary<string, long> GetStatOptions()
    {
        return GetDefinitionOptions(GetStats().Select(x => $"{x.Name} ({x.StorageKey})").ToList());
    }

    private void ValidateDefinitionLimits()
    {
        if (float.IsNaN(MobBoltsMultiplier) || float.IsInfinity(MobBoltsMultiplier) || MobBoltsMultiplier < 0)
            throw new InvalidOperationException("Mob bolts multiplier must be finite and nonnegative.");
        if (float.IsNaN(MobXpMultiplier) || float.IsInfinity(MobXpMultiplier) || MobXpMultiplier < 0)
            throw new InvalidOperationException("Mob XP multiplier must be finite and nonnegative.");

        var stats = GetStats();
        if (stats.Count > RaidsStatDef.MaxStats)
            throw new InvalidOperationException($"Raids supports at most {RaidsStatDef.MaxStats} stat definitions.");
        foreach (var stat in stats) stat.ValidateConfig();
        if (stats.Select(x => x.StorageKey).Distinct(StringComparer.Ordinal).Count() != stats.Count)
            throw new InvalidOperationException("Raids stat storage keys must be unique within a map.");

        if (GetMobs().Count > 16)
            throw new InvalidOperationException("Raids supports at most 16 mob definitions, including disabled mobs. No definitions have been removed.");

        var mobs = GetMobs().Where(x => x.isActiveAndEnabled).ToList();
        foreach (var mob in mobs)
            mob.ValidateConfig();

        var contracts = GetContractRules();
        if (contracts.Count > 16)
            throw new InvalidOperationException("Raids supports at most 16 contract groups.");

        if (contracts.Any(x => x.Type == RaidsContractType.RaidCompletion) && MissionType != RAIDS_MISSION_TYPES.Raid)
            throw new InvalidOperationException("Completion contract rules can only be used on raids.");

        if (contracts.Count(x => x.Type == RaidsContractType.RaidCompletion) > 1)
            throw new InvalidOperationException("A raid can have only one completion contract rule.");

        foreach (var contract in contracts)
            contract.GetMobMask(mobs);
    
        PartyScaling.Validate();
    }

    public Dictionary<string, long> GetMobOptions(bool asMask = false, int maxCount = int.MaxValue, bool includeNone = false)
    {
        var mobs = GetMobs();
        var labels = mobs.Select(x => x.isActiveAndEnabled ? x.Name : $"{x.Name} (DISABLED)").Take(maxCount).ToList();
        return GetDefinitionOptions(labels, asMask, includeNone);
    }

    public Dictionary<string, long> GetChallengeOptions()
    {
        return GetDefinitionOptions(GetChallenges().Select(x => x.Name).ToList());
    }

    public Dictionary<string, long> GetContractOptions(bool asMask = false, bool tasksOnly = false)
    {
        var rules = GetContractRules();
        var options = new Dictionary<string, long>();
        for (var i = 0; i < rules.Count; ++i)
        {
            if (tasksOnly && rules[i].Type != RaidsContractType.Task) continue;

            // same-name variants share a selection while retaining their export indices
            var name = rules[i].ExportName;
            if (!options.ContainsKey(name)) options.Add(name, asMask ? 1L << i : i);
            else if (asMask) options[name] |= 1L << i;
        }
        return options;
    }

    public Dictionary<string, long> GetZoneOptions()
    {
        return GetDefinitionOptions(GetZones().Select(x => x.Name).ToList());
    }

    private static Dictionary<string, long> GetDefinitionOptions(List<string> names, bool asMask = false, bool includeNone = false)
    {
        var options = new Dictionary<string, long>();
        if (includeNone) options.Add("None", -1);

        // Reserve original names so a generated label cannot hide a later entry.
        var reservedNames = new HashSet<string>(names.Where(x => !string.IsNullOrEmpty(x)));
        var counts = names.Where(x => !string.IsNullOrEmpty(x)).GroupBy(x => x).ToDictionary(x => x.Key, x => x.Count());
        for (var i = 0; i < names.Count; ++i)
        {
            var name = names[i];
            var label = string.IsNullOrEmpty(name) ? $"Entry [{i}]" : name;
            if (string.IsNullOrEmpty(name) || counts[name] > 1 || options.ContainsKey(label))
            {
                label = string.IsNullOrEmpty(name) ? $"Entry [{i}]" : $"{name} [{i}]";
                while (options.ContainsKey(label) || reservedNames.Contains(label)) label += " (entry)";
            }
            options.Add(label, asMask ? 1L << i : i);
        }
        return options;
    }

    private void OnValidate()
    {
        // at some point migrate the reuseable moby logic out of raids and into common
        var commonCodeGen = FindObjectOfType<CommonCodeGen>();
        if (!commonCodeGen)
           this.gameObject.AddComponent<CommonCodeGen>();
    }

    public void Configure(string buildFolder, CodeGenState state)
    {
        state.Debug = DebugEnabled; // override build settings
        ValidateDefinitionLimits();
        var mapConfig = FindObjectOfType<MapConfig>();
        var srcFolder = Path.Combine(buildFolder, FolderNames.CodeBuildSrcFolder);
        var includeFolder = Path.Combine(buildFolder, FolderNames.CodeBuildIncludeFolder);
        var enabledMobs = GetMobs().Where(x => x.isActiveAndEnabled);
        var hasPartyOverlay = MissionType == RAIDS_MISSION_TYPES.Hub || MissionType == RAIDS_MISSION_TYPES.OpenWorld || MissionType == RAIDS_MISSION_TYPES.Minigame;

        state.SeparateCodeFile = true;

        // copy raids base code
        CodeManager.CopySourceFilesIntoWorkingDirectory(FolderNames.GetCodeGenFolder(RCVER.DL, "raids"), buildFolder);

        // build config.c and path.c
        File.WriteAllText(Path.Combine(srcFolder, "config.c"), GetConfigContents());
        File.WriteAllText(Path.Combine(srcFolder, "path.c"), GetPathContents());

        state.ObjectFiles.Add($"{FolderNames.CodeBuildSrcFolder}/config.o");
        state.ObjectFiles.Add($"{FolderNames.CodeBuildSrcFolder}/stats.o");
        state.ObjectFiles.Add($"{FolderNames.CodeBuildSrcFolder}/path.o");
        state.ObjectFiles.Add($"{FolderNames.CodeBuildSrcFolder}/menus/levelselect.o");
        state.ObjectFiles.Add($"{FolderNames.CodeBuildSrcFolder}/menus/contracts.o");
        state.ObjectFiles.Add($"{FolderNames.CodeBuildSrcFolder}/menus/rewards.o");
        state.ObjectFiles.Add($"{FolderNames.CodeBuildSrcFolder}/mobys/rewardbank.o");
        state.ObjectFiles.Add($"{FolderNames.CodeBuildSrcFolder}/menus/inventory.o");
        state.ObjectFiles.Add($"{FolderNames.CodeBuildSrcFolder}/menus/settings.o");
        state.ObjectFiles.Add($"{FolderNames.CodeBuildSrcFolder}/menus/menu.o");
        if (hasPartyOverlay) state.ObjectFiles.Add($"{FolderNames.CodeBuildSrcFolder}/menus/party.o");
        state.ObjectFiles.Add($"{FolderNames.CodeBuildSrcFolder}/mobys/spawner.o");
        state.ObjectFiles.Add($"{FolderNames.CodeBuildSrcFolder}/mobys/vendor.o");
        state.ObjectFiles.Add($"{FolderNames.CodeBuildSrcFolder}/bank/bank.o");
        state.ObjectFiles.Add($"{FolderNames.CodeBuildSrcFolder}/bank/bankaccount.o");
        state.ObjectFiles.Add($"{FolderNames.CodeBuildSrcFolder}/bank/banktitles.o");
        state.ObjectFiles.Add($"{FolderNames.CodeBuildSrcFolder}/bank/bankconsumables.o");
        state.ObjectFiles.Add($"{FolderNames.CodeBuildSrcFolder}/bank/bankclasses.o");
        state.ObjectFiles.Add($"{FolderNames.CodeBuildSrcFolder}/bank/bankinventory.o");
        state.ObjectFiles.Add($"{FolderNames.CodeBuildSrcFolder}/bank/bankweapons.o");
        state.ObjectFiles.Add($"{FolderNames.CodeBuildSrcFolder}/bank/bankmaps.o");
        state.ObjectFiles.Add($"{FolderNames.CodeBuildSrcFolder}/bank/bankcontracts.o");
        state.ObjectFiles.Add($"{FolderNames.CodeBuildSrcFolder}/classes/skills.o");
        state.ObjectFiles.Add($"{FolderNames.CodeBuildSrcFolder}/classes/combat.o");
        state.ObjectFiles.Add($"{FolderNames.CodeBuildSrcFolder}/classes/fields.o");
        state.ObjectFiles.Add($"{FolderNames.CodeBuildSrcFolder}/classes/hacking.o");
        state.ObjectFiles.Add($"{FolderNames.CodeBuildSrcFolder}/classes/hud.o");
        state.ObjectFiles.Add($"{FolderNames.CodeBuildSrcFolder}/classes/movement.o");
        state.ObjectFiles.Add($"{FolderNames.CodeBuildSrcFolder}/classes/projectiles.o");
        state.ObjectFiles.Add($"{FolderNames.CodeBuildSrcFolder}/classes/shield.o");
        state.ObjectFiles.Add($"{FolderNames.CodeBuildSrcFolder}/classes/supplies.o");
        state.ObjectFiles.Add($"{FolderNames.CodeBuildSrcFolder}/classes/vehicles.o");
        state.ObjectFiles.Add($"{FolderNames.CodeBuildSrcFolder}/classes/powerups.o");
        state.ObjectFiles.Add($"{FolderNames.CodeBuildSrcFolder}/classes/wallwalk.o");
        state.ObjectFiles.Add($"{FolderNames.CodeBuildSrcFolder}/classes/visibomb.o");
        state.ObjectFiles.Add($"{FolderNames.CodeBuildSrcFolder}/mobys/skillfield.o");
        state.ObjectFiles.Add($"{FolderNames.CodeBuildSrcFolder}/mobys/holoshield.o");
        state.ObjectFiles.Add($"{FolderNames.CodeBuildSrcFolder}/interop.o");
        state.ObjectFiles.Add($"{FolderNames.CodeBuildSrcFolder}/snack.o");
        state.ObjectFiles.Add($"{FolderNames.CodeBuildSrcFolder}/classes/classes.o");
        state.ObjectFiles.Add($"{FolderNames.CodeBuildSrcFolder}/mobys/collectible.o");
        state.ObjectFiles.Add($"{FolderNames.CodeBuildSrcFolder}/mobys/bolts.o");
        state.ObjectFiles.Add($"{FolderNames.CodeBuildSrcFolder}/mobs/mob.o");
        state.ObjectFiles.Add($"{FolderNames.CodeBuildSrcFolder}/mobys/npc.o");
        state.ObjectFiles.Add($"{FolderNames.CodeBuildSrcFolder}/mobys/dialogsequence.o");
        state.ObjectFiles.Add($"{FolderNames.CodeBuildSrcFolder}/ambience/announcers.o");
        state.ObjectFiles.Add($"{FolderNames.CodeBuildSrcFolder}/map.o");
        state.ObjectFiles.Add($"{FolderNames.CodeBuildSrcFolder}/pathfind.o");
        state.ObjectFiles.Add($"{FolderNames.CodeBuildSrcFolder}/utils.o");
        state.ObjectFiles.Add($"{FolderNames.CodeBuildSrcFolder}/mobys/ammodrop.o");
        state.ObjectFiles.Add($"{FolderNames.CodeBuildSrcFolder}/mobys/ammocrate.o");
        state.ObjectFiles.Add($"{FolderNames.CodeBuildSrcFolder}/mobys/cameraoperator.o");
        state.ObjectFiles.Add($"{FolderNames.CodeBuildSrcFolder}/mobys/nodebase.o");

        if (state.Debug && DebugMenu)
        {
            state.LDFlags.Add("-DDEBUG_MENU");
            state.ObjectFiles.Add($"{FolderNames.CodeBuildSrcFolder}/menus/debugmenu.o");
            state.Includes.Add("#include \"menus/debugmenu.h\"");
            state.InitBody.Add("debugmenuInit();");
            state.CleanupBody.Add("debugmenuClose();");
            state.DrawBody.Add("debugmenuFrameTick();");
        }

        state.LDFlags.Add("-DRAIDS");
        state.LDFlags.Add($"-DRAIDS_VERSION={RAIDS_VERSION}");
        var mobTypes = enabledMobs.Select(x => x.Mob).Distinct();
        foreach (var mobType in mobTypes)
            state.LDFlags.Add($"-DMOB_{mobType.ToString().ToUpper()}");

        if (state.Debug)
        {
            if (DebugPath)
                state.LDFlags.Add("-DDEBUGPATH");
            if (DebugMove)
                state.LDFlags.Add("-DDEBUGMOVE");
        }

        state.Includes.Add("#include \"game.h\"");
        state.Includes.Add("#include \"utils.h\"");
        state.Includes.Add("#include \"bank/bank.h\"");
        state.Includes.Add("#include \"menus/inventory.h\"");
        state.Includes.Add("#include \"menus/settings.h\"");
        state.Includes.Add("#include \"game.h\"");
        state.Includes.Add("#include \"gate.h\"");
        state.Includes.Add("#include \"mobys/npc.h\"");
        state.Includes.Add("#include \"mobys/dialogsequence.h\"");
        state.Includes.Add("#include \"ambience/announcers.h\"");
        state.Includes.Add("#include \"messager.h\"");
        state.Includes.Add("#include \"mobys/spawner.h\"");
        state.Includes.Add("#include \"checkpoint.h\"");
        state.Includes.Add("#include \"laser.h\"");
        state.Includes.Add("#include \"controller.h\"");
        state.Includes.Add("#include \"pvarpoke.h\"");
        state.Includes.Add("#include \"mover.h\"");
        state.Includes.Add("#include \"platform.h\"");
        state.Includes.Add("#include \"mobs/mob.h\"");
        state.Includes.Add("#include \"shared.h\"");
        state.Includes.Add("#include \"pathfind.h\"");
        state.Includes.Add("#include \"mobys/vendor.h\"");
        state.Includes.Add("#include \"mobys/ammodrop.h\"");
        state.Includes.Add("#include \"mobys/ammocrate.h\"");
        state.Includes.Add("#include \"mobys/cameraoperator.h\"");
        state.Includes.Add("#include \"hackerorb.h\"");
        state.Includes.Add("#include \"blip.h\"");
        state.Includes.Add("#include \"dummy.h\"");
        state.Includes.Add("#include \"mobys/collectible.h\"");
        state.Includes.Add("#include \"mobys/bolts.h\"");
        state.Includes.Add("#include \"menus/levelselect.h\"");
        state.Includes.Add("#include \"menus/contracts.h\"");
        state.Includes.Add("#include \"menus/rewards.h\"");
        state.Includes.Add("#include \"classes/classes.h\"");
        state.Includes.Add("#include \"interop.h\"");
        state.Includes.Add("#include \"snack.h\"");
        state.Includes.Add("#include \"stats.h\"");
        state.Includes.Add("#include \"classes/skills.h\"");
        state.Includes.Add("#include \"mobys/skillfield.h\"");
        state.Includes.Add("#include \"mobys/holoshield.h\"");
        state.Includes.Add("#include \"mobys/nodebase.h\"");
        if (hasPartyOverlay) state.Includes.Add("#include \"menus/party.h\"");

        // declarations
        {
            state.Declarations.Add("void configInit(void);");
            state.Declarations.Add("struct RaidsMapConfig MapConfig __attribute__((section(\".config\"))) = {\r\n  .Magic = MAP_CONFIG_MAGIC,\r\n  .State = NULL,  .TrackWhitelist = NULL,\r\n};");
        }

        // load
        {
            state.LoadBody.Insert(0, "nodebaseLoad();");
        }

        // init
        {
            state.InitBody.Add($"configInit();");
            state.InitBody.Add("snackInit();");
            state.InitBody.Add($"bankInit();");
            state.InitBody.Add("statsInit();");
            state.InitBody.Add($"inventoryInit();");
            state.InitBody.Add("settingsInit();");
            state.InitBody.Add($"mapInit();");
            state.InitBody.Add("nodebaseInit();");
            state.InitBody.Add("holoshieldInit();");
            state.InitBody.Add($"mobInit();");
            state.InitBody.Add($"levelselectInit();");
            state.InitBody.Add($"contractsInit();");
            state.InitBody.Add("rewardsInit();");
            state.InitBody.Add($"spawnerInit();");
            state.InitBody.Add($"vendorInit();");
            state.InitBody.Add($"ammodropInit();");
            state.InitBody.Add("ammocrateInit();");
            state.InitBody.Add("cameraoperatorInit();");
            state.InitBody.Add($"collectibleInit();");
            state.InitBody.Add("boltsInit();");
            state.InitBody.Add($"npcInit();");
            state.InitBody.Add("dialogSequenceInit();");
            state.InitBody.Add("announcersInit();");
            state.InitBody.Add($"classesInit();");
            state.InitBody.Add("interopInit();");
            state.InitBody.Add("skillfieldInit();");
            state.InitBody.Add("skillsInit();");
            if (hasPartyOverlay) state.InitBody.Add($"partyInit({(MissionType == RAIDS_MISSION_TYPES.Hub ? 1 : 0)});");

            state.InitBody.Add("respawnAllPlayers();");
        }

        // cleanup
        {
            state.CleanupBody.Add("statsCleanup();");
            state.CleanupBody.Add("announcersCleanup();");
            if (hasPartyOverlay) state.CleanupBody.Add("partyCleanup();");
            state.CleanupBody.Add("skillsCleanup();");
            state.CleanupBody.Add("spawnerCleanup();");
            state.CleanupBody.Add("settingsCleanup();");
            state.CleanupBody.Add("interopCleanup();");
            state.CleanupBody.Add("contractsCleanup();");
            state.CleanupBody.Add("bankCleanup();");
        }

        // get gubers
        {
            state.GetGuberCase.Add("case SPAWNER_OCLASS: return spawnerGetGuber(moby);");
            state.GetGuberCase.Add("case SKILLFIELD_OCLASS: return skillfieldGetGuber(moby);");
            state.GetGuberCase.Add("case AMMOCRATE_OCLASS: return ammocrateGetGuber(moby);");
            // if (mobTypes.Contains(RaidsMob.DZStriker))
                // state.GetGuberCase.Add("case MOBY_ID_DZ_STRIKER_TORSO_RED: return (moby->PParent ? moby->PParent->Guber : moby->Guber);");
        }

        // handle events
        {
            state.HandleGuberEventCase.Add("case SPAWNER_OCLASS: spawnerHandleEvent(moby, event); break;");
            state.HandleGuberEventCase.Add("case SKILLFIELD_OCLASS: skillfieldHandleEvent(moby, event); break;");
            state.HandleGuberEventCase.Add("case AMMOCRATE_OCLASS: ammocrateHandleEvent(moby, event); break;");
            // if (mobTypes.Contains(RaidsMob.DZStriker))
                // state.HandleGuberEventCase.Add("case MOBY_ID_DZ_STRIKER_TORSO_RED: dzstrikerTorsoOnSpawn(moby, event); break;");
        }

        // draw functions
        {
            state.DrawBody.Insert(0, "mapDrawHud();");
            state.DrawBody.Add("snackDraw();");
            if (hasPartyOverlay) state.DrawBody.Add("partyDraw();");
            state.DrawBody.Add("holoshieldDraw();");
            state.DrawBody.Add("levelselectFrameTick();");
            state.DrawBody.Add("contractsFrameTick();");
            state.DrawBody.Add("inventoryFrameTick();");
            state.DrawBody.Add("settingsFrameTick();");
            state.DrawBody.Add("skillsDraw();");
            state.DrawBody.Add("dialogSequenceDraw();");
            state.DrawBody.Add("rewardsDrawPopup();");
        }

        // ready
        {
            state.MainBodyReady.Add("mapStart();");
            state.MainBodyReady.Add("bankStart();");
            state.MainBodyReady.Add("levelselectStart();");
            state.MainBodyReady.Add("spawnerStart();");
            state.MainBodyReady.Add("vendorStart();");
            state.MainBodyReady.Add("ammodropStart();");
            state.MainBodyReady.Add("npcStart();");
            state.MainBodyReady.Add("mapApplyZoning();");
        }

        // tick
        {
            state.MainBody.Insert(0, "dialogSequenceTick();");
            state.MainBody.Add("mapTick();");
            state.MainBody.Add("snackTick();");
            state.MainBody.Add("bankTick();");
            state.MainBody.Add("statsTick();");
            if (hasPartyOverlay) state.MainBody.Add("partyTick();");
            state.MainBody.Add("skillfieldTick();");
            state.MainBody.Add("skillsTick();");
            if (state.Debug && DebugMenu) state.MainBody.Add("debugmenuTick();");
            state.MainBody.Add("inventoryTick();");
            state.MainBody.Add("settingsTick();");
            state.MainBody.Add("contractsTick();");
            state.MainBody.Add("mobTick();");
            state.MainBody.Add("announcersTick();");

            state.MainBody.Add("int i;");
            state.MainBody.Add("for (i = 0; i < PathsCount; ++i) pathTick(&Paths[i]);");
            state.MainBody.Add($"if (MapConfig.State) {{\r\n    MapConfig.State->MapBaseComplexity = {MapBaseComplexity};\r\n  }}");
            state.MainBody.Add("mapTickEnd();");
        }
    }

    public void Configure(BuildState state, BuildStateStage stage)
    {
        if (stage == BuildStateStage.Cleanup)
        {
            if (_buildSprites) DestroyImmediate(_buildSprites.gameObject);
            _buildSprites = null;
            return;
        }
        if (stage != BuildStateStage.BeforeBuild) return;
        ValidateDefinitionLimits();
        PrepareMobSprites(state);

        if (!state.MobyOClasses.Contains(CommonCodeGen.LASERBEAM_OCLASS))
            state.MobyOClasses.Add(CommonCodeGen.LASERBEAM_OCLASS);
        state.MobyOClasses.Add(8309); // node base (for capture sound)
        state.MobyOClasses.Add(6898); // health box (for health sound; nanoleech)
        state.MobyOClasses.Add(9278); // weapon pickup (for loot drops)
        // bolt rewards, including the model used by gold bolt collectibles
        state.MobyOClasses.AddRange(new[] { 0x000D, 0x000E, 0x000F, 0x0010, 0x0011, 0x0012, 0x0013, 0x1D5C, 0x1D5D, 0x1BA5 });
        state.MobyOClasses.Add(SKILLFIELD_OCLASS);
        if (GetMobs().Any(x => x.isActiveAndEnabled && x.Mob == RaidsMob.Reactor))
            state.MobyOClasses.Add(0x01F8); // Reactor trailshot

        // add mob oclasses
        var mobConfig = RaidsMobsScriptableObject.Load();
        foreach (var mob in GetMobs().Where(x => x.isActiveAndEnabled))
        {
            var mobDefaults = mobConfig.Mobs.FirstOrDefault(x => x.Mob == mob.Mob);
            var variant = mobDefaults.Variants.ElementAtOrDefault(mob.Variant);
            if (variant == null) continue;

            state.MobyOClasses.Add(variant.OClass);
            if (variant.Dependencies != null)
                state.MobyOClasses.AddRange(variant.Dependencies.Select(x => x.OClass));
        }

        // update gold bolt indices
        var mapConfig = FindObjectOfType<MapConfig>();
        var mobys = mapConfig.GetMobys(RCVER.DL);
        var goldBoltCount = 0;
        foreach (var goldBoltMoby in mobys.Where(x => x.OClass == GOLDBOLT_OCLASS))
        {
            // set index
            goldBoltMoby.GetPVarValues()[".Index"] = goldBoltCount.ToString();
            ++goldBoltCount;
        }

    }

    private void PrepareMobSprites(BuildState state)
    {
        if (_buildSprites) DestroyImmediate(_buildSprites.gameObject);
        _buildSprites = null;
        var mapConfig = FindObjectOfType<MapConfig>();
        if (!mapConfig || mapConfig.DLSprites == null || mapConfig.DLSprites.Count == 0)
            throw new InvalidOperationException("Raids sprites require the map's base DL sprite bank.");
        
        var added = new List<SpriteDef>();
        var sprites = mapConfig.GetSpriteDefs(RCVER.DL).ToList();
        Add(AssetDatabase.LoadAssetAtPath<Texture2D>(QUAD_ICON_PATH), Color.white);
        Add(AssetDatabase.LoadAssetAtPath<Texture2D>(SHIELD_ICON_PATH), Color.white);
        Add(AssetDatabase.LoadAssetAtPath<Texture2D>(ENERGY_SHIELD_ICON_PATH), Color.white);
        Add(AssetDatabase.LoadAssetAtPath<Texture2D>(SHIELD_FIELD_ICON_PATH), Color.white);
        Add(AssetDatabase.LoadAssetAtPath<Texture2D>(DAMAGE_FIELD_ICON_PATH), Color.white);
        
        foreach (var mob in GetMobs().Where(x => x.isActiveAndEnabled))
        {
            var variant = mob.GetDefaults().Variants[mob.Variant];
            Add(variant.SpriteTexture, variant.SpriteTextureTint);
            if (mob.IsBoss) Add(variant.BossTexture, variant.BossTextureTint);
        }

        if (added.Count == 0) return;
        _buildSprites = new GameObject("Raids Build Sprites").AddComponent<SpriteContainer>();
        _buildSprites.transform.SetParent(transform, false);
        _buildSprites.gameObject.hideFlags = HideFlags.HideAndDontSave;
        _buildSprites.RacVersion = state.RacVersion;
        _buildSprites.Sprites = added;

        void Add(Texture2D texture, Color tint)
        {
            if (!texture || sprites.Concat(added).Any(x => x.m_Texture == texture && (x.m_Tint ?? Color.white) == tint)) return;
            var uid = sprites.Concat(added).Select(x => (int)x.m_Uid).DefaultIfEmpty(0).Max() + 1;
            if (uid > ushort.MaxValue) throw new InvalidOperationException("No sprite UIDs remain for raids mob textures.");
            added.Add(new SpriteDef
            {
                m_Bank = SpriteDef.SpriteDefBank.Bank1,
                m_Texture = texture,
                m_TextureSizeOverride = SpriteDef.SpriteTextureSize._64,
                m_Tint = tint,
                m_Uid = (ushort)uid,
                m_Unknown = 1
            });
        }
    }

    string GetConfigContents()
    {
        var mobs = GetMobs().Where(x => x.isActiveAndEnabled).ToList();
        var mapConfig = FindObjectOfType<MapConfig>();
        var spriteDefs = mapConfig.DLSprites.Count > 0 ? mapConfig.GetSpriteDefs(RCVER.DL) : Array.Empty<SpriteDef>();
        var zones = GetZones();
        var quadTex = AssetDatabase.LoadAssetAtPath<Texture2D>(QUAD_ICON_PATH);
        var shieldTex = AssetDatabase.LoadAssetAtPath<Texture2D>(SHIELD_ICON_PATH);
        var energyShieldTex = AssetDatabase.LoadAssetAtPath<Texture2D>(ENERGY_SHIELD_ICON_PATH);
        var shieldFieldTex = AssetDatabase.LoadAssetAtPath<Texture2D>(SHIELD_FIELD_ICON_PATH);
        var damageFieldTex = AssetDatabase.LoadAssetAtPath<Texture2D>(DAMAGE_FIELD_ICON_PATH);
        var sb = new StringBuilder();

        sb.AppendLine("#include <libdl/utils.h>");
        sb.AppendLine("#include \"game.h\"");
        sb.AppendLine("#include \"stats.h\"");
        sb.AppendLine("#include \"mobs/mob.h\"");
        sb.AppendLine("");

        foreach (var symbol in mobs.Select(x => x.MobVTableOverride).Where(x => !string.IsNullOrWhiteSpace(x)).Select(x => x.Trim()).Distinct())
            sb.AppendLine($"extern struct MobVTable {symbol};");
        sb.AppendLine("");

        var stats = GetStats();
        if (stats.Count > 0 && (string.IsNullOrWhiteSpace(mapConfig.MapName) || Encoding.UTF8.GetByteCount(mapConfig.MapName) > 63 || mapConfig.MapName.Any(char.IsControl)))
            throw new InvalidOperationException("Raids map display names must contain 1-63 UTF-8 bytes without control characters for DZO sync.");
        if (stats.Count > 0 && (string.IsNullOrWhiteSpace(mapConfig.MapFilename) || Encoding.UTF8.GetByteCount(mapConfig.MapFilename) > 47 ||
            mapConfig.MapFilename.Any(char.IsControl) || mapConfig.MapFilename.Contains(".") || mapConfig.MapFilename.Contains("*")))
            throw new InvalidOperationException("Raids DZO map filenames must contain 1-47 UTF-8 bytes without periods/control characters or asterisks.");
        
        sb.AppendLine($"const char mapStatMapDisplayName[64] = \"{(stats.Count > 0 ? mapConfig.MapName : "").Escape()}\";");
        sb.AppendLine($"int mapStatCount = {stats.Count};");
        sb.AppendLine("struct RaidsStatDef mapStatDefs[RAIDS_MAX_STATS] = {");
        for (var i = 0; i < stats.Count; ++i)
            sb.AppendLine($"  [{i}] = {{ .StorageKey = \"{stats[i].StorageKey}\", .Name = \"{stats[i].Name.Escape()}\", .TrackInDzo = {(stats[i].TrackInDzo ? 1 : 0)} }},");
        sb.AppendLine("};");

        var rules = GetContractRules();
        sb.AppendLine($"int mapContractRulesCount = {rules.Count};");
        sb.AppendLine("struct RaidsContractRuleHeader mapContractRules[16] = {");
        foreach (var rule in rules)
        {
            var name = rule.ExportName.Escape();
            sb.AppendLine($"  {{ {(int)rule.Type}, {rule.GetMobMask(mobs)}, \"{name}\" }},");
        }
        sb.AppendLine("};");
        sb.AppendLine("extern struct RaidsMapConfig MapConfig;");
        sb.AppendLine("");
        sb.AppendLine($"int powerupsQuadIconTexId = {Array.FindIndex(spriteDefs, x => x.m_Texture == quadTex)};");
        sb.AppendLine($"int powerupsShieldIconTexId = {Array.FindIndex(spriteDefs, x => x.m_Texture == shieldTex)};");
        sb.AppendLine($"int skillsEnergyShieldIconTexId = {Array.FindIndex(spriteDefs, x => x.m_Texture == energyShieldTex)};");
        sb.AppendLine($"int skillsShieldFieldIconTexId = {Array.FindIndex(spriteDefs, x => x.m_Texture == shieldFieldTex)};");
        sb.AppendLine($"int skillsDamageFieldIconTexId = {Array.FindIndex(spriteDefs, x => x.m_Texture == damageFieldTex)};");
        sb.AppendLine("");

        sb.AppendLine($"struct MobActionConfig mobActionConfigs[][RAIDS_DIFFICULTY_COUNT][MOB_MAX_ACTIONS_PER_MOB] = {{");
        foreach (var mob in mobs)
        {
            sb.AppendLine("{");
            for (var difficulty = 0; difficulty < 5; ++difficulty)
                sb.AppendLine("{\n" + mob.GetActionDefs(difficulty) + "},");
            sb.AppendLine("},");
        }
        sb.AppendLine("};");
        sb.AppendLine($"union MobParameter mobParameters[][RAIDS_DIFFICULTY_COUNT][MOB_MAX_PARAMS_PER_MOB] = {{");
        foreach (var mob in mobs)
        {
            sb.AppendLine("{");
            for (var difficulty = 0; difficulty < 5; ++difficulty)
                sb.AppendLine("{\n" + mob.GetParameterDefs(difficulty) + "},");
            sb.AppendLine("},");
        }
        sb.AppendLine("};");

        sb.AppendLine("struct MobSpawnParams mobSpawnParams[] = {");
        foreach (var mob in mobs)
            sb.AppendLine(mob.GetDef(spriteDefs));
        sb.AppendLine("};");
        sb.AppendLine("");

        sb.AppendLine("struct RaidsDifficultyZone mapDifficultyZones[] = {");
        foreach (var zone in zones)
            sb.AppendLine(zone.GetDef());
        sb.AppendLine("};");
        sb.AppendLine($"int mapDifficultyZonesCount = {zones.Count};");
        sb.AppendLine("");

        sb.AppendLine($"int musicTrackWhitelistEnabled = {(OverrideTrackList ? 1 : 0)};");
        sb.AppendLine($"int musicTrackWhitelistCount = {TrackWhitelist.Count};");
        sb.AppendLine("int musicTrackWhitelist[] = {");
        foreach (var track in TrackWhitelist)
            sb.AppendLine($"\t{(int)track},");
        sb.AppendLine("};");
        sb.AppendLine("");

        sb.AppendLine("//--------------------------------------------------------------------------\r\nvoid configInit(void)\r\n{\r\n  MapConfig.MobSpawnParams = mobSpawnParams;\r\n  MapConfig.MobSpawnParamsCount = COUNT_OF(mobSpawnParams);\r\n  MapConfig.TrackWhitelist = musicTrackWhitelist;\r\n  MapConfig.TrackWhitelistCount = musicTrackWhitelistCount;\r\n  MapConfig.TrackWhitelistEnabled = musicTrackWhitelistEnabled;\r\n");
        for (var difficulty = 0; difficulty < 5; ++difficulty)
            sb.AppendLine($"  MapConfig.ClassXpRewards[{difficulty}] = {GetClassXpReward(difficulty)};");
        sb.AppendLine($"  MapConfig.MobBoltsMultiplier = {MobBoltsMultiplier.ToInvariantCulture("R")};");
        sb.AppendLine($"  MapConfig.MobXpMultiplier = {MobXpMultiplier.ToInvariantCulture("R")};");
        sb.AppendLine($"  MapConfig.PartyScaling.Ramp = {PartyScaling.Ramp.ToInvariantCulture()};");
        sb.AppendLine($"  MapConfig.PartyScaling.Count = {PartyScaling.Count.ToInvariantCulture()};");
        sb.AppendLine($"  MapConfig.PartyScaling.Rate = {PartyScaling.Rate.ToInvariantCulture()};");
        sb.AppendLine($"  MapConfig.PartyScaling.AliveLimit = {PartyScaling.AliveLimit.ToInvariantCulture()};");
        sb.AppendLine($"  MapConfig.PartyScaling.Health = {PartyScaling.Health.ToInvariantCulture()};");
        sb.AppendLine($"  MapConfig.PartyScaling.Damage = {PartyScaling.Damage.ToInvariantCulture()};");
        sb.AppendLine($"  MapConfig.PartyScaling.Speed = {PartyScaling.Speed.ToInvariantCulture()};");
        sb.AppendLine("}\r\n");

        return sb.ToString();
    }

    string GetPathContents()
    {
        return PathGraph.ExportGraphsAsC();
    }

    public override void Write(BinaryWriter writer)
    {
        ValidateDefinitionLimits();
        var challenges = GetChallenges();
        var contractRules = GetContractRules();
        var stats = GetStats().Where(x => x.ShowInPlanetSelect).ToList();
        var mapConfig = FindObjectOfType<MapConfig>();
        var mobys = mapConfig.GetMobys(RCVER.DL);
        var goldBoltCount = mobys.Count(x => x.OClass == GOLDBOLT_OCLASS);

        // Prepare variable-length sections so every offset is known before writing the header.
        var challengeStrings = challenges.SelectMany(x => new[] { x.Name, x.Description })
            .Select(EncodeExtraDataString).ToArray();
        var statStrings = stats.SelectMany(x => new[] { x.Name, x.StorageKey })
            .Select(EncodeExtraDataString).ToArray();
        var enabledMobs = GetMobs().Where(x => x.isActiveAndEnabled).ToList();
        byte[] contractData;
        using (var stream = new MemoryStream())
        using (var contractWriter = new BinaryWriter(stream))
        {
            foreach (var rule in contractRules) rule.Write(contractWriter, enabledMobs, this);
            contractData = stream.ToArray();
        }

        // Layout: fixed header, challenge table/strings, aligned contracts, stat table/strings.
        // All offsets are relative to the start of Raids extra data.
        const int headerSize = 336; // sizeof(RaidsCustomMapExtraData)
        var challengeStringsOffset = headerSize + challenges.Count * 2 * sizeof(int);
        var challengeStringsEnd = challengeStringsOffset + challengeStrings.Sum(x => x.Length);
        var rulesOffset = (challengeStringsEnd + 3) & ~3;
        var statsOffset = rulesOffset + contractData.Length;
        const int statDefSize = 2 * sizeof(ushort) + 2 * sizeof(byte); // sizeof(RaidsStatDisplayDef)
        var statStringsOffset = statsOffset + stats.Count * statDefSize;
        var dataSize = statStringsOffset + statStrings.Sum(x => x.Length);
        if (dataSize > 2048)
            throw new InvalidOperationException("Raids map metadata exceeds the 2048-byte runtime buffer.");

        // Fixed header (RaidsCustomMapExtraData).
        writer.Write(RAIDS_VERSION);
        writer.Write((int)MissionType);
        writer.Write(MinLevelRequired);
        writer.Write(goldBoltCount);
        writer.Write(challenges.Count);
        writer.Write(Cost1Star);
        writer.Write(Cost2Star);
        writer.Write(Cost3Star);
        writer.Write(Cost4Star);
        writer.Write(Cost5Star);
        writer.WriteString(BinaryHelper.StrToRatchetStr(mapConfig.MapAuthor), 31);
        writer.Write((byte)0);
        writer.WriteString(BinaryHelper.StrToRatchetStr(mapConfig.MapDescription), 255);
        writer.Write((byte)0);

        writer.Write(checked((ushort)rulesOffset));
        writer.Write(checked((ushort)contractRules.Count));
        writer.Write(checked((ushort)statsOffset));
        writer.Write(checked((ushort)stats.Count));

        // Challenge name/description offsets, followed by their strings.
        var stringOffset = challengeStringsOffset;
        foreach (var text in challengeStrings)
        {
            writer.Write(stringOffset);
            stringOffset += text.Length;
        }
        foreach (var text in challengeStrings) writer.Write(text);

        // Contract rules start on a four-byte boundary for direct reads on the EE.
        writer.Write(new byte[rulesOffset - challengeStringsEnd]);
        writer.Write(contractData);

        // Stat name/key offsets and DZO tracking flags, followed by their strings.
        stringOffset = statStringsOffset;
        for (var i = 0; i < stats.Count; ++i)
        {
            writer.Write(checked((ushort)stringOffset));
            stringOffset += statStrings[i * 2].Length;
            writer.Write(checked((ushort)stringOffset));
            stringOffset += statStrings[i * 2 + 1].Length;
            writer.Write((byte)(stats[i].TrackInDzo ? 1 : 0));
            writer.Write((byte)0);
        }
        foreach (var text in statStrings) writer.Write(text);
    }

    private static byte[] EncodeExtraDataString(string value)
    {
        return Encoding.ASCII.GetBytes((BinaryHelper.StrToRatchetStr(value) ?? string.Empty) + '\0');
    }

    public uint GetSubSort()
    {
        return MinLevelRequired + (uint)((int)MissionType * 10000);
    }

    #region Menu Items

    [MenuItem("GameObject/Forge/Deadlocked/Raids/Create Raids Data", priority = 10)]
    public static void CreateRaidsData()
    {
        if (FindObjectOfType<RaidsModeData>())
        {
            EditorUtility.DisplayDialog("Raids Setup", "Raids data already exists for this map! Delete the existing Raids data before creating it again.", "Okay");
            return;
        }

        var mapConfig = FindObjectOfType<MapConfig>();
        var codeManager = FindObjectOfType<CodeManager>();

        Undo.IncrementCurrentGroup();
        var undoGroup = Undo.GetCurrentGroup();
        Undo.SetCurrentGroupName("Create Raids Data");

        CreateRaidsComponent<RaidsModeData>("Raids", raidsData =>
        {
            var root = raidsData.transform;
            var mob = CreateRaidsDefinitionGroup<RaidsMobDef>(root, "Mobs", "Zombie");
            mob.Mob = RaidsMob.Zombie;

            CreateRaidsDefinitionGroup<RaidsZoneDef>(root, "Zones", "Sample Zone");
            var challenge = CreateRaidsDefinitionGroup<RaidsChallengeDef>(root, "Challenges", "Sample Challenge");
            challenge.Description = "Complete the sample challenge.";

            var contract = CreateRaidsDefinitionGroup<RaidsContractDef>(root, "Contracts", "Sample Contract");
            contract.MobDefinitions.Add(mob);

            Undo.RecordObjects(new UnityEngine.Object[] { mapConfig, codeManager }, "Create Raids Data");
            mapConfig.DLForceCustomMode = DLCustomModeIds.Raids;
            codeManager.Enabled = true;

            if (!FindObjectOfType<CommonCodeGen>())
                raidsData.gameObject.AddComponent<CommonCodeGen>();
        });

        Undo.CollapseUndoOperations(undoGroup);
    }

    [MenuItem("GameObject/Forge/Deadlocked/Raids/Mob Spawner Moby", priority = 50)]
    public static void CreateSpawnerMoby()
    {
        var go = new GameObject("Raids Mob Spawner");
        var moby = go.AddComponent<Moby>();
        moby.OClass = MOB_SPAWNER_OCLASS;
        moby.RCVersion = RCVER.DL;
        moby.UpdateDistance = 255;
        moby.PrefabOverride = UnityHelper.GetRaidsPrefab("MobSpawner");
        moby.InitializePVarReferences();
        OnAfterCreateGameObject(go);
    }

    [MenuItem("GameObject/Forge/Deadlocked/Raids/NPC Controller Moby", priority = 51)]
    public static void CreateNpcControllerMoby()
    {
        var go = new GameObject("NPC Controller");
        var moby = go.AddComponent<Moby>();
        moby.OClass = NPC_OCLASS;
        moby.RCVersion = RCVER.DL;
        moby.UpdateDistance = 255;
        moby.PrefabOverride = UnityHelper.GetRaidsPrefab("NPC Controller");
        moby.InitializePVarReferences();
        OnAfterCreateGameObject(go);
    }

    [MenuItem("GameObject/Forge/Deadlocked/Raids/Dialog Sequence Moby", priority = 52)]
    public static void CreateDialogSequenceMoby()
    {
        var go = new GameObject("Dialog Sequence");
        var moby = go.AddComponent<Moby>();
        moby.OClass = DIALOGSEQUENCE_OCLASS;
        moby.RCVersion = RCVER.DL;
        moby.UpdateDistance = 255;
        moby.InitializePVarReferences();
        OnAfterCreateGameObject(go);
    }

    [MenuItem("GameObject/Forge/Deadlocked/Raids/Reward Bank Moby", priority = 52)]
    public static void CreateRewardBankMoby()
    {
        var go = new GameObject("Reward Bank");
        var moby = go.AddComponent<Moby>();
        moby.OClass = REWARD_BANK_OCLASS;
        moby.RCVersion = RCVER.DL;
        moby.InitializePVarReferences();
        OnAfterCreateGameObject(go);
    }

    [MenuItem("GameObject/Forge/Deadlocked/Raids/Gold Bolt Moby", priority = 52)]
    public static void CreateGoldBoltMoby()
    {
        var go = new GameObject("Gold Bolt Moby");
        var moby = go.AddComponent<Moby>();
        moby.OClass = GOLDBOLT_OCLASS;
        moby.RCVersion = RCVER.DL;
        moby.DrawDistance = 128;
        moby.UpdateDistance = 128;
        moby.Color = new Color(1, 1, 1, 0.5f);
        moby.PrefabOverride = UnityHelper.GetAssetPrefab(FolderNames.MobyFolder, "13", RCVER.DL, includeGlobal: true);
        moby.PrefabOverrideTransformation = Matrix4x4.TRS(Vector3.zero, Quaternion.FromToRotation(Vector3.right, Vector3.up), Vector3.one * 3);
        moby.InitializePVarReferences();
        OnAfterCreateGameObject(go);
    }

    [MenuItem("GameObject/Forge/Deadlocked/Raids/Raids Contract Definition", priority = 30)]
    public static void CreateContractDefinition()
    {
        CreateRaidsComponent<RaidsContractDef>("Raids Contract Definition");
    }

    [MenuItem("GameObject/Forge/Deadlocked/Raids/Raids Stat Definition", priority = 35)]
    public static void CreateStatDefinition()
    {
        CreateRaidsComponent<RaidsStatDef>("Raids Stat Definition");
    }

    [MenuItem("GameObject/Forge/Deadlocked/Raids/Raids Zone Definition", priority = 31)]
    public static void CreateZoneDefinition()
    {
        CreateRaidsComponent<RaidsZoneDef>("Raids Zone Definition");
    }

    [MenuItem("GameObject/Forge/Deadlocked/Raids/Raids Mob Definition", priority = 32)]
    public static void CreateMobDefinition()
    {
        CreateRaidsComponent<RaidsMobDef>("Raids Mob Definition");
    }

    [MenuItem("GameObject/Forge/Deadlocked/Raids/Raids Challenge Definition", priority = 33)]
    public static void CreateChallengeDefinition()
    {
        CreateRaidsComponent<RaidsChallengeDef>("Raids Challenge Definition");
    }

    [MenuItem("GameObject/Forge/Deadlocked/Raids/PathGraph", priority = 34)]
    public static void CreatePathGraph()
    {
        var prefab = UnityHelper.GetRaidsPrefab("PathGraph");
        if (!prefab)
        {
            Debug.LogError("Unable to find Raids PathGraph prefab");
            return;
        }

        var go = Instantiate(prefab);
        OnAfterCreateGameObject(go);
    }

    private static T CreateRaidsComponent<T>(string objectName, Action<T> initialize = null) where T : Component
    {
        var go = new GameObject(objectName);
        var component = go.AddComponent<T>();
        initialize?.Invoke(component);
        OnAfterCreateGameObject(go);
        return component;
    }

    private static T CreateRaidsDefinitionGroup<T>(Transform parent, string groupName, string sampleName) where T : Component
    {
        var group = new GameObject(groupName);
        group.transform.SetParent(parent, false);

        var sample = new GameObject(sampleName);
        sample.transform.SetParent(group.transform, false);
        return sample.AddComponent<T>();
    }

    private static void OnAfterCreateGameObject(GameObject go)
    {
        // place under selected object
        // or try and spawn on top of scene camera
        if (Selection.activeGameObject)
            go.transform.SetParent(Selection.activeGameObject.transform, false);
        else
        {
            var sceneView = SceneView.lastActiveSceneView;
            if (sceneView && sceneView.camera)
                go.transform.position = sceneView.camera.transform.position + (sceneView.camera.transform.forward * 5);
            else
                go.transform.position = Vector3.zero;
        }

        Undo.RegisterCreatedObjectUndo(go, "Create " + go.name);
        Selection.activeGameObject = go;
    }

    #endregion
}

public enum RaidsMob
{
    Zombie,
    Swarmer,
    Swamper,
    StalkerTurret,
    Leviathan,
    DZStriker,
    Executioner,
    Reaper,
    Tremor,
    Reactor = 9
}

[Flags]
public enum RaidsMobBangle
{
    BANGLE_0001 = 0x0001,
    BANGLE_0002 = 0x0002,
    BANGLE_0004 = 0x0004,
    BANGLE_0008 = 0x0008,
    BANGLE_0010 = 0x0010,
    BANGLE_0020 = 0x0020,
    BANGLE_0040 = 0x0040,
    BANGLE_0080 = 0x0080,
    BANGLE_0100 = 0x0100,
    BANGLE_0200 = 0x0200,
    BANGLE_0400 = 0x0400,
    BANGLE_0800 = 0x0800,
    BANGLE_1000 = 0x1000,
    BANGLE_2000 = 0x2000,
    BANGLE_4000 = 0x4000,
}

[Serializable]
public class RaidsPartyScaling
{
    [Min(0), Tooltip("One curve for all party factors. 0 disables scaling, 1 is linear, 2 reduces the adjustment at intermediate party sizes. Party size is captured at mission start.")]
    public float Ramp = 1;
    [Min(0), InspectorName("Count at 5 Players"), Tooltip("Total mob count multiplier at 5 players, relative to the existing per-difficulty count. Total counts are capped by the combined finite per-mob spawn limits.")]
    public float Count = 1;
    [Min(0), InspectorName("Rate at 5 Players"), Tooltip("Spawn rate multiplier at 5 players, relative to the existing per-difficulty rate.")]
    public float Rate = 1;
    [Min(0), InspectorName("Alive Limit at 5 Players"), Tooltip("Concurrent mob limit multiplier at 5 players. A base limit of 0 stays unlimited; positive limits stay at least one. Explicit per-mob limits and the global mob budget remain in effect.")]
    public float AliveLimit = 1;
    [Min(0), InspectorName("Health at 5 Players"), Tooltip("Health multiplier at 5 players, multiplied by the existing mob-type health multiplier.")]
    public float Health = 1;
    [Min(0), InspectorName("Damage at 5 Players"), Tooltip("Damage multiplier at 5 players, multiplied by the existing mob-type damage multiplier.")]
    public float Damage = 1;
    [Min(0), InspectorName("Speed at 5 Players"), Tooltip("Speed multiplier at 5 players, multiplied by the existing mob-type speed multiplier.")]
    public float Speed = 1;

    public void Validate()
    {
        if (new[] { Ramp, Count, Rate, AliveLimit, Health, Damage, Speed }.Any(x => float.IsNaN(x) || float.IsInfinity(x) || x < 0))
            throw new InvalidOperationException("Party scaling ramp and multipliers must be finite and nonnegative.");
    }

    public static float GetFactor(float fivePlayerFactor, int partySize, float ramp)
    {
        var t = (Math.Max(1, Math.Min(5, partySize)) - 1) / 4.0;
        var weight = ramp == 0 ? 0 : Math.Pow(t, ramp);
        return (float)(1 + (fivePlayerFactor - 1.0) * weight);
    }
}
