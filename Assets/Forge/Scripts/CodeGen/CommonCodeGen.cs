using System;
using System.Collections;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using UnityEditor;
using UnityEngine;
using UnityEngine.SceneManagement;
using UnityEngine.Serialization;

public class CommonCodeGen : MonoBehaviour, ICodeGen, IBuildHook
{
    public static readonly int MOVER_OCLASS = 0x4002; // 16386
    public static readonly int CONTROLLER_OCLASS = 0x4003; // 16387
    public static readonly int GATE_OCLASS = 0x4004; // 16388
    public static readonly int MESSAGER_OCLASS = 0x4005; // 16389
    public static readonly int CHECKPOINT_MANAGER_OCLASS = 0x4007; // 16391
    public static readonly int CHECKPOINT_OCLASS = 0x4008; // 16392
    public static readonly int LASERBEAM_OCLASS = 0x4009; // 16393
    public static readonly int LASER_OCLASS = 0x400A; // 16394
    public static readonly int PVARPOKE_OCLASS = 0x400B; // 16395
    public static readonly int BLIP_OCLASS = 0x400C; // 16396
    public static readonly int DUMMY_OCLASS = 0x400D; // 16397
    public static readonly int COUNTER_OCLASS = 0x400F; // 16399
    public static readonly int SOULCOLLECTOR_OCLASS = 0x4010; // 16400
    public static readonly int LAUNCHSTREAM_OCLASS = 0x4011; // 16401
    public static readonly int HOLDER_OCLASS = 0x4012; // 16402
    public static readonly int TIMER_OCLASS = 0x4017; // 16407
    public static readonly int SHIELD_OCLASS = 0x4018; // 16408
    public static readonly int VOICEBOX_OCLASS = 0x4014; // 16404
    public static readonly int GOALPAD_OCLASS = 0x2724; // 10020
    public static readonly int CQ_NODE_BEAM_OCLASS = 0x0E49; // 3657
    public static readonly int DREAD_GATE_OCLASS = 0x2426; // 9254
    public static readonly int DREAD_GATE_COLLIDER_OCLASS = 0x4016; // 16406
    public static readonly int PLATFORM_FLIPPER_OCLASS = 0x20F0; // 8432
    public static readonly int PLATFORM_PIVOT_OCLASS = 0x248B; // 9355
    public static readonly int HACKER_ORB_OCLASS = 0x2077; // 8311
    public static readonly int NODE_BASE_OCLASS = 0x2075; // 8309
    public static readonly int HEALTH_BOX_OCLASS = 0x1AF2; // 6898


    public bool IsEnabled => true;
    public int CodeGenOrder => 0;
    // resolve common dependencies after custom modes add their moby classes
    public int BuildHookOrder => 100;

