#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "SwordComboWindowNotifyState.generated.h"

/**
 * The stretch of an attack in which a click chains into the next attack. Put one on each attack
 * of the combo montage that has another attack after it, and drag its ends to tune the feel.
 *
 * While the window is open, a click is acted on straight away (USwordComboLibrary::SwordComboAcceptsClick
 * says yes). A click that came up to BufferTime before the window opened is remembered and acted
 * on the moment it opens, by calling BufferedClickEvent on the character.
 *
 * Holding a move key does not walk out of the attack until this window has closed.
 */
UCLASS(meta = (DisplayName = "Sword Combo Window"))
class MYGAME_API USwordComboWindowNotifyState : public UAnimNotifyState
{
	GENERATED_BODY()

public:
	USwordComboWindowNotifyState();

	/** How long before the window opens a click still counts, in seconds. 0 turns the buffer off. */
	UPROPERTY(EditAnywhere, Category = "Sword", meta = (ClampMin = "0", ClampMax = "1"))
	float BufferTime = 0.25f;

	/** Event (no inputs) on the character that does what an attack click does. */
	UPROPERTY(EditAnywhere, Category = "Sword")
	FName BufferedClickEvent = TEXT("SwordComboBufferedClick");

	virtual void NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float TotalDuration, const FAnimNotifyEventReference& EventReference) override;
	virtual FString GetNotifyName_Implementation() const override;
};
