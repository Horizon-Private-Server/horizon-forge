using System;
using System.Collections.Generic;
using System.Linq;
using Newtonsoft.Json;
using UnityEditor;
using UnityEngine;

public static class DialogCatalog
{
    private static DialogCatalogEntry[] _entries;
    private static Dictionary<int, DialogCatalogEntry> _byId;
    private static Dictionary<string, long> _options;

    public static DialogCatalogEntry[] Entries
    {
        get
        {
            if (_entries == null)
            {
                var asset = AssetDatabase.LoadAssetAtPath<TextAsset>("Assets/Forge/Scripts/Editor/Configuration/DialogCatalog.json");
                _entries = JsonConvert.DeserializeObject<DialogCatalogEntry[]>(asset.text);
            }
            return _entries;
        }
    }

    public static Dictionary<string, long> Options => _options ??= Entries.ToDictionary(
        entry => $"{entry.Speaker}/0x{entry.Id:X4}: {entry.Transcript}", entry => (long)entry.Id);

    public static DialogCatalogEntry Find(long id)
    {
        _byId ??= Entries.ToDictionary(entry => entry.Id);
        return id >= int.MinValue && id <= int.MaxValue && _byId.TryGetValue((int)id, out var entry) ? entry : null;
    }
}

public class DialogCatalogEntry
{
    public int Id;
    public string Speaker;
    public string Transcript;

    private string _searchText;
    private GUIContent _heading;
    private GUIContent _preview;
    private GUIContent _fullPreview;

    [JsonIgnore] public string SearchText => _searchText ??= $"0x{Id:X4} {Id} {Speaker} {Transcript} {Enum.GetName(typeof(DLDialogIds), Id)}".ToLowerInvariant();
    [JsonIgnore] public GUIContent Heading => _heading ??= new GUIContent($"0x{Id:X4} · {Speaker}", Transcript);
    [JsonIgnore] public GUIContent Preview => _preview ??= new GUIContent(Transcript.Replace('\n', ' '), Transcript);
    [JsonIgnore] public GUIContent FullPreview => _fullPreview ??= new GUIContent($"{Heading.text}\n{Transcript}");
}
