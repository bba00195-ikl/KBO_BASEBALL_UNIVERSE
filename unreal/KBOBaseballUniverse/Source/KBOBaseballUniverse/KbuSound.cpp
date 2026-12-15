#include "KbuSound.h"

#include "AudioDevice.h"
#include "Components/AudioComponent.h"
#include "KbuReplay.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/AutomationTest.h"
#include "Sound/SoundWaveProcedural.h"

using namespace kbu::match;

namespace
{
USoundWaveProcedural* NewWave(UObject* Outer, float Seconds)
{
	auto* Wave = NewObject<USoundWaveProcedural>(Outer);
	Wave->SetSampleRate(UKbuSound::Rate);
	Wave->NumChannels = 1;
	Wave->Duration = Seconds;
	Wave->SoundGroup = SOUNDGROUP_Default;
	Wave->bLooping = false;
	return Wave;
}

void Queue(USoundWaveProcedural& Wave, const TArray<float>& Samples)
{
	TArray<int16> Pcm;
	Pcm.Reserve(Samples.Num());
	for (const float S : Samples)
	{
		Pcm.Add(static_cast<int16>(FMath::Clamp(S, -1.0f, 1.0f) * 32000.0f));
	}
	Wave.QueueAudio(reinterpret_cast<const uint8*>(Pcm.GetData()), Pcm.Num() * sizeof(int16));
}
} // namespace

// 나무 방망이: 아주 짧은 잡음 + 방망이가 울리는 세 음. 빠른 타구일수록 크고 밝다
TArray<float> UKbuSound::MakeCrack(double ExitSpeedKmh)
{
	const double Hard = FMath::Clamp((ExitSpeedKmh - 60.0) / 110.0, 0.2, 1.0);
	FRandomStream Random(7);
	TArray<float> Out;
	for (int32 I = 0; I < Rate * 3 / 10; ++I)
	{
		const double T = static_cast<double>(I) / Rate;
		double S = Random.FRandRange(-1.0f, 1.0f) * FMath::Exp(-T * 420.0) * 0.8;
		S += FMath::Sin(UE_DOUBLE_TWO_PI * 620.0 * T) * FMath::Exp(-T * 45.0) * 0.35;
		S += FMath::Sin(UE_DOUBLE_TWO_PI * 1480.0 * T) * FMath::Exp(-T * 70.0) * 0.45 * Hard;
		S += FMath::Sin(UE_DOUBLE_TWO_PI * 2950.0 * T) * FMath::Exp(-T * 120.0) * 0.30 * Hard;
		Out.Add(static_cast<float>(S * (0.45 + 0.5 * Hard)));
	}
	return Out;
}

// 가죽 미트: 낮은 울림 + 둔한 잡음
TArray<float> UKbuSound::MakeMitt()
{
	FRandomStream Random(11);
	TArray<float> Out;
	double Low = 0.0;
	for (int32 I = 0; I < Rate / 5; ++I)
	{
		const double T = static_cast<double>(I) / Rate;
		Low += (Random.FRandRange(-1.0f, 1.0f) - Low) * 0.28;
		Out.Add(static_cast<float>(Low * FMath::Exp(-T * 95.0) * 1.3 + FMath::Sin(UE_DOUBLE_TWO_PI * 170.0 * T) * FMath::Exp(-T * 55.0) * 0.35));
	}
	return Out;
}

void UKbuSound::PlayOnce(const TArray<float>& Samples, float Volume)
{
	if (Volume <= 0.0f || !GetWorld() || !GetWorld()->GetAudioDeviceRaw())
	{
		return;
	}
	auto* Wave = NewWave(this, static_cast<float>(Samples.Num()) / Rate);
	Queue(*Wave, Samples);
	UGameplayStatics::PlaySound2D(this, Wave, Volume);
}

void UKbuSound::Mitt(float Volume)
{
	PlayOnce(MakeMitt(), Volume * 0.6f);
}