    public void Configure(string buildFolder, CodeGenState state)
    {
        var srcFolder = Path.Combine(buildFolder, FolderNames.CodeBuildSrcFolder);
        var includeFolder = Path.Combine(buildFolder, FolderNames.CodeBuildIncludeFolder);

        //state.SeparateCodeFile = true;

        // copy base code
        CodeManager.CopySourceFilesIntoWorkingDirectory(FolderNames.GetCodeGenFolder(RCVER.DL, "common"), buildFolder);

        state.ObjectFiles.Add($"{FolderNames.CodeBuildSrcFolder}/maputils.o");
        state.ObjectFiles.Add($"{FolderNames.CodeBuildSrcFolder}/window.o");

        state.Includes.Add("#include \"maputils.h\"");

        if (state.MobyOClasses.Contains(CHECKPOINT_MANAGER_OCLASS) || state.MobyOClasses.Contains(CHECKPOINT_OCLASS))
        {
            state.LDFlags.Add("-DCHECKPOINT");
            state.ObjectFiles.Add($"{FolderNames.CodeBuildSrcFolder}/checkpoint.o");
            state.Includes.Add("#include \"checkpoint.h\"");
            state.InitBody.Add($"checkpointInit();");
            state.GetGuberCase.Add("case CHECKPOINT_MANAGER_OCLASS: return checkpointGetGuber(moby);");
            state.GetGuberCase.Add("case CHECKPOINT_OCLASS: return checkpointGetGuber(moby);");
            state.HandleGuberEventCase.Add("case CHECKPOINT_MANAGER_OCLASS: checkpointHandleEvent(moby, event); break;");
            state.HandleGuberEventCase.Add("case CHECKPOINT_OCLASS: checkpointHandleEvent(moby, event); break;");
            state.MainBodyReady.Add("checkpointStart();");
        }

        if (state.MobyOClasses.Contains(MOVER_OCLASS))
        {
            state.LDFlags.Add("-DMOVER");
            state.ObjectFiles.Add($"{FolderNames.CodeBuildSrcFolder}/mover.o");
            state.Includes.Add("#include \"mover.h\"");
            state.InitBody.Add($"moverInit();");
            state.CleanupBody.Add("moverCleanup();");
            state.GetGuberCase.Add("case MOVER_OCLASS: return moverGetGuber(moby);");
            state.HandleGuberEventCase.Add("case MOVER_OCLASS: moverHandleEvent(moby, event); break;");
            state.MainBodyReady.Add("moverStart();");
        }

        if (state.MobyOClasses.Contains(PLATFORM_FLIPPER_OCLASS) || state.MobyOClasses.Contains(PLATFORM_PIVOT_OCLASS))
        {
            state.ObjectFiles.Add($"{FolderNames.CodeBuildSrcFolder}/platform.o");
            state.Includes.Add("#include \"platform.h\"");
            state.InitBody.Add($"platformInit();");
            state.GetGuberCase.Add("case PLATFORM_FLIPPER_MOBY_OCLASS: return platformGetGuber(moby);");
            state.GetGuberCase.Add("case PLATFORM_PIVOT_MOBY_OCLASS: return platformGetGuber(moby);");
            state.HandleGuberEventCase.Add("case PLATFORM_FLIPPER_MOBY_OCLASS: platformHandleEvent(moby, event); break;");
            state.HandleGuberEventCase.Add("case PLATFORM_PIVOT_MOBY_OCLASS: platformHandleEvent(moby, event); break;");
        }

        if (state.MobyOClasses.Contains(CONTROLLER_OCLASS))
        {
            state.LDFlags.Add("-DCONTROLLER");
            ControllerCodeGen.Generate(srcFolder, state);
            state.ObjectFiles.Add($"{FolderNames.CodeBuildSrcFolder}/controller.o");
            state.Includes.Add("#include \"controller.h\"");
            state.InitBody.Add($"controllerInit();");
            state.GetGuberCase.Add("case CONTROLLER_OCLASS: return controllerGetGuber(moby);");
            state.HandleGuberEventCase.Add("case CONTROLLER_OCLASS: controllerHandleEvent(moby, event); break;");
            state.MainBodyReady.Add("controllerStart();");
        }

        if (state.MobyOClasses.Contains(GATE_OCLASS) || state.MobyOClasses.Contains(SHIELD_OCLASS))
        {
            if (state.MobyOClasses.Contains(GATE_OCLASS)) state.LDFlags.Add("-DGATE");
            state.ObjectFiles.Add($"{FolderNames.CodeBuildSrcFolder}/gate.o");
            state.Includes.Add("#include \"gate.h\"");
            state.InitBody.Add($"gateInit();");
            state.GetGuberCase.Add("case GATE_OCLASS: return gateGetGuber(moby);");
            state.HandleGuberEventCase.Add("case GATE_OCLASS: gateHandleEvent(moby, event); break;");
            state.MainBodyReady.Add("gateStart();");
        }

        if (state.MobyOClasses.Contains(SHIELD_OCLASS))
        {
            state.LDFlags.Add("-DSHIELD");
            state.ObjectFiles.Add($"{FolderNames.CodeBuildSrcFolder}/shield.o");
            state.Includes.Add("#include \"shield.h\"");
            state.InitBody.Add("shieldInit();");
        }

        if (state.MobyOClasses.Contains(DREAD_GATE_OCLASS))
        {
            state.LDFlags.Add("-DDREAD_GATE");
            state.ObjectFiles.Add($"{FolderNames.CodeBuildSrcFolder}/dreadgate.o");
            state.Includes.Add("#include \"dreadgate.h\"");
            state.InitBody.Add("dreadGateInit();");
            state.GetGuberCase.Add("case DREAD_GATE_OCLASS: return dreadGateGetGuber(moby);");
            state.HandleGuberEventCase.Add("case DREAD_GATE_OCLASS: dreadGateHandleEvent(moby, event); break;");
        }

        if (state.MobyOClasses.Contains(MESSAGER_OCLASS))
        {
            state.ObjectFiles.Add($"{FolderNames.CodeBuildSrcFolder}/messager.o");
            state.Includes.Add("#include \"messager.h\"");
            state.InitBody.Add($"messagerInit();");
            state.DrawBody.Add($"messagerFrameUpdate();");
            state.CleanupBody.Add($"messagerCleanup();");
        }

        if (state.MobyOClasses.Contains(TIMER_OCLASS))
        {
            state.LDFlags.Add("-DTIMER");
            state.ObjectFiles.Add($"{FolderNames.CodeBuildSrcFolder}/timer.o");
            state.Includes.Add("#include \"timer.h\"");
            state.InitBody.Add("timerInit();");
            state.MainBodyReady.Add("timerStart();");
            state.DrawBody.Add("timerDraw();");
        }

        if (state.MobyOClasses.Contains(VOICEBOX_OCLASS))
        {
            state.LDFlags.Add("-DVOICEBOX");
            state.ObjectFiles.Add($"{FolderNames.CodeBuildSrcFolder}/voicebox.o");
            state.Includes.Add("#include \"voicebox.h\"");
            state.InitBody.Add("voiceboxInit();");
            state.GetGuberCase.Add("case VOICEBOX_OCLASS: return voiceboxGetGuber(moby);");
            state.HandleGuberEventCase.Add("case VOICEBOX_OCLASS: voiceboxHandleEvent(moby, event); break;");
            state.MainBodyReady.Add("voiceboxStart();");
        }

        if (state.MobyOClasses.Contains(GOALPAD_OCLASS))
        {
            state.ObjectFiles.Add($"{FolderNames.CodeBuildSrcFolder}/goalpad.o");
            state.Includes.Add("#include \"goalpad.h\"");
            state.InitBody.Add("goalpadInit();");
        }

        if (state.MobyOClasses.Contains(LASERBEAM_OCLASS))
        {
            state.ObjectFiles.Add($"{FolderNames.CodeBuildSrcFolder}/laserbeam.o");
            state.Includes.Add("#include \"laserbeam.h\"");
        }

        if (state.MobyOClasses.Contains(LASER_OCLASS))
        {
            state.ObjectFiles.Add($"{FolderNames.CodeBuildSrcFolder}/laser.o");
            state.Includes.Add("#include \"laser.h\"");
            state.InitBody.Add($"laserInit();");
            state.MainBodyReady.Add("laserStart();");
        }

        if (state.MobyOClasses.Contains(PVARPOKE_OCLASS))
        {
            state.ObjectFiles.Add($"{FolderNames.CodeBuildSrcFolder}/pvarpoke.o");
            state.Includes.Add("#include \"pvarpoke.h\"");
            state.InitBody.Add($"pvarpokeInit();");
            state.MainBodyReady.Add("pvarpokeStart();");
        }

        if (state.MobyOClasses.Contains(HACKER_ORB_OCLASS))
        {
            state.ObjectFiles.Add($"{FolderNames.CodeBuildSrcFolder}/hackerorb.o");
            state.Includes.Add("#include \"hackerorb.h\"");
            state.InitBody.Add($"hackerorbInit();");
            state.GetGuberCase.Add("case MOBY_ID_HACKER_ORB: return hackerorbGetGuber(moby);");
            state.HandleGuberEventCase.Add("case MOBY_ID_HACKER_ORB: hackerorbHandleEvent(moby, event); break;");
        }

        if (state.MobyOClasses.Contains(BLIP_OCLASS))
        {
            state.ObjectFiles.Add($"{FolderNames.CodeBuildSrcFolder}/blip.o");
            state.Includes.Add("#include \"blip.h\"");
            state.InitBody.Add($"blipInit();");
        }

        if (state.MobyOClasses.Contains(DUMMY_OCLASS))
        {
            state.ObjectFiles.Add($"{FolderNames.CodeBuildSrcFolder}/dummy.o");
            state.Includes.Add("#include \"dummy.h\"");
            state.InitBody.Add($"dummyInit();");
            state.GetGuberCase.Add("case DUMMY_OCLASS: return dummyGetGuber(moby);");
            state.HandleGuberEventCase.Add("case DUMMY_OCLASS: dummyHandleEvent(moby, event); break;");
            state.MainBodyReady.Add("dummyStart();");
        }

        if (state.MobyOClasses.Contains(LAUNCHSTREAM_OCLASS))
        {
            state.ObjectFiles.Add($"{FolderNames.CodeBuildSrcFolder}/launchstream.o");
            state.Includes.Add("#include \"launchstream.h\"");
            state.InitBody.Add($"launchstreamInit();");
        }

        if (state.MobyOClasses.Contains(HOLDER_OCLASS))
        {
            state.ObjectFiles.Add($"{FolderNames.CodeBuildSrcFolder}/holder.o");
            state.Includes.Add("#include \"holder.h\"");
            state.InitBody.Add($"holderInit();");
            state.GetGuberCase.Add("case HOLDER_OCLASS: return holderGetGuber(moby);");
            state.HandleGuberEventCase.Add("case HOLDER_OCLASS: holderHandleEvent(moby, event); break;");
            state.MainBodyReady.Add("holderStart();");
        }

        if (state.MobyOClasses.Contains(SOULCOLLECTOR_OCLASS))
        {
            state.LDFlags.Add("-DSOULCOLLECTOR");
            state.ObjectFiles.Add($"{FolderNames.CodeBuildSrcFolder}/soulcollector.o");
            state.Includes.Add("#include \"soulcollector.h\"");
            state.InitBody.Add($"soulcollectorInit();");
            state.GetGuberCase.Add("case SOULCOLLECTOR_OCLASS: return soulcollectorGetGuber(moby);");
            state.HandleGuberEventCase.Add("case SOULCOLLECTOR_OCLASS: soulcollectorHandleEvent(moby, event); break;");
            state.MainBodyReady.Add("soulcollectorStart();");
        }

    }

