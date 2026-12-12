using System;
using System.Collections;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Threading.Tasks;
using UnityEngine;
using UnityEngine.SceneManagement;

public class CodeManager : MonoBehaviour
{
    public bool Enabled = false;

    public async Task<bool> Build(string map, int racVersion)
    {
        // DL only atm
        if (racVersion != RCVER.DL) return false;

#if DOCKER
        var folder = FolderNames.GetMapCodeBuildFolder(map, racVersion);
        var res = await DockerManager.RunCommandWithContainer("/bin/sh", "-c", $"cd \"/{folder}\" && make");
        var succeeded = res.ExitCode == 0;
        var logPath = Path.GetFullPath(Path.Combine(folder, "build.log"));
        File.WriteAllText(logPath, $"Exit code: {res.ExitCode}\n\nSTDOUT:\n{res.Stdout}\n\nSTDERR:\n{res.Stderr}");
        Dispatcher.RunOnMainThread(() =>
        {
            if (succeeded)
            {
                Debug.Log($"Custom code build succeeded. Full build log: {logPath}");
                return;
            }

            var compilerErrors = (res.Stderr ?? string.Empty)
                .Split(new[] { "\r\n", "\n" }, StringSplitOptions.None)
                .Select(line => line.Trim())
                .Where(line => !string.IsNullOrWhiteSpace(line));

            foreach (var compilerError in compilerErrors)
                Debug.LogError(compilerError);

            Debug.LogError($"Custom code build failed (exit code {res.ExitCode}). Full build log: {logPath}");
        });

        return succeeded;
#else
        Debug.LogError("Custom code rebuild detected but docker is not installed & activated. Please configure the Code Manager inside your Map GameObject.", this.gameObject);
        return false;
#endif
    }

