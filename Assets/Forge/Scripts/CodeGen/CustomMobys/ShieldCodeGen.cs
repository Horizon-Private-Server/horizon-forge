using System;
using System.Collections.Generic;
using System.IO;
using UnityEngine;

public static class ShieldCodeGen
{
    public static void Prepare(BuildState state)
    {
        var mapConfig = UnityEngine.Object.FindObjectOfType<MapConfig>();
        foreach (var moby in mapConfig.GetMobys(RCVER.DL))
        {
            if (moby.OClass != CommonCodeGen.SHIELD_OCLASS) continue;

            moby.InitializePVarReferences();
            moby.UpdatePVars();

            // preserve the authored tint before native lighting replaces PrimaryColor
            var color = moby.Color;
            var rgb = (uint)(Mathf.Clamp01(color.r) * 128)
                | ((uint)(Mathf.Clamp01(color.g) * 128) << 8)
                | ((uint)(Mathf.Clamp01(color.b) * 128) << 16);
            using var writer = new BinaryWriter(new MemoryStream(moby.PVars, true));
            writer.BaseStream.Position = 4;
            writer.Write(rgb);
        }

        InstallCore();
    }

    public static void InstallCore()
    {
        var directory = Path.Combine(FolderNames.GetLocalAssetFolder(FolderNames.MobyFolder, RCVER.DL), CommonCodeGen.SHIELD_OCLASS.ToString());
        Directory.CreateDirectory(directory);
        File.WriteAllBytes(Path.Combine(directory, "core.bin"), CreateCollisionCore());
    }

    public static byte[] CreateCollisionCore()
    {
        const int segments = 16;
        const int rings = 8;
        const byte collisionId = 0x68; // nonwalkable surface 0x08, preserving the upper bits
        var vertices = new List<(short x, short y, short z)> { (0, 0, 1024) };
        var triangles = new List<byte>();
        for (var ring = 1; ring < rings; ++ring)
        {
            var pitch = Math.PI * ring / rings;
            for (var segment = 0; segment < segments; ++segment)
            {
                var yaw = Math.PI * 2 * segment / segments;
                vertices.Add(((short)Math.Round(1024 * Math.Sin(pitch) * Math.Cos(yaw)),
                    (short)Math.Round(1024 * Math.Sin(pitch) * Math.Sin(yaw)),
                    (short)Math.Round(1024 * Math.Cos(pitch))));
            }
        }
        var bottom = vertices.Count;
        vertices.Add((0, 0, -1024));

        // both sides block movement, including when a shield is enabled around an actor
        void Triangle(int a, int b, int c)
        {
            triangles.AddRange(new[] { (byte)a, (byte)b, (byte)c, collisionId,
                (byte)a, (byte)c, (byte)b, collisionId });
        }
        for (var segment = 0; segment < segments; ++segment)
        {
            var next = (segment + 1) % segments;
            Triangle(0, 1 + segment, 1 + next);
            Triangle(bottom, 1 + (rings - 2) * segments + next, 1 + (rings - 2) * segments + segment);
            for (var ring = 0; ring < rings - 2; ++ring)
            {
                var a = 1 + ring * segments + segment;
                var b = 1 + ring * segments + next;
                Triangle(a, a + segments, b);
                Triangle(b, a + segments, b + segments);
            }
        }

        using var stream = new MemoryStream();
        using var writer = new BinaryWriter(stream);
        writer.Write(new byte[0x80]);
        stream.Position = 0x0c;
        writer.Write((byte)1);
        stream.Position = 0x10;
        writer.Write(0x80);
        stream.Position = 0x24;
        writer.Write(1f); // moby scale is the world radius
        stream.Position = 0x3c;
        writer.Write(1024f);
        stream.Position = 0x44;
        writer.Write((ushort)0x86); // invisible until the custom update is installed
        stream.Position = 0x48;
        writer.Write(0x50); // native sequence pointer table

        // map loading refreshes animation bounds before the custom init runs
        stream.Position = 0x50;
        writer.Write(0f);
        writer.Write(0f);
        writer.Write(0f);
        writer.Write(1024f);
        writer.Write((byte)1); // one stationary frame, no joints
        writer.Write((byte)0xff); // no desired sound
        writer.Write((ushort)0); // no triggers
        writer.Write(0);
        writer.Write(0);
        writer.Write(0x70); // empty 16-byte frame header, already zeroed above

        stream.Position = 0x80;
        writer.Write(0);
        writer.Write(32); // native sphere primitive
        writer.Write(triangles.Count);
        writer.Write(vertices.Count * 8);
        writer.Write((byte)1); // fixed sphere, independent of skeleton joints
        writer.Write(collisionId);
        // native queries stop after the record whose signed mask is negative
        writer.Write((ushort)0x8003); // final primitive, both normal and alternate queries
        writer.Write(new byte[12]);
        writer.Write(0f);
        writer.Write(0f);
        writer.Write(0f);
        writer.Write(1024f);
        foreach (var vertex in vertices)
        {
            writer.Write(vertex.x);
            writer.Write(vertex.y);
            writer.Write(vertex.z);
            writer.Write((short)0);
        }
        writer.Write(triangles.ToArray());
        return stream.ToArray();
    }
}
