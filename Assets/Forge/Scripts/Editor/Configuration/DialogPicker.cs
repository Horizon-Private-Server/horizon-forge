using System;
using System.Globalization;
using System.Linq;
using UnityEditor;
using UnityEditor.IMGUI.Controls;
using UnityEngine;

public class DialogPicker : PopupWindowContent
{
    private const float RowHeight = 44;
    private readonly Action<int> _onSelect;
    private readonly SearchField _searchField = new SearchField();
    private readonly string[] _speakers;
    private DialogCatalogEntry[] _matches;
    private string _search = "";
    private int _speaker;
    private int _selected;
    private Vector2 _scroll;
    private Vector2 _previewScroll;
    private bool _focusSearch = true;
    private bool _scrollToSelection = true;
    private GUIStyle _previewStyle;

    private DialogPicker(long currentId, Action<int> onSelect)
    {
        _onSelect = onSelect;
        _speakers = new[] { "All speakers" }.Concat(DialogCatalog.Entries.Select(entry => entry.Speaker).Distinct().OrderBy(speaker => speaker)).ToArray();
        _matches = DialogCatalog.Entries;
        _selected = Math.Max(0, Array.FindIndex(_matches, entry => entry.Id == currentId));
    }

    public static void Draw(GUIContent label, long value, SerializedProperty valuesProperty, string key, bool showPreview = true)
    {
        var entry = DialogCatalog.Find(value);
        var rect = EditorGUILayout.GetControlRect();
        rect = EditorGUI.PrefixLabel(rect, label);
        var clearRect = new Rect(rect.xMax - 48, rect.y, 48, rect.height);
        rect.width -= 52;
        using (new EditorGUI.DisabledScope(value == 0))
        {
            if (GUI.Button(clearRect, new GUIContent("Clear", "Remove the selected dialog.")) && valuesProperty.serializedObject.targetObject is IPVarObject pvarObject)
            {
                pvarObject.GetPVarValues().SetPropertyKeyValue(valuesProperty, key, "0");
                valuesProperty.serializedObject.ApplyModifiedProperties();
            }
        }
        var content = new GUIContent(entry != null ? $"0x{entry.Id:X4} · {entry.Speaker}: {entry.Transcript}" : value == 0 ? "None (select dialog…)" : $"Select dialog… (0x{value:X4})", entry?.Transcript);
        if (EditorGUI.DropdownButton(rect, content, FocusType.Keyboard))
        {
            // resolve the property again when the popup commits, so no serialized handle outlives this inspector frame
            var owner = valuesProperty.serializedObject.targetObject;
            var propertyPath = valuesProperty.propertyPath;
            PopupWindow.Show(rect, new DialogPicker(value, id =>
            {
                if (!owner || !(owner is IPVarObject pvarObject)) return;
                using var serialized = new SerializedObject(owner);
                serialized.Update();
                pvarObject.GetPVarValues().SetPropertyKeyValue(serialized.FindProperty(propertyPath), key, id.ToString(CultureInfo.InvariantCulture));
                serialized.ApplyModifiedProperties();
                UnityEditorInternal.InternalEditorUtility.RepaintAllViews();
            }));
        }

        if (showPreview && entry != null)
            EditorGUILayout.HelpBox($"{entry.Speaker} · 0x{entry.Id:X4}\n{entry.Transcript}", MessageType.None);
    }

    public override Vector2 GetWindowSize() => new Vector2(640, 520);