    public void Configure(BuildState state, BuildStateStage stage)
    {
        if (stage != BuildStateStage.BeforeBuild || state.RacVersion != RCVER.DL) return;

        if (state.MobyOClasses.Contains(LASER_OCLASS) && !state.MobyOClasses.Contains(LASERBEAM_OCLASS))
            state.MobyOClasses.Add(LASERBEAM_OCLASS);
        if (state.MobyOClasses.Contains(GOALPAD_OCLASS) && !state.MobyOClasses.Contains(CQ_NODE_BEAM_OCLASS))
            state.MobyOClasses.Add(CQ_NODE_BEAM_OCLASS);
        if (state.MobyOClasses.Contains(GATE_OCLASS) && !state.MobyOClasses.Contains(NODE_BASE_OCLASS))
            state.MobyOClasses.Add(NODE_BASE_OCLASS);
        if ((state.MobyOClasses.Contains(DUMMY_OCLASS) || state.MobyOClasses.Contains(HOLDER_OCLASS)) && !state.MobyOClasses.Contains(HEALTH_BOX_OCLASS))
            state.MobyOClasses.Add(HEALTH_BOX_OCLASS);
        if (state.MobyOClasses.Contains(DREAD_GATE_OCLASS))
            DreadGateCodeGen.Prepare(state);
        if (state.MobyOClasses.Contains(SHIELD_OCLASS))
            ShieldCodeGen.Prepare(state);
    }

