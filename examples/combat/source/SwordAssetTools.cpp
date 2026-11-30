#include "SwordAssetTools.h"

#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "Animation/BlendSpace.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#if WITH_EDITOR
#include "Editor.h"
#include "PlayInEditorDataTypes.h"
#include "Settings/LevelEditorPlaySettings.h"
#endif

int32 USwordAssetTools::RebuildBlendSpace(UBlendSpace* BlendSpace)
{
	int32 Valid = 0;
#if WITH_EDITOR
	if (BlendSpace)
	{
		BlendSpace->Modify();
		BlendSpace->ValidateSampleData();
		BlendSpace->ResampleData();
		for (const FBlendSample& Sample : BlendSpace->GetBlendSamples())
		{
			Valid += Sample.bIsValid ? 1 : 0;
		}
		BlendSpace->MarkPackageDirty();
	}
#endif
	return Valid;
}

float USwordAssetTools::BuildComboMontage(UAnimMontage* Montage, const TArray<UAnimSequence*>& Clips, const TArray<float>& RecoveryStarts, const TArray<float>& PlayRates)
{
	float Length = 0.f;
#if WITH_EDITOR
	if (!Montage || Clips.Num() == 0 || Clips.Contains(nullptr))
	{
		return 0.f;
	}
	Montage->Modify();
	if (Montage->SlotAnimTracks.Num() == 0)
	{
		Montage->SlotAnimTracks.AddDefaulted();
		Montage->SlotAnimTracks[0].SlotName = TEXT("DefaultSlot");
	}
	Montage->SlotAnimTracks.SetNum(1);
	Montage->SetSkeleton(Clips[0]->GetSkeleton());
	TArray<FAnimSegment>& Segments = Montage->SlotAnimTracks[0].AnimTrack.AnimSegments;
	Segments.Reset();
	Montage->CompositeSections.Reset();
	Montage->Notifies.Reset();
	Montage->AnimNotifyTracks.Reset();

	for (int32 Index = 0; Index < Clips.Num(); ++Index)
	{
		UAnimSequence* Clip = Clips[Index];
		const float Rate = PlayRates.IsValidIndex(Index) && PlayRates[Index] > 0.f ? PlayRates[Index] : 1.f;
		const float ClipLength = Clip->GetPlayLength();

		FAnimSegment Segment;
		Segment.SetAnimReference(Clip, true);
		Segment.StartPos = Length;
		Segment.AnimStartTime = 0.f;
		Segment.AnimEndTime = ClipLength;
		Segment.AnimPlayRate = Rate;
		Segment.LoopingCount = 1;
		Segments.Add(Segment);

		const FName Hit(*FString::Printf(TEXT("Hit%d"), Index + 1));
		Montage->AddAnimCompositeSection(Hit, Length);
		if (Index < Clips.Num() - 1)
		{
			const FName Recovery(*FString::Printf(TEXT("Hit%dRecovery"), Index + 1));
			const float Split = RecoveryStarts.IsValidIndex(Index) ? FMath::Clamp(RecoveryStarts[Index], 0.05f, ClipLength - 0.05f) : ClipLength * 0.6f;
			Montage->AddAnimCompositeSection(Recovery, Length + Split / Rate);
		}
		Length += ClipLength / Rate;
	}
	Montage->SetCompositeLength(Length);

	for (FCompositeSection& Section : Montage->CompositeSections)
	{
		const FString Name = Section.SectionName.ToString();
		const FName Recovery(*(Name + TEXT("Recovery")));
		Section.NextSectionName = !Name.EndsWith(TEXT("Recovery")) && Montage->GetSectionIndex(Recovery) != INDEX_NONE ? Recovery : NAME_None;
	}
	Montage->PostEditChange();
	Montage->MarkPackageDirty();
#endif
	return Length;
}

void USwordAssetTools::StartHostedPlaySession(int32 Players)
{
#if WITH_EDITOR
	ULevelEditorPlaySettings* Settings = GetMutableDefault<ULevelEditorPlaySettings>();
	Settings->SetPlayNumberOfClients(FMath::Clamp(Players, 1, 6));
	Settings->SetPlayNetMode(EPlayNetMode::PIE_ListenServer);
	Settings->SetRunUnderOneProcess(true);

	FRequestPlaySessionParams Params;
	Params.WorldType = EPlaySessionWorldType::PlayInEditor;
	Params.EditorPlaySettings = Settings;
	if (GEditor)
	{
		GEditor->RequestPlaySession(Params);
	}
#endif
}

TArray<UWorld*> USwordAssetTools::GetPlayWorlds()
{
	TArray<UWorld*> Worlds;
	if (GEngine)
	{
		for (const FWorldContext& Context : GEngine->GetWorldContexts())
		{
			if (Context.WorldType == EWorldType::PIE && Context.World())
			{
				Worlds.Add(Context.World());
			}
		}
	}
	return Worlds;
}
