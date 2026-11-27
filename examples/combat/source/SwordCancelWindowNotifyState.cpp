#include "SwordCancelWindowNotifyState.h"

#include "SwordComboLibrary.h"

USwordCancelWindowNotifyState::USwordCancelWindowNotifyState()
{
#if WITH_EDITORONLY_DATA
	NotifyColor = FColor(120, 220, 120);
#endif
}

void USwordCancelWindowNotifyState::NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float TotalDuration, const FAnimNotifyEventReference& EventReference)
{
	Super::NotifyBegin(MeshComp, Animation, TotalDuration, EventReference);
	USwordComboLibrary::ReplayBufferedClick(MeshComp, BufferTime, BufferedClickEvent);
}

FString USwordCancelWindowNotifyState::GetNotifyName_Implementation() const
{
	return TEXT("Sword Cancel Window");
}