    #region Menu Items

    [MenuItem("GameObject/Forge/Deadlocked/Custom Moby/Goal Pad", priority = 10)]
    public static void CreateGoalPadMoby()
    {
        var mapName = SceneManager.GetActiveScene().name;
        var hasGoalPadMoby = PackerHelper.ExtractAndInstallMoby(mapName, RCVER.DL, DLMapIds.SP_Catacrom, 1, GOALPAD_OCLASS);
        if (!hasGoalPadMoby)
        {
            Debug.LogError("Unable to import Goal Pad assets. Check the Forge importer settings and clean Deadlocked ISO.");
            return;
        }

        if (!UnityHelper.GetAssetPrefab(FolderNames.MobyFolder, GOALPAD_OCLASS.ToString(), RCVER.DL))
        {
            Debug.LogError("Unable to create Goal Pad: import moby 10020's model and core.bin from Catacrom. Check the Forge importer settings and clean Deadlocked ISO.");
            return;
        }

        if (!InstallMultiplayerMobyDependency("Goal Pad", CQ_NODE_BEAM_OCLASS)) return;

        var go = new GameObject("Goal Pad");
        var moby = go.AddComponent<Moby>();
        moby.OClass = GOALPAD_OCLASS;
        moby.RCVersion = RCVER.DL;
        moby.UpdateDistance = 255;
        moby.InitializePVarReferences();
        OnAfterCreateGameObject(go);
    }

