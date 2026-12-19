using UnrealBuildTool;
public class Godgame : ModuleRules
{
    public Godgame(ReadOnlyTargetRules target) : base(target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        // Unity blobs collide on file-scope names (Windows RGB, Water, Rules); compile files separately.
        bUseUnity = false;
        PrivateDependencyModuleNames.AddRange(new[]{"SlateCore","RenderCore"});
        PrivateDependencyModuleNames.AddRange(new[]{"GeometryCore","DynamicMesh","MeshDescription","StaticMeshDescription"});
        if (Target.Platform == UnrealTargetPlatform.Win64 && Target.bBuildEditor)
            PublicSystemLibraries.AddRange(new[]{"d3d11.lib","d3dcompiler.lib"});
        PublicDependencyModuleNames.AddRange(new[]{"Core","CoreUObject","Engine","InputCore","ProceduralMeshComponent","ImageWrapper","RHI","Json"});
    }
}
