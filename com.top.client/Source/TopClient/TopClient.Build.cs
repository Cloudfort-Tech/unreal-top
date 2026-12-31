// Copyright CloudFort Tech. Top plugin for Unreal Engine (target UE 5.3+).
//
// The module talks to Top over the engine's own HTTP and JSON stacks, so there is nothing to link
// against: no prebuilt native library, no third-party dependency, and the same sources build for
// every platform the engine ships HTTP for.

using UnrealBuildTool;

public class TopClient : ModuleRules
{
	public TopClient(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine"
		});

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"HTTP", // FHttpModule: the requests every endpoint is
			"Json"  // FJsonSerializer: the bodies they carry
		});
	}
}
