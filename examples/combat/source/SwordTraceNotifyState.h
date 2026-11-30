#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "SwordTraceNotifyState.generated.h"

class UNiagaraSystem;
class UStaticMeshComponent;

/**
 * Sword hit detection for the length of the notify window.
 *
 * Each tick it sweeps a few points along the blade from where they were last frame to where
 * they are now, so a fast swing cannot pass through something between frames. The first time
 * the blade touches an actor during a window it spawns ImpactEffect at the contact point.
 * An actor is only hit once per window.
 */
UCLASS(meta = (DisplayName = "Sword Trace"))
class MYGAME_API USwordTraceNotifyState : public UAnimNotifyState
{
	GENERATED_BODY()

public:
	USwordTraceNotifyState();

	/**
	 * Trace a fist instead of the blade: the bone to follow (hand_l, hand_r). None means the sword.
	 * Blade Radius is then the size of the fist.
	 */
	UPROPERTY(EditAnywhere, Category = "Fist")
	FName FistBone = NAME_None;

	/** Name of the sword's static mesh component on the owning actor. */
	UPROPERTY(EditAnywhere, Category = "Sword")
	FName SwordComponentName = TEXT("SwordV1");

	/** Blade ends in the sword component's local space (cm). */
	UPROPERTY(EditAnywhere, Category = "Sword")
	FVector BladeStart = FVector(0.0, 0.0, -20.0);

	UPROPERTY(EditAnywhere, Category = "Sword")
	FVector BladeEnd = FVector(0.0, 0.0, -118.0);

	/** Thickness of the swept blade (cm). */
	UPROPERTY(EditAnywhere, Category = "Sword", meta = (ClampMin = "0.5"))
	float BladeRadius = 5.f;

	/** Points sampled along the blade. More points catch thinner objects. */
	UPROPERTY(EditAnywhere, Category = "Sword", meta = (ClampMin = "2", ClampMax = "12"))
	int32 BladeSamples = 5;

	/** Also react to level geometry (floor, walls), not only pawns and physics objects. */
	UPROPERTY(EditAnywhere, Category = "Sword")
	bool bHitWorld = true;

	UPROPERTY(EditAnywhere, Category = "Effect")
	TObjectPtr<UNiagaraSystem> ImpactEffect;

	UPROPERTY(EditAnywhere, Category = "Effect", meta = (ClampMin = "0.05"))
	float EffectScale = 1.f;

	/** Health taken from a fighter this hits. Decided on the server; the effect shows on every machine. */
	UPROPERTY(EditAnywhere, Category = "Damage", meta = (ClampMin = "0"))
	float Damage = 10.f;

	/** Draw the sweeps and contact points for a couple of seconds. */
	UPROPERTY(EditAnywhere, Category = "Debug")
	bool bDrawDebug = false;

	virtual void NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float TotalDuration, const FAnimNotifyEventReference& EventReference) override;
	virtual void NotifyTick(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float FrameDeltaTime, const FAnimNotifyEventReference& EventReference) override;
	virtual void NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference) override;
	virtual FString GetNotifyName_Implementation() const override;

private:
	// One notify object is shared by every character playing the montage, so per-character
	// state is keyed by mesh component.
	struct FTraceState
	{
		TArray<FVector> PreviousPoints;
		TSet<TWeakObjectPtr<AActor>> HitActors;
	};

	TMap<TWeakObjectPtr<USkeletalMeshComponent>, FTraceState> States;

	UStaticMeshComponent* FindSword(const USkeletalMeshComponent* MeshComp) const;
	void SampleBlade(const UStaticMeshComponent* Sword, TArray<FVector>& OutPoints) const;
	bool SamplePoints(const USkeletalMeshComponent* MeshComp, TArray<FVector>& OutPoints) const;
};