    [MenuItem("GameObject/Forge/Deadlocked/Custom Moby/Dread Gate", priority = 10)]
    public static void CreateDreadGateMoby()
    {
        var mapName = SceneManager.GetActiveScene().name;
        var hasGateMoby = PackerHelper.ExtractAndInstallMoby(mapName, RCVER.DL, DLMapIds.SP_Sarathos, 2, DREAD_GATE_OCLASS);
        if (!hasGateMoby)
        {
            Debug.LogError("Unable to import Dread Gate assets. Check the Forge importer settings and clean Deadlocked ISO.");
            return;
        }
        
        if (!UnityHelper.GetAssetPrefab(FolderNames.MobyFolder, DREAD_GATE_OCLASS.ToString(), RCVER.DL))
        {
            Debug.LogError("Unable to create Dread Gate: moby 9254's model and core.bin must be imported. Check the Forge importer settings and clean Deadlocked ISO.");
            return;
        }

        var go = new GameObject("Dread Gate");
        var moby = go.AddComponent<Moby>();
        moby.OClass = DREAD_GATE_OCLASS;
        moby.RCVersion = RCVER.DL;
        moby.UpdateDistance = 255;
        moby.InitializePVarReferences();
        OnAfterCreateGameObject(go);
    }

    [MenuItem("GameObject/Forge/Deadlocked/Custom Moby/Mover", priority = 10)]
    public static void CreateMoverMoby()
    {
        var go = new GameObject("Mover");
        var moby = go.AddComponent<Moby>();
        moby.OClass = MOVER_OCLASS;
        moby.RCVersion = RCVER.DL;
        moby.UpdateDistance = 255;
        moby.PrefabOverride = UnityHelper.GetRaidsPrefab("Mover");
        moby.InitializePVarReferences();
        OnAfterCreateGameObject(go);
    }

    [MenuItem("GameObject/Forge/Deadlocked/Custom Moby/Checkpoint Manager", priority = 10)]
    public static void CreateCheckpointManagerMoby()
    {
        var go = new GameObject("Checkpoint Manager");
        var moby = go.AddComponent<Moby>();
        moby.OClass = CHECKPOINT_MANAGER_OCLASS;
        moby.RCVersion = RCVER.DL;
        moby.UpdateDistance = 255;
        //moby.PrefabOverride = UnityHelper.GetRaidsPrefab("NPC Controller");
        moby.InitializePVarReferences();
        OnAfterCreateGameObject(go);
    }