    public override void OnGUI(Rect rect)
    {
        _previewStyle ??= new GUIStyle(EditorStyles.wordWrappedLabel) { padding = new RectOffset(4, 4, 4, 4) };
        var searchRect = new Rect(8, 8, rect.width - 16, 20);
        var speakerRect = new Rect(8, 36, rect.width - 16, 20);
        var listRect = new Rect(8, 84, rect.width - 16, rect.height - 244);
        var previewRect = new Rect(8, listRect.yMax + 8, rect.width - 16, 112);
        var buttonRect = new Rect(rect.width - 128, rect.height - 32, 120, 24);

        HandleKeyboard();
        EditorGUI.BeginChangeCheck();
        _search = _searchField.OnGUI(searchRect, _search);
        _speaker = EditorGUI.Popup(speakerRect, "Speaker", _speaker, _speakers);
        if (EditorGUI.EndChangeCheck())
        {
            var terms = _search.ToLowerInvariant().Split((char[])null, StringSplitOptions.RemoveEmptyEntries);
            _matches = DialogCatalog.Entries.Where(entry =>
                (_speaker == 0 || entry.Speaker == _speakers[_speaker]) && terms.All(term => entry.SearchText.Contains(term))).ToArray();
            _selected = 0;
            _scroll = Vector2.zero;
            _previewScroll = Vector2.zero;
        }

        if (_focusSearch)
        {
            _searchField.SetFocus();
            _focusSearch = false;
        }

        GUI.Label(new Rect(8, 62, rect.width - 16, 18), $"{_matches.Length:N0} dialogs · Search speaker, words, enum name, or hex/decimal ID", EditorStyles.miniLabel);
        if (_scrollToSelection)
        {
            _scroll.y = Mathf.Clamp(_scroll.y, (_selected + 1) * RowHeight - listRect.height, _selected * RowHeight);
            _scroll.y = Mathf.Max(0, _scroll.y);
            _scrollToSelection = false;
        }

        // draw only visible rows, keeping the full catalog responsive
        var viewRect = new Rect(0, 0, listRect.width - 18, _matches.Length * RowHeight);
        _scroll = GUI.BeginScrollView(listRect, _scroll, viewRect);
        int first = Mathf.Max(0, (int)(_scroll.y / RowHeight));
        int last = Mathf.Min(_matches.Length, Mathf.CeilToInt((_scroll.y + listRect.height) / RowHeight));
        for (int i = first; i < last; ++i)
        {
            var row = new Rect(0, i * RowHeight, viewRect.width, RowHeight);
            if (i == _selected) EditorGUI.DrawRect(row, new Color(0.24f, 0.49f, 0.78f, 0.35f));
            GUI.Label(new Rect(4, row.y + 2, row.width - 8, 18), _matches[i].Heading, EditorStyles.boldLabel);
            GUI.Label(new Rect(4, row.y + 21, row.width - 8, 18), _matches[i].Preview, EditorStyles.label);
            if (Event.current.type == EventType.MouseDown && row.Contains(Event.current.mousePosition))
            {
                _selected = i;
                _previewScroll = Vector2.zero;
                if (Event.current.clickCount == 2) Commit();
                Event.current.Use();
                editorWindow.Repaint();
            }
        }
        GUI.EndScrollView();

        if (_matches.Length == 0)
            GUI.Label(listRect, "No dialogs match this search.", EditorStyles.centeredGreyMiniLabel);
        else
        {
            var preview = _matches[_selected].FullPreview;
            var previewView = new Rect(0, 0, previewRect.width - 18, _previewStyle.CalcHeight(preview, previewRect.width - 18));
            _previewScroll = GUI.BeginScrollView(previewRect, _previewScroll, previewView);
            GUI.Label(previewView, preview, _previewStyle);
            GUI.EndScrollView();
        }

        using (new EditorGUI.DisabledScope(_matches.Length == 0))
            if (GUI.Button(buttonRect, "Use Dialog")) Commit();
        GUI.Label(new Rect(8, buttonRect.y, rect.width - 144, 24), "↑/↓ to browse · Enter to select · Esc to close", EditorStyles.miniLabel);
    }

    private void HandleKeyboard()
    {
        var evt = Event.current;
        if (evt.type != EventType.KeyDown) return;
        switch (evt.keyCode)
        {
            case KeyCode.Escape:
                editorWindow.Close();
                evt.Use();
                return;
            case KeyCode.Return:
            case KeyCode.KeypadEnter:
                if (_matches.Length > 0) Commit();
                evt.Use();
                return;
            case KeyCode.UpArrow:
            case KeyCode.DownArrow:
                if (_matches.Length == 0) return;
                _selected = Mathf.Clamp(_selected + (evt.keyCode == KeyCode.UpArrow ? -1 : 1), 0, _matches.Length - 1);
                _previewScroll = Vector2.zero;
                _scrollToSelection = true;
                evt.Use();
                editorWindow.Repaint();
                return;
        }
    }

    private void Commit()
    {
        _onSelect(_matches[_selected].Id);
        editorWindow.Close();
        GUIUtility.ExitGUI();
    }
}
