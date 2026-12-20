using System.IO;
using UnrealBuildTool;

// kbu_core(저장소 core/, CMake release 빌드)를 정적 링크한다 (docs/20 §3.2 A).
// 코어를 고치면 unreal/build.ps1 이 CMake 빌드를 먼저 돌린다.
public class KBUCore : ModuleRules
{
	public KBUCore(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		// 코어 헤더의 인라인 함수가 코어와 같은 부동소수점 규칙으로 컴파일되게 한다 (결정론, docs/13)
		FPSemantics = FPSemanticsMode.Precise;

		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine" });

		string Repo = Path.GetFullPath(Path.Combine(ModuleDirectory, "../../../../../.."));
		string Out = Path.Combine(Repo, "out/build/release");
		PublicSystemIncludePaths.Add(Path.Combine(Repo, "core/include"));
		foreach (string Lib in new string[] { "kbu_core.lib", "kbu_sqlite3.lib", "kbu_zstd.lib", "_deps/yyjson-build/yyjson.lib" })
		{
			string Full = Path.Combine(Out, Lib);
			if (!File.Exists(Full))
			{
				throw new BuildException("코어 라이브러리가 없습니다: " + Full + " (먼저 cmake --build --preset release)");
			}
			PublicAdditionalLibraries.Add(Full);
			ExternalDependencies.Add(Full);
		}

		// 실제 KBO 데이터 팩을 실행 파일 옆에 복사해 패키지에도 넣는다 (코어는 일반 파일로 읽으므로 NonUFS)
		string Pack = Path.Combine(Repo, "data/packs/kbo_2026");
		foreach (string Src in Directory.GetFiles(Pack, "*", SearchOption.AllDirectories))
		{
			RuntimeDependencies.Add("$(TargetOutputDir)/KbuData/kbo_2026/" + Path.GetRelativePath(Pack, Src).Replace('\\', '/'),
				Src, StagedFileType.NonUFS);
		}
		// 메뉴 배경 그림
		foreach (string Src in Directory.GetFiles(Path.Combine(Repo, "data/ui"), "*.jpg"))
		{
			RuntimeDependencies.Add("$(TargetOutputDir)/KbuData/ui/" + Path.GetFileName(Src), Src, StagedFileType.NonUFS);
		}
		// 다이아몬드 클럽 화면 그림 (OVR 판, 실루엣, 팩)
		foreach (string Src in Directory.GetFiles(Path.Combine(Repo, "data/ui/club")))
		{
			RuntimeDependencies.Add("$(TargetOutputDir)/KbuData/ui/club/" + Path.GetFileName(Src), Src, StagedFileType.NonUFS);
		}
		// 구단 로고 (저장소에는 없다. tools/datapack/fetch_logos.py 로 받은 것이 있으면 넣는다)
		string Logos = Path.Combine(Repo, "data/logos");
		if (Directory.Exists(Logos))
		{
			foreach (string Src in Directory.GetFiles(Logos, "*.png"))
			{
				RuntimeDependencies.Add("$(TargetOutputDir)/KbuData/logos/" + Path.GetFileName(Src), Src, StagedFileType.NonUFS);
			}
		}
		// 구단 운영을 시작하기 전의 실제 통산 기록 (팩 밖: 팩 내용이 바뀌면 예전 저장을 못 연다)
		foreach (string Name in new string[] { "kbo_history.json", "kbo_years.json" })
		{
			RuntimeDependencies.Add("$(TargetOutputDir)/KbuData/records/" + Name, Path.Combine(Repo, "data/records", Name), StagedFileType.NonUFS);
		}
	}
}