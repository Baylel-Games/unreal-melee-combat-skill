#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "SwordNetMontageComponent.generated.h"

class UAnimInstance;
class UAnimMontage;

/** What the owning player's character is playing right now, as sent over the network. */
USTRUCT()
struct FSwordMontageState
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<UAnimMontage> Montage;

	UPROPERTY()
	FName Section;

	UPROPERTY()
	float Position = 0.f;

	UPROPERTY()
	float PlayRate = 1.f;

	/** Bumped on every send so two identical states in a row still arrive as a change. */
	UPROPERTY()
	uint8 Serial = 0;
};

/**
 * Shows this character's attack and ability animations to the other players.
 *
 * The player who owns the character plays montages locally, at once, exactly as in single player
 * (the combo Blueprint, the ability component, jumps). This component watches what is playing and
 * tells the server, which plays the same thing on its copy and passes it on to everyone else.
 * Because the server plays the montage too, its root motion and its hit-detection notifies run
 * there, which is what makes movement and damage authoritative.
 *
 * Prototype rules: the server believes the owning client about what it started and when.
 */
UCLASS(ClassGroup = (Combat), meta = (BlueprintSpawnableComponent))
class MYGAME_API USwordNetMontageComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	USwordNetMontageComponent();

	/** While something plays, the state is sent again this often, so a loop or a missed change heals. */
	UPROPERTY(EditAnywhere, Category = "Network", meta = (ClampMin = "0.1"))
	float ResyncInterval = 0.5f;

	/** A copy this far off the owner's position in the montage is snapped to it, in seconds. */
	UPROPERTY(EditAnywhere, Category = "Network", meta = (ClampMin = "0.05"))
	float PositionTolerance = 0.3f;

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

private:
	UPROPERTY(ReplicatedUsing = OnRep_State)
	FSwordMontageState State;

	UFUNCTION(Server, Reliable)
	void ServerSetState(const FSwordMontageState& NewState);

	UFUNCTION()
	void OnRep_State();

	void Apply(const FSwordMontageState& NewState) const;
	UAnimInstance* GetAnimInstance() const;
	bool IsLocallyControlled() const;

	FSwordMontageState LastSent;
	double LastSentAt = 0.0;
};
