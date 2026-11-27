#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "SwordComboLibrary.generated.h"

class UAnimInstance;
class UAnimMontage;

UCLASS()
class MYGAME_API USwordComboLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/**
	 * Should an attack click be acted on right now?
	 *
	 * True when the combo montage is not playing (the click starts the combo), or when the
	 * current attack's Sword Combo Window notify is open and this swing has not already been
	 * chained. A click before the window opens is remembered for the window's BufferTime (see
	 * USwordComboWindowNotifyState); any other click is dropped.
	 *
	 * WindowFraction is only used for an attack that has no Sword Combo Window on the montage:
	 * the window is then the final WindowFraction of the hit section.
	 */
	UFUNCTION(BlueprintPure, Category = "Sword Combo")
	static bool SwordComboAcceptsClick(const UAnimInstance* AnimInstance, const UAnimMontage* Montage, float WindowFraction = 0.2f);

	/**
	 * True while the current attack can still be chained: another attack follows and its combo
	 * window has not closed yet. Used to stop movement cancelling the montage before the click
	 * window has had its chance.
	 */
	UFUNCTION(BlueprintPure, Category = "Sword Combo")
	static bool SwordComboWindowAhead(const UAnimInstance* AnimInstance, const UAnimMontage* Montage);

	/**
	 * Where the current attack (hit plus recovery) starts and ends in montage time, and how far through it we are (0-1).
	 * Returns false when the montage is not playing.
	 */
	UFUNCTION(BlueprintPure, Category = "Sword Combo")
	static bool GetSwordAttackProgress(const UAnimInstance* AnimInstance, const UAnimMontage* Montage, float& AttackStart, float& AttackEnd, float& Progress);

	/** True if a Sword Combo Window or Sword Cancel Window notify on the montage covers this time. */
	static bool InCancelWindow(const UAnimMontage* Montage, float Position);

	/** If an attack click was dropped as too early within BufferTime, calls the click event on the mesh's owner. */
	static void ReplayBufferedClick(class USkeletalMeshComponent* MeshComp, float BufferTime, FName ClickEvent);

	/** True, once, if a click was dropped as too early no more than BufferTime seconds ago. */
	static bool TakeBufferedClick(const UAnimInstance* AnimInstance, float BufferTime);

	/** While alive, SwordComboAcceptsClick treats the window of this anim instance as open. */
	struct FScopedBufferedClick
	{
		explicit FScopedBufferedClick(const UAnimInstance* AnimInstance);
		~FScopedBufferedClick();
	};
};
