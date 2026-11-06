using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Text;
using Newtonsoft.Json;
using Newtonsoft.Json.Linq;

// Merge GLBs without a Unity import/export round trip, preserving skins and joint ordering.
public static class DzoGlbMobyEmbedder
{
    const uint Magic = 0x46546c67;
    const uint JsonChunk = 0x4e4f534a;
    const uint BinChunk = 0x004e4942;
    static readonly string[] Tables =
    {
        "accessors", "bufferViews", "cameras", "images", "materials", "meshes",
        "nodes", "samplers", "skins", "textures"
    };

    // Extensions with index references need explicit remapping. Reject unknown ones rather
    // than silently creating broken references into the map's tables.
    static readonly HashSet<string> SupportedExtensions = new HashSet<string>
    {
        "KHR_draco_mesh_compression", "KHR_mesh_quantization", "EXT_mesh_gpu_instancing",
        "KHR_lights_punctual", "KHR_texture_basisu", "EXT_texture_webp", "MSFT_texture_dds",
        "KHR_texture_transform", "KHR_materials_unlit", "KHR_materials_pbrSpecularGlossiness",
        "KHR_materials_clearcoat", "KHR_materials_emissive_strength", "KHR_materials_ior",
        "KHR_materials_iridescence", "KHR_materials_sheen", "KHR_materials_specular",
        "KHR_materials_transmission", "KHR_materials_volume", "KHR_materials_anisotropy",
        "KHR_materials_dispersion", "KHR_materials_diffuse_transmission"
    };

    public static void Embed(Stream mapGlb, IReadOnlyDictionary<int, string> models)
    {
        if (models.Count == 0) return;

        mapGlb.Position = 0;
        var map = Read(mapGlb);
        var nodes = GetArray(map.Root, "nodes");
        var scenes = map.Root["scenes"] as JArray;
        if (scenes == null || scenes.Count == 0)
            throw new InvalidDataException("The DZO map GLB has no scene.");
        var sceneIndex = (int?)map.Root["scene"] ?? 0;
        var sceneNodes = GetArray((JObject)scenes[sceneIndex], "nodes");
        var mobys = sceneNodes.Select(x => (JObject)nodes[(int)x]).SingleOrDefault(x => (string)x["name"] == "mobys");
        if (mobys == null)
        {
            sceneNodes.Add(nodes.Count);
            mobys = new JObject { ["name"] = "mobys", ["children"] = new JArray() };
            nodes.Add(mobys);
        }

        using (var binary = new MemoryStream())
        {
            binary.Write(map.Binary, 0, map.Binary.Length);
            foreach (var model in models.OrderBy(x => x.Key))
            {
                if (model.Key < 0 || model.Key > ushort.MaxValue)
                    throw new InvalidDataException($"Invalid embedded moby class {model.Key}.");
                try
                {
                    using (var input = File.OpenRead(model.Value))
                        Append(map.Root, binary, Read(input), model.Key, GetArray(mobys, "children"));
                }
                catch (Exception ex) when (ex is InvalidDataException || ex is IOException || ex is JsonException || ex is ArgumentException)
                {
                    throw new InvalidDataException($"Unable to embed moby {model.Key:x} from '{model.Value}': {ex.Message}", ex);
                }
            }

            if (binary.Length > 0)
                map.Root["buffers"] = new JArray(new JObject { ["byteLength"] = binary.Length });
            else
                map.Root.Remove("buffers");

            mapGlb.Position = 0;
            mapGlb.SetLength(0);
            Write(mapGlb, map.Root, binary);
        }
    }

