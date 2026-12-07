using System.Collections;
using System.Collections.Generic;
using System.Linq;
using UnityEditor;
using UnityEngine;

[ExecuteInEditMode]
public class OcclusionGraph : MonoBehaviour
{
    static readonly Vector3[] corners = new Vector3[]
    {
        new Vector3(1f, 1f, 1f) * 2,
        new Vector3(1f, 1f, -1f) * 2,
        new Vector3(1f, -1f, 1f) * 2,
        new Vector3(1f, -1f, -1f) * 2,
        new Vector3(-1f, 1f, 1f) * 2,
        new Vector3(-1f, 1f, -1f) * 2,
        new Vector3(-1f, -1f, 1f) * 2,
        new Vector3(-1f, -1f, -1f) * 2,
    };

    [HelpBox("Place nodes in areas that a player can enter.\n\nEach octant in an Occlusion Volume will check if they can see a node. If they can't, the octant is ignored.\n\nThis is particularly useful for removing octants from dead space inside or inbetween big structures.", MessageType.Info, false)]
    [ReadOnly]
    [SerializeField]
    private bool _helpText;

    [SerializeField, HideInInspector]
    private List<OcclusionNode> _nodes = new List<OcclusionNode>();

    private void OnEnable()
    {
        _nodes = GetComponentsInChildren<OcclusionNode>(true).ToList();
    }

    public void RefreshCache()
    {

    }

    public void ValidateCache()
    {

    }

    public void RegisterNode(OcclusionNode node)
    {
        if (node.transform.root != this.transform)
            node.transform.SetParent(this.transform, true);

        if (_nodes == null) _nodes = new List<OcclusionNode>();
        if (!_nodes.Contains(node))
            _nodes.Add(node);
    }

    public void UnregisterNode(OcclusionNode node)
    {
        // remove from network
        _nodes.Remove(node);
    }

    private void OnValidate()
    {
        if (UnityHelper.IsObjectPrefabFile(this.gameObject)) return;

        ValidateCache();
    }

    private void OnDrawGizmosSelected()
    {

    }

    private void OnDrawGizmos()
    {
        if (Selection.activeGameObject && (Selection.activeGameObject.GetComponent<OcclusionVolume>() || Selection.activeGameObject.GetComponent<OcclusionNode>() || Selection.activeGameObject.GetComponent<OcclusionGraph>()))
        {
            DrawGizmos();
        }
    }

    void DrawGizmos()
    {
        if (_nodes != null)
        {
            foreach (var node in _nodes)
            {
                Gizmos.DrawWireSphere(node.transform.position, 1f);

                //foreach (var b in node.ConnectedNodes)
                //    Gizmos.DrawLine(node.transform.position, b.transform.position);
            }
        }
    }


    public bool HasNode(Vector3 octant)
    {
        foreach (var node in _nodes)
        {
            foreach (var corner in corners)
            {
                var pos = octant + corner;
                var delta = node.transform.position - pos;
                if (!RaycastSolid(pos, delta.normalized, delta.magnitude) && !RaycastSolid(node.transform.position, -delta.normalized, delta.magnitude))
                {
                    return true;
                }
            }
        }

        return false;
    }


    public bool CanSeeAnyNode(Vector3 point)
    {
        foreach (var node in _nodes)
        {
            var delta = node.transform.position - point;
            if (!RaycastSolid(point, delta.normalized, delta.magnitude) && !RaycastSolid(node.transform.position, -delta.normalized, delta.magnitude))
            {
                return true;
            }
        }

        return false;
    }

    private static bool RaycastSolid(Vector3 origin, Vector3 direction, float distance)
    {
        var layerMask = LayerMask.GetMask("COLLISION");
        while (distance > 0 && Physics.Raycast(origin, direction, out var hit, distance, layerMask, QueryTriggerInteraction.Ignore))
        {
            if (IsSolid(hit))
                return true;

            // Continue past non-solid faces, including other faces of the same MeshCollider.
            var advance = hit.distance + 0.001f;
            origin = hit.point + direction * 0.001f;
            distance -= advance;
        }

        return false;
    }

    private static bool IsSolid(RaycastHit hit)
    {
        var collider = hit.collider as MeshCollider;
        var renderer = hit.transform.GetComponent<MeshRenderer>();
        if (!renderer) renderer = hit.transform.GetComponentInChildren<MeshRenderer>();
        if (!collider || !collider.sharedMesh || !renderer || hit.triangleIndex < 0)
            return true;

        var mesh = collider.sharedMesh;
        var materials = renderer.sharedMaterials;
        var triangleOffset = 0;
        for (int i = 0; i < mesh.subMeshCount; ++i)
        {
            var triangleCount = mesh.GetSubMesh(i).indexCount / 3;
            if (hit.triangleIndex >= triangleOffset && hit.triangleIndex < triangleOffset + triangleCount)
            {
                var material = i < materials.Length ? materials[i] : null;
                if (!material || material.shader.name != "Horizon Forge/Collider")
                    return true;

                var id = material.GetInteger("_ColId");
                if (id == 0x100) return false; // Player-only collision is not a solid occluder.
                switch (id & 0x1f)
                {
                    case 0x02: // Magnet walls
                    case 0x06:
                    case 0x07: // Walkable and nonwalkable solid surfaces
                    case 0x08:
                    case 0x09:
                    case 0x0a:
                    case 0x0c:
                    case 0x0f:
                        return true;
                    default: // Water, hazards and other non-solid surfaces
                        return false;
                }
            }

            triangleOffset += triangleCount;
        }

        return true;
    }
}