void UKbuSound::Follow(const FKbuReplay* Stage, float Volume, float DeltaSeconds)
{
	if (Stage != Last) // 경기와 다시보기를 오갈 때 지난 일에는 소리를 내지 않는다
	{
		Last = Stage;
		Sounded = Stage ? Stage->PitchSeq() : 0;
		Heard = Stage ? Stage->ShownEvents().size() : 0;
		Cheer = 0.0f;
	}
	if (Stage)
	{
		const auto Call = Stage->Call();
		if (Stage->PitchSeq() != Sounded && Call && Stage->PlateClock() >= 0.0)
		{
			const bool bHit = *Call == PitchCall::InPlay || *Call == PitchCall::Foul || *Call == PitchCall::FoulTip || *Call == PitchCall::FoulBunt;
			if (!bHit || *Call == PitchCall::FoulBunt || Stage->SwingClock() >= 0.17)
			{
				Sounded = Stage->PitchSeq();
				if (Stage->PlateClock() < 0.8) // 건너뛴 공은 조용히 넘긴다
				{
					PlayOnce(bHit ? MakeCrack(*Call == PitchCall::InPlay ? 150.0 : *Call == PitchCall::Foul ? 110.0 : 60.0) : MakeMitt(), Volume * (bHit ? 0.9f : 0.7f));
					Cheer = FMath::Max(Cheer, *Call == PitchCall::InPlay ? 0.45f : *Call == PitchCall::SwingingStrike ? 0.25f : 0.0f);
				}
			}
		}
		const auto& Log = Stage->ShownEvents();
		Heard = FMath::Min(Heard, Log.size());
		for (; Heard < Log.size(); ++Heard)
		{
			const GameEvent& E = Log[Heard];
			const bool bHome = E.snap.half == Half::Bottom; // 홈 관중이 더 많다
			if (E.type == EventType::Run)
			{
				Cheer = FMath::Max(Cheer, bHome ? 1.0f : 0.5f);
			}
			else if (E.type == EventType::Out)
			{
				Cheer = FMath::Max(Cheer, bHome ? 0.25f : 0.45f);
			}
		}
	}
	FeedCrowd(Stage ? Volume : 0.0f, DeltaSeconds);
}

void UKbuSound::FeedCrowd(float Volume, float DeltaSeconds)
{
	Cheer = FMath::Max(0.0f, Cheer - DeltaSeconds * 0.22f);
	if (!GetWorld() || !GetWorld()->GetAudioDeviceRaw())
	{
		return;
	}
	if (!Crowd)
	{
		Crowd = NewWave(this, INDEFINITELY_LOOPING_DURATION);
		CrowdPlayer = NewObject<UAudioComponent>(GetOwner());
		CrowdPlayer->bAutoActivate = false;
		CrowdPlayer->bAllowSpatialization = false;
		CrowdPlayer->SetSound(Crowd);
		CrowdPlayer->RegisterComponent();
		CrowdPlayer->Play();
	}
	const float Target = Volume * (0.10f + 0.55f * Cheer);
	if (Crowd->GetAvailableAudioByteCount() > Rate * static_cast<int32>(sizeof(int16)) / 4)
	{
		return; // 0.25초 넘게 남았다
	}
	// 웅성거림: 사람 목소리 높이(250~1200Hz)만 남긴 잡음을 천천히 흔든다. 함성이 클수록 밝다
	TArray<float> Out;
	const int32 Count = Rate / 5;
	for (int32 I = 0; I < Count; ++I)
	{
		Loud += (Target - Loud) * 0.0004f;
		Phase += 1.0 / Rate;
		const float White = Noise.FRandRange(-1.0f, 1.0f);
		Band[0] += (White - Band[0]) * FMath::Lerp(0.13f, 0.24f, Cheer);
		Band[1] += (Band[0] - Band[1]) * 0.20f;
		Band[2] += (Band[1] - Band[2]) * 0.048f; // 낮은 쪽을 뺀다
		const float Sway = 1.0f + 0.18f * FMath::Sin(static_cast<float>(Phase * 2.1)) + 0.12f * FMath::Sin(static_cast<float>(Phase * 5.3));
		Out.Add((Band[1] - Band[2]) * 2.6f * Loud * Sway);
	}
	Queue(*Crowd, Out);
}

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKbuSoundTest, "KBU.Sound.Waves", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FKbuSoundTest::RunTest(const FString&)
{
	auto Check = [this](const TCHAR* Name, const TArray<float>& Wave)
	{
		float Peak = 0.0f;
		for (const float S : Wave)
		{
			Peak = FMath::Max(Peak, FMath::Abs(S));
		}
		AddInfo(FString::Printf(TEXT("[KBU] %s: %.2f초, 최대 %.2f, 끝 %.4f"), Name, static_cast<double>(Wave.Num()) / UKbuSound::Rate, Peak, FMath::Abs(Wave.Last())));
		TestTrue(TEXT("들리고 찢어지지 않는다"), Peak > 0.2f && Peak < 1.3f);
		TestTrue(TEXT("끝에서 튀지 않는다"), FMath::Abs(Wave.Last()) < 0.01f);
	};
	Check(TEXT("강한 타구"), UKbuSound::MakeCrack(170.0));
	Check(TEXT("약한 타구"), UKbuSound::MakeCrack(60.0));
	Check(TEXT("미트"), UKbuSound::MakeMitt());
	return true;
}
#endif
