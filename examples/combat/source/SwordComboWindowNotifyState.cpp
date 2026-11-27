#include "SwordComboWindowNotifyState.h"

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
	USwordComboLibrary::ReplayBufferedClick(MeshComp, BufferTime, BufferedClickEvent);
}

FString USwordComboWindowNotifyState::GetNotifyName_Implementation() const
{
	return TEXT("Sword Combo Window");
}
