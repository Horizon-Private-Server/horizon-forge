using UnityEngine;
using UnityEngine.SceneManagement;

public class OcclusionBakeSettings : MonoBehaviour
{
    public enum OcclusionBakeResolution
    {
        _32,
        _64,
        _128,
        _256,
        _512,
        _1024,
        _2048,
        _4096
    }

    //public OcclusionBakeResolution Resolution = OcclusionBakeResolution._256;
    public float RenderDistance = 1000f;
    [Range(0f, 179f), Tooltip("Default is 90. Increasing will increase the number of objects included in each octant.")] public float RenderFov = 90f;
    [Range(0, 4)] public int FeatherOctantRadius = 0;
    //[Range(0f, 1f)] public float ClipPercent = 0f;
    //[Min(1)] public int ClipPixelCount = 1;
    public Vector3 OctantOffset = Vector3.zero;

    [Min(0), Tooltip("Maximum uncompressed occlusion.bin size in bytes, including the grid and masks. Excludes the object mapping. Set to 0 to use the packer's default limit.")]
    public int BudgetBytes;

    public LayerMask CullingMask => LayerMask.GetMask("OCCLUSION_BAKE", "TFRAG", "TIE", "SHRUB");

    public static int GetBudgetBytes(Scene scene)
    {
        foreach (var root in scene.GetRootGameObjects())
        {
            var settings = root.GetComponentInChildren<OcclusionBakeSettings>();
            if (settings && settings.gameObject.activeInHierarchy)
                return settings.BudgetBytes;
        }

        return 0;
    }
}
