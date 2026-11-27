#include "SwordFaceAimNotifyState.h"

#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Controller.h"
#include "GameFramework/Pawn.h"

USwordFaceAimNotifyState::USwordFaceAimNotifyState()
{
#if WITH_EDITORONLY_DATA
	NotifyColor = FColor(90, 170, 255);
#endif
}

void USwordFaceAimNotifyState::NotifyTick(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float FrameDeltaTime, const FAnimNotifyEventReference& EventReference)
{
	Super::NotifyTick(MeshComp, Animation, FrameDeltaTime, EventReference);

	APawn* Pawn = MeshComp ? Cast<APawn>(MeshComp->GetOwner()) : nullptr;
	const AController* Controller = Pawn ? Pawn->GetController() : nullptr;
	if (!Controller || !Pawn->IsLocallyControlled())
	{
		return;   // also the case in the animation editor preview, which has no controller
	}

	const float TargetYaw = Controller->GetControlRotation().Yaw + YawOffset;
	const float Remaining = FMath::FindDeltaAngleDegrees(Pawn->GetActorRotation().Yaw, TargetYaw);
	const float MaxStep = TurnRate * FrameDeltaTime;
	const float Step = FMath::Clamp(Remaining, -MaxStep, MaxStep);
	if (!FMath::IsNearlyZero(Step, 0.01f))
	{
		Pawn->AddActorWorldRotation(FRotator(0.f, Step, 0.f));
	}
}

FString USwordFaceAimNotifyState::GetNotifyName_Implementation() const
{
	return TEXT("Sword Face Aim");
}