    [MenuItem("GameObject/Forge/Deadlocked/Custom Moby/Checkpoint", priority = 10)]
    public static void CreateCheckpointMoby()
    {
        var go = new GameObject("Checkpoint");
        var moby = go.AddComponent<Moby>();
        moby.OClass = CHECKPOINT_OCLASS;
        moby.RCVersion = RCVER.DL;
        moby.UpdateDistance = 255;
        moby.Color = new Color(1, 1, 1, 0.5f);
        moby.PrefabOverride = UnityHelper.GetRaidsPrefab("Checkpoint");
        moby.InitializePVarReferences();
        OnAfterCreateGameObject(go);
    }

    [MenuItem("GameObject/Forge/Deadlocked/Custom Moby/Controller", priority = 10)]
    public static void CreateControllerMoby()
    {
        var go = new GameObject("Controller");
        var moby = go.AddComponent<Moby>();
        moby.OClass = CONTROLLER_OCLASS;
        moby.RCVersion = RCVER.DL;
        moby.UpdateDistance = 255;
        moby.PrefabOverride = UnityHelper.GetRaidsPrefab("Controller");
        moby.InitializePVarReferences();
        OnAfterCreateGameObject(go);
    }

    [MenuItem("GameObject/Forge/Deadlocked/Custom Moby/Counter", priority = 10)]
    public static void CreateCounterMoby()
    {
        var go = new GameObject("Counter");
        var moby = go.AddComponent<Moby>();
        moby.OClass = COUNTER_OCLASS;
        moby.RCVersion = RCVER.DL;
        moby.PrefabOverride = UnityHelper.GetRaidsPrefab("Counter");
        moby.InitializePVarReferences();
        OnAfterCreateGameObject(go);
    }

    [MenuItem("GameObject/Forge/Deadlocked/Custom Moby/PVar Poke", priority = 10)]
    public static void CreatePVarPokeMoby()
    {
        var go = new GameObject("PVar Poke");
        var moby = go.AddComponent<Moby>();
        moby.OClass = PVARPOKE_OCLASS;
        moby.RCVersion = RCVER.DL;
        moby.UpdateDistance = 255;
        moby.PrefabOverride = UnityHelper.GetRaidsPrefab("PVarPoke");
        moby.InitializePVarReferences();
        OnAfterCreateGameObject(go);
    }

    [MenuItem("GameObject/Forge/Deadlocked/Custom Moby/Shield", priority = 10)]
    public static void CreateShieldMoby()
    {
        ShieldCodeGen.InstallCore();
        var go = new GameObject("Shield");
        var moby = go.AddComponent<Moby>();
        moby.OClass = SHIELD_OCLASS;
        moby.RCVersion = RCVER.DL;
        moby.UpdateDistance = 255;
        moby.Color = new Color(0.4f, 0.75f, 1f, 0.5f);
        moby.transform.localScale = Vector3.one * 5;
        moby.PrefabOverride = UnityHelper.GetRaidsPrefab("Shield");
        moby.InitializePVarReferences();
        OnAfterCreateGameObject(go);
    }

