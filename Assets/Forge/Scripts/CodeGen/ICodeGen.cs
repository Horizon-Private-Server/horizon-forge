using System.Collections;
using System.Collections.Generic;
using System.Linq;
using UnityEngine;

public interface ICodeGen
{
    bool IsEnabled { get; }
    int CodeGenOrder { get; }
    void Configure(string buildFolder, CodeGenState state);

    public static void Run(string buildFolder, CodeGenState state)
    {
        var hooks = GameObject.FindObjectsOfType<MonoBehaviour>().Select(x => x.GetComponents<ICodeGen>()).SelectMany(x => x).Where(x => x != null).Distinct().OrderBy(x => x?.CodeGenOrder ?? 0).ToArray();
        foreach (var hook in hooks)
        {
            if (!hook.IsEnabled) continue;
            hook.Configure(buildFolder, state);
        }
    }
}