    static void Append(JObject destination, MemoryStream binary, Document source, int oclass, JArray mobys)
    {
        // DZO drives the original joint nodes from emulated state, not GLB animation clips.
        source.Root.Remove("animations");
        ValidateExtensions(source.Root);
        var offsets = Tables.ToDictionary(x => x, x => (destination[x] as JArray)?.Count ?? 0);
        var lightOffset = (destination["extensions"]?["KHR_lights_punctual"]?["lights"] as JArray)?.Count ?? 0;
        Pad(binary, 0);
        var byteOffset = checked((int)binary.Length);
        binary.Write(source.Binary, 0, source.Binary.Length);

        foreach (var view in Items(source.Root, "bufferViews"))
        {
            if ((int)view["buffer"] != 0)
                throw new InvalidDataException("Only the GLB's embedded buffer can be referenced.");
            view["byteOffset"] = checked(((int?)view["byteOffset"] ?? 0) + byteOffset);
        }
        foreach (var accessor in Items(source.Root, "accessors"))
        {
            Offset(accessor, "bufferView", offsets["bufferViews"]);
            Offset(accessor["sparse"]?["indices"], "bufferView", offsets["bufferViews"]);
            Offset(accessor["sparse"]?["values"], "bufferView", offsets["bufferViews"]);
        }
        foreach (var image in Items(source.Root, "images"))
            Offset(image, "bufferView", offsets["bufferViews"]);
        foreach (var texture in Items(source.Root, "textures"))
        {
            Offset(texture, "sampler", offsets["samplers"]);
            Offset(texture, "source", offsets["images"]);
            foreach (var extension in new[] { "KHR_texture_basisu", "EXT_texture_webp", "MSFT_texture_dds" })
                Offset(texture["extensions"]?[extension], "source", offsets["images"]);
        }
        foreach (var material in Items(source.Root, "materials"))
            OffsetMaterialTextures(material, offsets["textures"]);
        foreach (var mesh in Items(source.Root, "meshes"))
        {
            foreach (var primitive in Items(mesh, "primitives"))
            {
                Offset(primitive, "indices", offsets["accessors"]);
                Offset(primitive, "material", offsets["materials"]);
                OffsetValues(primitive["attributes"], offsets["accessors"]);
                foreach (var target in Items(primitive, "targets"))
                    OffsetValues(target, offsets["accessors"]);
                Offset(primitive["extensions"]?["KHR_draco_mesh_compression"], "bufferView", offsets["bufferViews"]);
            }
        }
        foreach (var node in Items(source.Root, "nodes"))
        {
            Offset(node, "mesh", offsets["meshes"]);
            Offset(node, "skin", offsets["skins"]);
            Offset(node, "camera", offsets["cameras"]);
            OffsetValues(node["children"], offsets["nodes"]);
            Offset(node["extensions"]?["KHR_lights_punctual"], "light", lightOffset);
            OffsetValues(node["extensions"]?["EXT_mesh_gpu_instancing"]?["attributes"], offsets["accessors"]);
        }
        foreach (var skin in Items(source.Root, "skins"))
        {
            Offset(skin, "inverseBindMatrices", offsets["accessors"]);
            Offset(skin, "skeleton", offsets["nodes"]);
            OffsetValues(skin["joints"], offsets["nodes"]);
        }

        var scenes = source.Root["scenes"] as JArray;
        var sceneIndex = (int?)source.Root["scene"] ?? 0;
        if (scenes == null || sceneIndex < 0 || sceneIndex >= scenes.Count ||
            !(scenes[sceneIndex]["nodes"] is JArray roots) || roots.Count == 0)
            throw new InvalidDataException("The model must have a scene with root nodes.");
        OffsetValues(roots, offsets["nodes"]);

        foreach (var table in Tables)
            foreach (var item in Items(source.Root, table).ToArray())
                GetArray(destination, table).Add(item);

        var modelIndex = GetArray(destination, "nodes").Count;
        var modelName = oclass.ToString("x", CultureInfo.InvariantCulture);
        GetArray(destination, "nodes").Add(new JObject
        {
            ["name"] = modelName,
            ["children"] = roots.DeepClone()
        });
        var existing = mobys.FirstOrDefault(x => string.Equals((string)destination["nodes"][(int)x]["name"], modelName, StringComparison.OrdinalIgnoreCase));
        if (existing != null) mobys[mobys.IndexOf(existing)] = modelIndex;
        else mobys.Add(modelIndex);

        var lights = source.Root["extensions"]?["KHR_lights_punctual"]?["lights"] as JArray;
        if (lights != null)
        {
            var extensions = destination["extensions"] as JObject;
            if (extensions == null) destination["extensions"] = extensions = new JObject();
            var punctual = extensions["KHR_lights_punctual"] as JObject;
            if (punctual == null) extensions["KHR_lights_punctual"] = punctual = new JObject();
            foreach (var light in lights.ToArray()) GetArray(punctual, "lights").Add(light);
        }
        foreach (var declaration in new[] { "extensionsUsed", "extensionsRequired" })
            foreach (var extension in Items(source.Root, declaration))
                if (!Items(destination, declaration).Any(x => (string)x == (string)extension))
                    GetArray(destination, declaration).Add(extension.DeepClone());
    }

    static void Offset(JToken obj, string property, int offset)
    {
        if (obj?[property] != null)
            obj[property] = checked((int)obj[property] + offset);
    }

    static void OffsetValues(JToken values, int offset)
    {
        if (values is JObject obj)
        {
            foreach (var property in obj.Properties().ToArray())
                property.Value = checked((int)property.Value + offset);
        }
        else if (values is JArray array)
        {
            for (int i = 0; i < array.Count; ++i)
                array[i] = checked((int)array[i] + offset);
        }
    }

    static void OffsetMaterialTextures(JToken token, int offset)
    {
        if (!(token is JObject obj)) return;
        foreach (var property in obj.Properties())
        {
            if (property.Name == "extras") continue;
            if (property.Name.EndsWith("Texture", StringComparison.Ordinal))
                Offset(property.Value, "index", offset);
            else
                OffsetMaterialTextures(property.Value, offset);
        }
    }

