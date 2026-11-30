#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "SwordAssetTools.generated.h"

class UAnimMontage;
class UAnimSequence;
class UBlendSpace;
class UWorld;

/** Helpers for the asset wiring scripts. They do nothing in a packaged game. */
UCLASS()
class MYGAME_API USwordAssetTools : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/**
	 * Rebuilds a blend space's interpolation data after its samples were changed by script.
	 * The editor only does this from its own blend space window; without it, added samples are
	 * stored but never played. Returns how many samples are valid.
	 */
	UFUNCTION(BlueprintCallable, Category = "Sword|Asset Tools")
	static int32 RebuildBlendSpace(UBlendSpace* BlendSpace);

	/**
	 * Starts a play session in the editor with one player hosting and the others joined to it, all
	 * in this process. For automated tests of network play.
	 */
	UFUNCTION(BlueprintCallable, Category = "Sword|Asset Tools")
	static void StartHostedPlaySession(int32 Players = 2);

	/** The worlds of the running play session: one per player. */
	UFUNCTION(BlueprintCallable, Category = "Sword|Asset Tools")
	static TArray<UWorld*> GetPlayWorlds();

	/**
	 * Rebuilds a montage as a combo made of separate clips, one per hit, laid end to end, with the
	 * sections the combo logic expects: Hit1, Hit1Recovery, Hit2, Hit2Recovery, ..., and the last
	 * hit as one section. Each hit's next section is its own recovery; a recovery ends the montage.
	 * RecoveryStarts[i] is where hit i's recovery begins, in seconds of its clip. All notifies are
	 * removed (their times no longer mean anything). Returns the new length in seconds.
	 */
	UFUNCTION(BlueprintCallable, Category = "Sword|Asset Tools")
	static float BuildComboMontage(UAnimMontage* Montage, const TArray<UAnimSequence*>& Clips, const TArray<float>& RecoveryStarts, const TArray<float>& PlayRates);
};
