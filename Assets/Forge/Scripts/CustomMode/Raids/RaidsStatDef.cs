using System;
using System.Text.RegularExpressions;
using UnityEngine;

[AddComponentMenu("Forge/Raids/Raids Stat Definition")]
[DisallowMultipleComponent]
public class RaidsStatDef : MonoBehaviour
{
    public const int MaxStats = 16;
    public const int StorageKeySize = 32;

    [Tooltip("Permanent identifier within this map, for example arena_waves. Changing this key starts a new stat; renaming the GameObject preserves progress.")]
    public string StorageKey;

    [Tooltip("Show this stat's name and saved value in Planet Select.")]
    public bool ShowInPlanetSelect = true;

    public string Name => gameObject.name;

    public void ValidateConfig()
    {
        if (string.IsNullOrEmpty(StorageKey) || StorageKey.Length >= StorageKeySize
            || !Regex.IsMatch(StorageKey, @"\A[a-zA-Z0-9_]+\z"))
            throw new InvalidOperationException($"{Name}: stat storage keys must contain 1-31 ASCII letters, numbers, or underscores.");
    }
}