    public bool Generate(ForgeBuilder.RebuildContext ctx, CodeGenState state)
    {
        var scene = SceneManager.GetActiveScene();
        if (scene == null) return false;

        var mapConfig = GameObject.FindObjectOfType<MapConfig>();
        if (!mapConfig) return false;

        // only DL is supported atm
        if (ctx.RacVersion != RCVER.DL) return false;

        state.Includes.Add($"#include \"common.h\"");
        state.ObjectFiles.Add("src/main.o");
        state.ObjectFiles.Add("src/common.o");

        // 
        var outDir = FolderNames.GetMapCodeBuildFolder(scene.name, RCVER.DL);
        var outIncludeDir = Path.Combine(outDir, FolderNames.CodeBuildIncludeFolder);
        var outSrcDir = Path.Combine(outDir, FolderNames.CodeBuildSrcFolder);
        var cMainPath = Path.Combine(outSrcDir, "main.c");

        // reset src/include directories on full rebuild
        if (ctx.IsFullRebuild)
        {
            if (Directory.Exists(outIncludeDir)) Directory.Delete(outIncludeDir, true);
            if (Directory.Exists(outSrcDir)) Directory.Delete(outSrcDir, true);
            Directory.CreateDirectory(outIncludeDir);
            Directory.CreateDirectory(outSrcDir);
        }
        else
        {
            if (!Directory.Exists(outIncludeDir)) Directory.CreateDirectory(outIncludeDir);
            if (!Directory.Exists(outSrcDir)) Directory.CreateDirectory(outSrcDir);
        }

        // pass to generators
        state.MobyOClasses.UnionWith(ctx.MobyOClasses);
        ICodeGen.Run(outDir, state);

        // copy base into working dir
        CopySourceFilesIntoWorkingDirectory(FolderNames.GetCodeGenFolder(RCVER.DL, "base"), outDir);

		// copy mod code folder into working dir
		var modCodeFolder = Path.Combine(FolderNames.GetMapFolder(ctx.MapSceneName), FolderNames.ModCodeFolder, $"rc{ctx.RacVersion}");
		if (!Directory.Exists(modCodeFolder)) Directory.CreateDirectory(modCodeFolder);
		if (Directory.Exists(modCodeFolder))
		{
			var modCodeFiles = CopySourceFilesIntoWorkingDirectory(modCodeFolder, outDir);
			foreach (var modCodeFile in modCodeFiles)
			{
				var fileName = Path.GetFileName(modCodeFile);
				if (fileName.EndsWith(".c"))
				{
					var relativePath = Path.GetRelativePath(outSrcDir, modCodeFile);
					state.ObjectFiles.Add("src/" + Path.ChangeExtension(relativePath, ".o").Replace('\\', '/'));

					// check for special functions
					CheckForSpecialFunctions(state, File.ReadAllText(modCodeFile));
				}
			}
		}

        // update main.c
        var cMainContent = File.ReadAllText(cMainPath)
            .Replace("##INCLUDES##", string.Join("\n", state.Includes))
            .Replace("##DECLARATIONS##", string.Join("\n", state.Declarations))
            .Replace("##FUNCTIONS##", string.Join("\n", state.Functions))
            .Replace("##LOADBODY##", string.Join("\n", state.LoadBody.Select(x => Indent(x, 1))))
            .Replace("##INITBODY##", string.Join("\n", state.InitBody.Select(x => Indent(x, 1))))
            .Replace("##CLEANUPBODY##", string.Join("\n", state.CleanupBody.Select(x => Indent(x, 1))))
            .Replace("##MAINBODYREADY##", string.Join("\n", state.MainBodyReady.Select(x => Indent(x, 2))))
            .Replace("##MAINBODY##", string.Join("\n", state.MainBody.Select(x => Indent(x, 1))))
            .Replace("##STARTBODY##", string.Join("\n", state.StartBody.Select(x => Indent(x, 1))))
            .Replace("##DRAWBODY##", string.Join("\n", state.DrawBody.Select(x => Indent(x, 1))))
            .Replace("##GETGUBERCASES##", string.Join("\n", state.GetGuberCase.Select(x => Indent(x, 2))))
            .Replace("##HANDLEEVENTCASES##", string.Join("\n", state.HandleGuberEventCase.Select(x => Indent(x, 2))))
            ;
        File.WriteAllText(cMainPath, cMainContent);

        // update linkfile
        var linkfilePath = Path.Combine(outDir, "linkfile");
        var linkfileContent = File.ReadAllText(linkfilePath)
            .Replace("##ADDRESS##", state.SeparateCodeFile ? "0x01B80000" : "0x01EF0000")
            ;
        File.WriteAllText(linkfilePath, linkfileContent);


        // update makefile
        var makefileInPath = Path.Combine(outDir, state.SeparateCodeFile ? "Makefile.code" : "Makefile");
        var makefileOutPath = Path.Combine(outDir, "Makefile");
        var makefileContent = File.ReadAllText(makefileInPath)
            .Replace("##EEOBJS##", string.Join(" ", state.ObjectFiles))
            .Replace("##EELDFLAGS##", string.Join("", state.LDFlags.Select(x => $"{x} \\\n\t")).Trim().TrimEnd('\\') + "\n")
            .Replace("##EEBUILD##", state.Debug ? "DEBUG" : "RELEASE")
            .Replace("##MAPNAME##", mapConfig.MapFilename)
            ;
        File.WriteAllText(makefileOutPath, makefileContent);

        // write hook
        File.WriteAllBytes(Path.Combine(outDir, "hook.bin"), BitConverter.GetBytes(0x08000000 | (0x01EF0000 >> 2)));

        return true;
    }

    public void PostBuild(CodeGenState state)
    {

    }

    string Indent(string str, int indent)
    {
        if (str == null) return null;

        return str.Trim().PadLeft(str.Trim().Length + (indent * 2), ' ');
    }