    static void ValidateExtensions(JToken token)
    {
        if (token is JObject obj)
        {
            foreach (var property in obj.Properties())
            {
                if (property.Name == "extras") continue;
                if (property.Name == "extensions")
                    foreach (var extension in ((JObject)property.Value).Properties())
                        if (!SupportedExtensions.Contains(extension.Name))
                            throw new InvalidDataException($"Unsupported embedded model extension '{extension.Name}'.");
                ValidateExtensions(property.Value);
            }
        }
        else if (token is JArray array)
            foreach (var item in array) ValidateExtensions(item);
    }

    static IEnumerable<JToken> Items(JToken obj, string property)
    {
        return (obj[property] as JArray)?.Children() ?? Enumerable.Empty<JToken>();
    }

    static JArray GetArray(JObject obj, string property)
    {
        if (!(obj[property] is JArray array))
            obj[property] = array = new JArray();
        return array;
    }

    sealed class Document
    {
        public JObject Root;
        public byte[] Binary;
    }

    static Document Read(Stream stream)
    {
        using (var reader = new BinaryReader(stream, Encoding.UTF8, true))
        {
            if (stream.Length < 20 || reader.ReadUInt32() != Magic || reader.ReadUInt32() != 2 ||
                reader.ReadUInt32() != stream.Length)
                throw new InvalidDataException("Expected a valid glTF 2.0 GLB file.");

            JObject root = null;
            byte[] binary = null;
            while (stream.Position < stream.Length)
            {
                if (stream.Length - stream.Position < 8)
                    throw new InvalidDataException("Truncated GLB chunk header.");
                var length = reader.ReadUInt32();
                var type = reader.ReadUInt32();
                if (length % 4 != 0 || length > int.MaxValue || length > stream.Length - stream.Position)
                    throw new InvalidDataException("Invalid GLB chunk length.");
                if (root == null && type != JsonChunk)
                    throw new InvalidDataException("The first GLB chunk must contain JSON.");
                var bytes = reader.ReadBytes((int)length);
                if (type == JsonChunk)
                {
                    if (root != null) throw new InvalidDataException("Duplicate GLB JSON chunk.");
                    root = JObject.Parse(Encoding.UTF8.GetString(bytes));
                }
                else if (type == BinChunk)
                {
                    if (binary != null) throw new InvalidDataException("Duplicate GLB binary chunk.");
                    binary = bytes;
                }
            }

            if (root == null || (string)root["asset"]?["version"] != "2.0")
                throw new InvalidDataException("Expected glTF asset version 2.0.");
            var buffers = root["buffers"] as JArray;
            var byteLength = 0;
            if (buffers != null && buffers.Count > 0)
            {
                if (buffers.Count != 1 || buffers[0]["uri"] != null)
                    throw new InvalidDataException("Models must use a single embedded GLB buffer.");
                byteLength = (int)buffers[0]["byteLength"];
            }
            if (byteLength < 0 || byteLength > (binary?.Length ?? 0) || (binary?.Length ?? 0) - byteLength > 3)
                throw new InvalidDataException("GLB binary length does not match its buffer.");
            foreach (var image in Items(root, "images"))
                if (image["uri"] != null && !((string)image["uri"]).StartsWith("data:", StringComparison.OrdinalIgnoreCase))
                    throw new InvalidDataException("Models must embed their textures in the GLB.");

            // Exclude chunk padding from buffer data before appending another GLB.
            var data = new byte[byteLength];
            if (byteLength > 0) Buffer.BlockCopy(binary, 0, data, 0, byteLength);
            return new Document { Root = root, Binary = data };
        }
    }

    static void Write(Stream stream, JObject root, MemoryStream binary)
    {
        var json = Encoding.UTF8.GetBytes(root.ToString(Formatting.None));
        var jsonLength = checked((json.Length + 3) & ~3);
        var binaryLength = checked(((int)binary.Length + 3) & ~3);
        using (var writer = new BinaryWriter(stream, Encoding.UTF8, true))
        {
            writer.Write(Magic);
            writer.Write(2u);
            writer.Write(checked((uint)(20 + jsonLength + (binaryLength > 0 ? 8 + binaryLength : 0))));
            writer.Write((uint)jsonLength);
            writer.Write(JsonChunk);
            writer.Write(json);
            Pad(stream, 0x20);
            if (binaryLength > 0)
            {
                writer.Write((uint)binaryLength);
                writer.Write(BinChunk);
                binary.WriteTo(stream);
                Pad(stream, 0);
            }
        }
    }

    static void Pad(Stream stream, byte value)
    {
        while (stream.Position % 4 != 0) stream.WriteByte(value);
    }
}
