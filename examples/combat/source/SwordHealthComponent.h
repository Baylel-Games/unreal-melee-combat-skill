#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "SwordHealthComponent.generated.h"

class ACharacter;
class UAnimMontage;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FSwordHitEvent, float, Damage, bool, bBlocked, AActor*, Attacker);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FSwordDeathEvent, AActor*, Killer);

/**
 * Health for a fighter, decided by the server.
 *
 * Hits arrive through ApplyHit on the server (the hit-detection notify of an attack calls it). A
 * hit from the front while the victim blocks is reduced. Everyone sees the reaction, the knock-out
 * and the respawn. Health is drawn as a bar over the head for now.
 */
UCLASS(ClassGroup = (Combat), meta = (BlueprintSpawnableComponent))
class MYGAME_API USwordHealthComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	USwordHealthComponent();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Health", meta = (ClampMin = "1"))
	float MaxHealth = 100.f;

	/** A blocked hit does this fraction of its damage. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Health", meta = (ClampMin = "0", ClampMax = "1"))
	float BlockedDamageFraction = 0.2f;

	/** A block only covers attackers within this many degrees of straight ahead. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Health", meta = (ClampMin = "0", ClampMax = "180"))
	float BlockArc = 75.f;

	/** Seconds between being knocked out and coming back. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Health", meta = (ClampMin = "0.5"))
	float RespawnDelay = 3.f;

	/**
	 * Reactions by name: <Tier>_<Part>_<Direction>, for example Medium_Chest_F or Heavy_Gut_L, and
	 * Knockdown_Torso_<Direction> for a knock-out. Tier is Medium or Heavy (see Heavy Damage), Part
	 * is Head, Chest or Gut (from how high the hit landed), Direction is F, B, L or R (where the
	 * attacker stands, seen from the victim). A missing entry falls back to the chest, then to the
	 * plain Hit Reactions list.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Health")
	TMap<FName, TObjectPtr<UAnimMontage>> Reactions;

	/** A hit of at least this much damage (before blocking) gets a Heavy reaction. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Health", meta = (ClampMin = "0"))
	float HeavyDamage = 14.f;

	/** How fast the reactions play. Faster means a shorter stagger. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Health", meta = (ClampMin = "0.25", ClampMax = "4"))
	float MediumReactionRate = 2.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Health", meta = (ClampMin = "0.25", ClampMax = "4"))
	float HeavyReactionRate = 1.5f;

	/** The victim cannot move or act for this fraction of the reaction; the rest is free recovery. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Health", meta = (ClampMin = "0", ClampMax = "1"))
	float StaggerFraction = 0.6f;

	/** One of these plays when a hit lands and is not blocked. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Health")
	TArray<TObjectPtr<UAnimMontage>> HitReactions;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Health")
	bool bDrawHealthBar = true;

	UPROPERTY(BlueprintAssignable, Category = "Health")
	FSwordHitEvent OnHit;

	UPROPERTY(BlueprintAssignable, Category = "Health")
	FSwordDeathEvent OnDied;

	/** Server only. Returns the damage actually done. */
	UFUNCTION(BlueprintCallable, Category = "Health")
	float ApplyHit(float Damage, AActor* Attacker, FVector Point);

	UFUNCTION(BlueprintPure, Category = "Health")
	float GetHealth() const { return Health; }

	UFUNCTION(BlueprintPure, Category = "Health")
	bool IsDead() const { return bDead; }

	UFUNCTION(BlueprintPure, Category = "Health")
	int32 GetKnockOuts() const { return KnockOuts; }

	/** True while a hit reaction holds this fighter: no moving, no attacking. */
	UFUNCTION(BlueprintPure, Category = "Health")
	bool IsStaggered() const;

	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

private:
	UPROPERTY(Replicated)
	float Health = 100.f;

	UPROPERTY(ReplicatedUsing = OnRep_Dead)
	bool bDead = false;

	/** How many times this fighter has been knocked out. */
	UPROPERTY(Replicated)
	int32 KnockOuts = 0;

	UFUNCTION()
	void OnRep_Dead();

	UFUNCTION(NetMulticast, Unreliable)
	void MulticastHit(float Damage, bool bBlocked, AActor* Attacker, UAnimMontage* Reaction, float Rate);

	/** The knock-down playing on a knocked-out fighter. None means a ragdoll. */
	UPROPERTY(Replicated)
	TObjectPtr<UAnimMontage> DeathMontage;

	UAnimMontage* FindReaction(const FString& Tier, const FString& Part, const FString& Direction) const;
	double StaggerUntil = 0.0;

	void SetDeadVisuals(bool bNowDead);
	void Respawn();

	UPROPERTY(Transient)
	TObjectPtr<ACharacter> Character;

	FTransform MeshRelative;
	FName MeshProfile;
	FTimerHandle RespawnTimer;
};
