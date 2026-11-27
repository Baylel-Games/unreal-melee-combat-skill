#include "SwordComboWindowNotifyState.h"

#include "Animation/AnimInstance.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Actor.h"
#include "SwordComboLibrary.h"

USwordComboWindowNotifyState::USwordComboWindowNotifyState()
{
#if WITH_EDITORONLY_DATA
	NotifyColor = FColor(255, 200, 60);
#endif
}

void USwordComboWindowNotifyState::NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float TotalDuration, const FAnimNotifyEventReference& EventReference)
{
	Super::NotifyBegin(MeshComp, Animation, TotalDuration, EventReference);

	AActor* Owner = MeshComp ? MeshComp->GetOwner() : nullptr;
	const UAnimInstance* AnimInstance = MeshComp ? MeshComp->GetAnimInstance() : nullptr;
	if (!Owner || !AnimInstance || !USwordComboLibrary::TakeBufferedClick(AnimInstance, BufferTime))
	{
		return;
	}
	UFunction* Event = Owner->FindFunction(BufferedClickEvent);
	if (Event && Event->NumParms == 0)
	{
		USwordComboLibrary::FScopedBufferedClick Scope(AnimInstance);
		Owner->ProcessEvent(Event, nullptr);
	}
}

FString USwordComboWindowNotifyState::GetNotifyName_Implementation() const
{
	return TEXT("Sword Combo Window");
}
