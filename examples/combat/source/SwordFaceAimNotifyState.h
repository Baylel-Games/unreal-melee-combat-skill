#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "SwordFaceAimNotifyState.generated.h"

/**
 * Turns the character toward where the player is aiming (the controller's yaw, which the mouse
 * drives) for the length of the notify window. Put one over the wind-up of each attack so every
 * hit of a combo goes where the camera is looking, even if the aim changed since the last hit.
 */
UCLASS(meta = (DisplayName = "Sword Face Aim"))
class MYGAME_API USwordFaceAimNotifyState : public UAnimNotifyState
{
	GENERATED_BODY()

public:
	USwordFaceAimNotifyState();

	/** How fast the character turns, in degrees per second. */
	UPROPERTY(EditAnywhere, Category = "Sword", meta = (ClampMin = "30"))
	float TurnRate = 1080.f;

	/** Added to the aim yaw, in case an attack should land off-centre. */
	UPROPERTY(EditAnywhere, Category = "Sword")
	float YawOffset = 0.f;

	virtual void NotifyTick(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float FrameDeltaTime, const FAnimNotifyEventReference& EventReference) override;
	virtual FString GetNotifyName_Implementation() const override;
};
