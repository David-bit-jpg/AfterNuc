using System.IO;
using UnrealBuildTool;

public class UE5Game : ModuleRules
{
	public UE5Game(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		bUseUnity = false;   // older files reuse helper names in anonymous namespaces; unity batching would collide them
		PublicIncludePaths.Add(ModuleDirectory);
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "InputCore", "EnhancedInput", "Slate", "SlateCore", "UMG", "Json", "JsonUtilities", "ProceduralMeshComponent" });

		// FastNoise2 (D:\GameDev\repos\FastNoise2, built as a static library) drives the world generator's noise.
		// Its headers use dynamic_cast, so this module needs RTTI.
		string FN2 = Path.Combine(ModuleDirectory, "..", "ThirdParty", "FastNoise2");
		if (Target.Platform == UnrealTargetPlatform.Win64 && File.Exists(Path.Combine(FN2, "lib", "Win64", "FastNoise.lib")))
		{
			bUseRTTI = true;
			PublicIncludePaths.Add(Path.Combine(FN2, "include"));
			PublicAdditionalLibraries.Add(Path.Combine(FN2, "lib", "Win64", "FastNoise.lib"));
			PublicDefinitions.Add("FASTNOISE_STATIC_LIB=1");
			PublicDefinitions.Add("FASTSIMD_STATIC_LIB=1");
			PublicDefinitions.Add("WITH_FASTNOISE2=1");
		}
		else
		{
			PublicDefinitions.Add("WITH_FASTNOISE2=0");
		}
	}
}
