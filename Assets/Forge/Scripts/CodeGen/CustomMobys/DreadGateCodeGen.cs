using System;
using System.IO;
using System.Linq;
using UnityEngine;

public static class DreadGateCodeGen
{
    public static void Prepare(BuildState state)
    {
        var mapConfig = UnityEngine.Object.FindObjectOfType<MapConfig>();
        var gates = mapConfig.GetMobys(RCVER.DL).Where(moby => moby.OClass == CommonCodeGen.DREAD_GATE_OCLASS).ToArray();
        if (gates.Length == 0) return;

        var bounds = GetClosedBounds();
        var center = bounds.center.SwizzleXZY();
        var size = bounds.size.SwizzleXZY();
        if (!center.IsFinite() || !size.IsFinite() || size.x <= 0 || size.y <= 0 || size.z <= 0)
            throw new InvalidOperationException("Dread Gate model needs finite, positive geometry dimensions.");

        foreach (var gate in gates)
        {
            gate.InitializePVarReferences();
            Validate(gate);
            gate.UpdatePVars();

            // internal geometry data, always derived from the model rather than editor overrides
            using var writer = new BinaryWriter(new MemoryStream(gate.PVars, true));
            writer.BaseStream.Position = 1;
            writer.Write(new byte[3]);
            writer.BaseStream.Position = 12;
            writer.Write(new byte[4]);
            writer.Write(center.x);
            writer.Write(center.y);
            writer.Write(center.z);
            writer.Write(0f);
            writer.Write(size.x);
            writer.Write(size.y);
            writer.Write(size.z);
            writer.Write(0f);
            writer.Write(new byte[64]); // runtime state starts empty
        }

        // generate collider
        var directory = Path.Combine(FolderNames.GetLocalAssetFolder(FolderNames.MobyFolder, RCVER.DL), CommonCodeGen.DREAD_GATE_COLLIDER_OCLASS.ToString());
        Directory.CreateDirectory(directory);
        File.WriteAllBytes(Path.Combine(directory, "core.bin"), CreateCollisionCore());
        if (!state.MobyOClasses.Contains(CommonCodeGen.DREAD_GATE_COLLIDER_OCLASS))
            state.MobyOClasses.Add(CommonCodeGen.DREAD_GATE_COLLIDER_OCLASS);
    }

    private static void Validate(Moby gate)
    {
        foreach (var path in new[] { ".Opening Seconds", ".Closing Seconds" })
        {
            var seconds = gate.GetPVarValue<float>(path);
            if (seconds < 0 || float.IsNaN(seconds) || float.IsInfinity(seconds))
                throw new InvalidOperationException($"Dread Gate '{gate.name}' needs finite, nonnegative {path.Substring(1)}.");
        }
    }

    private static Bounds GetClosedBounds()
    {
        var prefab = UnityHelper.GetAssetPrefab(FolderNames.MobyFolder, CommonCodeGen.DREAD_GATE_OCLASS.ToString(), RCVER.DL);
        var corePath = Path.Combine(FolderNames.GetLocalAssetFolder(FolderNames.MobyFolder, RCVER.DL),
            CommonCodeGen.DREAD_GATE_OCLASS.ToString(), "core.bin");
        if (!prefab || !File.Exists(corePath))
            throw new InvalidOperationException("Import moby 9254's model and core.bin before building a Dread Gate.");

        float modelScale;
        using (var reader = new BinaryReader(File.OpenRead(corePath)))
        {
            reader.BaseStream.Position = 0x24;
            modelScale = reader.ReadSingle();
        }
        if (modelScale <= 0 || float.IsNaN(modelScale) || float.IsInfinity(modelScale))
            throw new InvalidOperationException("Dread Gate model has an invalid native scale.");

        // imported vertices include the native class scale; runtime Moby.Scale also includes it
        var rootInverse = prefab.transform.worldToLocalMatrix;
        var bounds = new Bounds();
        var initialized = false;
        void Include(Mesh mesh, Transform transform)
        {
            if (!mesh) return;
            var matrix = rootInverse * transform.localToWorldMatrix;
            foreach (var vertex in mesh.vertices)
            {
                var point = matrix.MultiplyPoint3x4(vertex) / modelScale;
                if (!initialized)
                {
                    bounds = new Bounds(point, Vector3.zero);
                    initialized = true;
                }
                else bounds.Encapsulate(point);
            }
        }

        foreach (var renderer in prefab.GetComponentsInChildren<SkinnedMeshRenderer>(true))
            Include(renderer.sharedMesh, renderer.transform);
        foreach (var filter in prefab.GetComponentsInChildren<MeshFilter>(true))
            Include(filter.sharedMesh, filter.transform);
        if (!initialized)
            throw new InvalidOperationException("Dread Gate model contains no bind-pose vertices to fit collision.");
        return bounds;
    }

    public static byte[] CreateCollisionCore()
    {
        using var stream = new MemoryStream();
        using var writer = new BinaryWriter(stream);

        // invisible class with a unit box, eight packed vertices and twelve outward-facing triangles
        writer.Write(new byte[0x50]);
        stream.Position = 0x10;
        writer.Write(0x50);
        stream.Position = 0x24;
        writer.Write(1f);
        stream.Position = 0x3c;
        writer.Write(Mathf.Sqrt(3) * 1024f);
        stream.Position = 0x44;
        writer.Write((ushort)0x86); // hidden, no update, no post-update
        stream.Position = 0x50;
        writer.Write(0);
        writer.Write(0); // primitive bytes
        writer.Write(12 * 4); // triangle bytes follow the vertices
        writer.Write(8 * 8); // packed vertex bytes
        for (var i = 0; i < 8; ++i)
        {
            writer.Write((short)((i & 1) == 0 ? -1024 : 1024));
            writer.Write((short)((i & 2) == 0 ? -1024 : 1024));
            writer.Write((short)((i & 4) == 0 ? -1024 : 1024));
            writer.Write((short)0);
        }
        byte[] triangles = {
            0, 4, 6, 0, 6, 2, 1, 3, 7, 1, 7, 5,
            0, 1, 5, 0, 5, 4, 2, 6, 7, 2, 7, 3,
            0, 2, 3, 0, 3, 1, 4, 5, 7, 4, 7, 6
        };
        for (var i = 0; i < triangles.Length; i += 3)
        {
            // native collision uses the opposite winding from the box face list
            writer.Write(triangles[i]);
            writer.Write(triangles[i + 2]);
            writer.Write(triangles[i + 1]);
            writer.Write((byte)0x6f); // normal solid surface, included in mob sight/movement queries
        }
        return stream.ToArray();
    }
}
