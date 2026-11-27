#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "SwordCancelWindowNotifyState.generated.h"

/**
 * The stretch of an attack or ability that may be cut short: while it is open another ability
 * or a new attack can start, and pushing a move key walks out of the animation. Put one over the
 * recovery of every attack and ability, and drag its ends to tune how committed the move is.
 *
 * Before it opens the move is committed: abilities wait (they are remembered for a short time,
 * see USwordAbilityComponent::BufferTime), movement and jumping are held, and an attack click is
 * remembered for BufferTime and replayed when the window opens.
 */
UCLASS(meta = (DisplayName = "Sword Cancel Window"))
class MYGAME_API USwordCancelWindowNotifyState : public UAnimNotifyState
{
	GENERATED_BODY()

public:
	USwordCancelWindowNotifyState();

	/** How long before the window opens an attack click still counts, in seconds. */
	UPROPERTY(EditAnywhere, Category = "Sword", meta = (ClampMin = "0", ClampMax = "1"))
	float BufferTime = 0.25f;

	/** Event (no inputs) on the character that does what an attack click does. */
	UPROPERTY(EditAnywhere, Category = "Sword")
	FName BufferedClickEvent = TEXT("SwordComboBufferedClick");

	virtual void NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float TotalDuration, const FAnimNotifyEventReference& EventReference) override;
	virtual FString GetNotifyName_Implementation() const override;
};