    public static string[] CopySourceFilesIntoWorkingDirectory(string srcFolder, string destFolder)
    {
        var copiedFiles = new List<string>();
        var outIncludeDir = Path.Combine(destFolder, FolderNames.CodeBuildIncludeFolder);
        var outSrcDir = Path.Combine(destFolder, FolderNames.CodeBuildSrcFolder);
        var baseFiles = Directory.EnumerateFiles(srcFolder, "*.*", SearchOption.AllDirectories);
        foreach (var baseFile in baseFiles)
        {
            var subPath = Path.GetRelativePath(srcFolder, baseFile);

			// hidden
			if (!string.IsNullOrEmpty(subPath) && subPath.StartsWith("."))
				continue;

            string outPath;
            switch (Path.GetExtension(baseFile))
            {
                case ".meta":
                    {
                        // skip meta files
                        continue;
                    }
                case ".h":
                    {
                        outPath = Path.Combine(outIncludeDir, subPath);
                        break;
                    }
                case ".c":
                    {
                        outPath = Path.Combine(outSrcDir, subPath);
                        break;
                    }
                case ".s":
                    {
						if (Path.GetFileName(baseFile) == "crt0.s")
                        	outPath = Path.Combine(destFolder, subPath);
						else
                        	outPath = Path.Combine(outSrcDir, subPath);
                        break;
                    }
                default:
                    {
						outPath = null;
						if (Path.GetFileNameWithoutExtension(baseFile).StartsWith("makefile", StringComparison.InvariantCultureIgnoreCase)
							|| Path.GetFileNameWithoutExtension(baseFile).StartsWith("linkfile", StringComparison.InvariantCultureIgnoreCase))
						{
							outPath = Path.Combine(destFolder, subPath);
						}
                        break;
                    }
            }

            if (!string.IsNullOrEmpty(outPath))
            {
                if (!Directory.Exists(Path.GetDirectoryName(outPath))) Directory.CreateDirectory(Path.GetDirectoryName(outPath));
                File.Copy(baseFile, outPath, true);
                copiedFiles.Add(outPath);
            }
        }

        return copiedFiles.ToArray();
    }

	private static void CheckForSpecialFunctions(CodeGenState state, string code)
	{
		if (string.IsNullOrEmpty(code))
			return;

		// auto add modLoad()
		if (code.Contains("void modLoad(void)") && !state.LoadBody.Contains("modLoad();"))
		{
			state.Declarations.Add("void modLoad(void);");
			state.LoadBody.Add("modLoad();");
		}
		
		// auto add modInit()
		if (code.Contains("void modInit(void)") && !state.InitBody.Contains("modInit();"))
		{
			state.Declarations.Add("void modInit(void);");
			state.InitBody.Add("modInit();");
		}
		
		// auto add modUpdate()
		if (code.Contains("void modUpdate(void)") && !state.MainBodyReady.Contains("modUpdate();"))
		{
			state.Declarations.Add("void modUpdate(void);");
			state.MainBodyReady.Add("modUpdate();");
		}
		
		// auto add modStart()
		if (code.Contains("void modStart(void)") && !state.StartBody.Contains("modStart();"))
		{
			state.Declarations.Add("void modStart(void);");
			state.StartBody.Add("modStart();");
		}
		
		// auto add modDraw()
		if (code.Contains("void modDraw(void)") && !state.DrawBody.Contains("modDraw();"))
		{
			state.Declarations.Add("void modDraw(void);");
			state.DrawBody.Add("modDraw();");
		}
		
		// auto add modCleanup()
		if (code.Contains("void modCleanup(void)") && !state.CleanupBody.Contains("modCleanup();"))
		{
			state.Declarations.Add("void modCleanup(void);");
			state.CleanupBody.Add("modCleanup();");
		}
	}
}

public class CodeGenState
{
    public HashSet<int> MobyOClasses { get; set; } = new HashSet<int>();
    public bool Debug { get; set; } = false;
    public bool SeparateCodeFile { get; set; } = false;

    // main.c
    public List<string> Includes { get; set; } = new List<string>();
    public List<string> Declarations { get; set; } = new List<string>();
    public List<string> Functions { get; set; } = new List<string>();
    public List<string> LoadBody { get; set; } = new List<string>();
    public List<string> InitBody { get; set; } = new List<string>();
    public List<string> CleanupBody { get; set; } = new List<string>();
    public List<string> DrawBody { get; set; } = new List<string>();
    public List<string> StartBody { get; set; } = new List<string>();
    public List<string> MainBodyReady { get; set; } = new List<string>();
    public List<string> MainBody { get; set; } = new List<string>();
    public List<string> HandleGuberEventCase { get; set; } = new List<string>();
    public List<string> GetGuberCase { get; set; } = new List<string>();

    // makefile
    public List<string> ObjectFiles { get; set; } = new List<string>();
    public List<string> LDFlags { get; set; } = new List<string>();

    // extra
    public Dictionary<string, List<string>> Meta { get; set; } = new Dictionary<string, List<string>>();
}