    [MenuItem("GameObject/Forge/Deadlocked/Custom Moby/Gate", priority = 10)]
    public static GameObject CreateGateMoby()
    {
        if (!InstallMultiplayerMobyDependency("Gate", NODE_BASE_OCLASS)) return null;

        var mobyBin = Convert.FromBase64String("sAAAAAEAAAEAAAAAAQD/AMAAAAAAAQAAAAEAAAABAABgAgAAq6qqPAAAAAAABQAAnFNJvZxTybycU8m8PMQHR3h4eIAAAAAQYAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAgqh7vgAAAACcU8m8N8QHRwH/AAAAAAAAJAAAADAAAAACABQAAAAAAAAAAAAAAAAAAgIAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAQAQAACAAEAJABAAANAwIIAAAAAAAAAAAQAAAAIAAAAAAAAKAAYAAAAAAAYABgAAAAAABgAKAAAAAAAKAAoAAAAAIBbwIAA28BAwBvAwECbwAAAAAAAAAAAAAAAAAAAADCgAh1AAAAEAAQABAAEAAAAAAAAAAAABAAEAAQABAAAAAAAAAtgQRu/gQBAACCBAOFhggHAQEBAAAAAAAxgQRskv8AAAQAAAAEAKBBAAAAAAAAAAAAAAAACAAAAAAAAAD/////AAAAAAYAAAAAAAAAAAAAAAAAAAA0AAAAAAAAAAEAAAAAAAgAAAAIACAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA9AAAAAAAAAAAAGAAYAAAAPQAAAAAAAAAAACgAGAAAAD0AAAAAAAAAAAAoACgAAAA9AAAAAAAAAAAAGAAoAAAAPQAAAAAgAAAAACgAGAAAAD0AAAAAIAAAAAAYABgAAAA9AAAAACAAAAAAGAAoP8AAPQAAAAAgAAAAACgAKD/AAAAAAAAAAAAAAAAAAAA/wAAAAAAAAAAAAAAAAAAAP8AAAD/AP8A/wD/AAAAAAD///////////////9AAQCA");

        // create gate core.bin (has collision)
        var gateMobyFolder = Path.Combine(FolderNames.GetLocalAssetFolder(FolderNames.MobyFolder, RCVER.DL), GATE_OCLASS.ToString());
        var gateCorePath = Path.Combine(gateMobyFolder, "core.bin");
        if (!File.Exists(gateCorePath))
        {
            Directory.CreateDirectory(gateMobyFolder);
            File.WriteAllBytes(gateCorePath, mobyBin);
        }

        var go = new GameObject("Gate");
        var moby = go.AddComponent<Moby>();
        moby.OClass = GATE_OCLASS;
        moby.RCVersion = RCVER.DL;
        moby.UpdateDistance = 255;
        moby.Color = new Color(1, 0, 0, 0.5f);
        moby.PrefabOverride = UnityHelper.GetRaidsPrefab("Gate");
        moby.InitializePVarReferences();

        OnAfterCreateGameObject(go);
        return go;
    }

    [MenuItem("GameObject/Forge/Deadlocked/Custom Moby/Messager", priority = 10)]
    public static void CreateMessagerMoby()
    {
        var go = new GameObject("Messager");
        var moby = go.AddComponent<Moby>();
        moby.OClass = MESSAGER_OCLASS;
        moby.RCVersion = RCVER.DL;
        moby.UpdateDistance = 255;
        moby.PrefabOverride = UnityHelper.GetRaidsPrefab("Messager");
        moby.InitializePVarReferences();
        OnAfterCreateGameObject(go);
    }

    [MenuItem("GameObject/Forge/Deadlocked/Custom Moby/Timer", priority = 10)]
    public static void CreateTimerMoby()
    {
        var go = new GameObject("Timer");
        var moby = go.AddComponent<Moby>();
        moby.OClass = TIMER_OCLASS;
        moby.RCVersion = RCVER.DL;
        moby.UpdateDistance = 255;
        moby.PrefabOverride = UnityHelper.GetRaidsPrefab("Messager");
        moby.InitializePVarReferences();
        OnAfterCreateGameObject(go);
    }

    [MenuItem("GameObject/Forge/Deadlocked/Custom Moby/Voicebox", priority = 10)]
    public static void CreateVoiceboxMoby()
    {
        var go = new GameObject("Voicebox");
        var moby = go.AddComponent<Moby>();
        moby.OClass = VOICEBOX_OCLASS;
        moby.RCVersion = RCVER.DL;
        moby.UpdateDistance = 255;
        moby.PrefabOverride = UnityHelper.GetRaidsPrefab("Messager");
        moby.InitializePVarReferences();
        OnAfterCreateGameObject(go);
    }

    [MenuItem("GameObject/Forge/Deadlocked/Custom Moby/Laser (Tripwire)", priority = 10)]
    public static void CreateLaserMoby()
    {
        var go = new GameObject("Laser (Tripwire)");
        var moby = go.AddComponent<Moby>();
        moby.OClass = LASER_OCLASS;
        moby.RCVersion = RCVER.DL;
        moby.UpdateDistance = 255;
        moby.Color = new Color(1, 1, 1, 0.5f);
        moby.PrefabOverride = UnityHelper.GetRaidsPrefab("Laser");
        moby.InitializePVarReferences();
        OnAfterCreateGameObject(go);
    }

