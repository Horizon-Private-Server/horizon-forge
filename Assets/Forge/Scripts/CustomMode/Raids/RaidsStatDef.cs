using System;
using System.Linq;
using System.Text;
using System.Text.RegularExpressions;
using UnityEngine;

[AddComponentMenu("Forge/Raids/Raids Stat Definition")]
[DisallowMultipleComponent]
public class RaidsStatDef : MonoBehaviour
{
    public const int MaxStats = 16;
    public const int StorageKeySize = 32;
    public const int NameSize = 64;

    [Tooltip("Permanent identifier within this map, for example arena_waves. Changing this key starts a new stat; renaming the GameObject preserves progress.")]
    public string StorageKey;

    [Tooltip("Show this stat's name and saved value in Planet Select.")]
    public bool ShowInPlanetSelect = true;

    [Tooltip("Track updates in this DZO installation's cumulative stats. Server saves and Planet Select are unaffected. When enabled, explicit SET operations overwrite DZO values across accounts.")]
    public bool TrackInDzo = true;

    public string Name => gameObject.name;

    public void ValidateConfig()
    {
        if (string.IsNullOrEmpty(StorageKey) || StorageKey.Length >= StorageKeySize
            || !Regex.IsMatch(StorageKey, @"\A[a-zA-Z0-9_]+\z"))
            throw new InvalidOperationException($"{Name}: stat storage keys must contain 1-31 ASCII letters, numbers, or underscores.");

        if (string.IsNullOrEmpty(Name) || Encoding.UTF8.GetByteCount(Name) >= NameSize
            || Name.Any(c => c < ' '))
            throw new InvalidOperationException($"{Name}: stat names must contain 1-63 UTF-8 bytes without control characters for DZO sync.");
    }
}