    [MenuItem("GameObject/Forge/Deadlocked/Custom Moby/Radar Blip", priority = 10)]
    public static void CreateRadarBlipMoby()
    {
        var go = new GameObject("Radar Blip Moby");
        var moby = go.AddComponent<Moby>();
        moby.OClass = BLIP_OCLASS;
        moby.RCVersion = RCVER.DL;
        moby.UpdateDistance = 255;
        moby.Color = new Color(1, 1, 1, 0.5f);
        moby.PrefabOverride = UnityHelper.GetRaidsPrefab("Radar Blip");
        moby.InitializePVarReferences();
        OnAfterCreateGameObject(go);
    }

    [MenuItem("GameObject/Forge/Deadlocked/Custom Moby/Health Proxy", priority = 10)]
    public static void CreateHealthProxyMoby()
    {
        if (!InstallMultiplayerMobyDependency("Health Proxy", HEALTH_BOX_OCLASS)) return;

        var go = new GameObject("Health Proxy Moby");
        var moby = go.AddComponent<Moby>();
        moby.OClass = DUMMY_OCLASS;
        moby.RCVersion = RCVER.DL;
        moby.UpdateDistance = 255;
        moby.Color = new Color(1, 1, 1, 0.5f);
        moby.PrefabOverride = UnityHelper.GetRaidsPrefab("Health Proxy");
        moby.InitializePVarReferences();
        OnAfterCreateGameObject(go);
    }

    [MenuItem("GameObject/Forge/Deadlocked/Custom Moby/Launch Stream", priority = 10)]
    public static void CreateLaunchStreamMoby()
    {
        var go = new GameObject("Launch Stream Moby");
        var moby = go.AddComponent<Moby>();
        moby.OClass = LAUNCHSTREAM_OCLASS;
        moby.RCVersion = RCVER.DL;
        moby.UpdateDistance = 255;
        moby.Color = new Color(1, 1, 1, 0.5f);
        moby.PrefabOverride = UnityHelper.GetRaidsPrefab("Launch Stream");
        moby.InitializePVarReferences();
        OnAfterCreateGameObject(go);
    }

    [MenuItem("GameObject/Forge/Deadlocked/Custom Moby/Holdable Proxy", priority = 10)]
    public static void CreateHoldableProxyMoby()
    {
        if (!InstallMultiplayerMobyDependency("Holdable Proxy", HEALTH_BOX_OCLASS)) return;

        var go = new GameObject("Holdable Proxy Moby");
        var moby = go.AddComponent<Moby>();
        moby.OClass = HOLDER_OCLASS;
        moby.RCVersion = RCVER.DL;
        moby.UpdateDistance = 255;
        moby.Color = new Color(1, 1, 1, 0.5f);
        moby.PrefabOverride = UnityHelper.GetRaidsPrefab("Holdable Proxy");
        moby.InitializePVarReferences();
        OnAfterCreateGameObject(go);
    }

    private static bool InstallMultiplayerMobyDependency(string name, int oclass)
    {
        var mapName = SceneManager.GetActiveScene().name;
        if (PackerHelper.ExtractAndInstallMoby(mapName, RCVER.DL, DLMapIds.MP_Catacrom, -1, oclass))
            return true;

        Debug.LogError($"Unable to create {name}: could not import dependency {oclass}. Check the Forge importer settings and clean Deadlocked ISO.");
        return false;
    }

    private static void OnAfterCreateGameObject(GameObject go)
    {
        // place under selected object
        // or try and spawn on top of scene camera
        if (Selection.activeGameObject)
            go.transform.SetParent(Selection.activeGameObject.transform, false);
        else if (SceneView.lastActiveSceneView.camera)
            go.transform.position = SceneView.lastActiveSceneView.camera.transform.position + (SceneView.lastActiveSceneView.camera.transform.forward * 5);

        Selection.activeGameObject = go;
    }

    #endregion

}
