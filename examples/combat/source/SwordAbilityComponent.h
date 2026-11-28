#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "SwordAbilityComponent.generated.h"

class ACharacter;
class UAnimInstance;
class UAnimMontage;
class UInputAction;
class UInputComponent;

UENUM(BlueprintType)
enum class ESwordAbilityKind : uint8
{
	/** Press once: the montage plays through (special attacks, the ultimate). */
	Action,
	/** Lasts while the button is held: the montage loops and stops on release (block). */
	Hold,
	/** Press once: the character turns to the direction being pushed and the montage carries it (dash). */
	Dash,
};

/** One button and what it does. */
USTRUCT(BlueprintType)
struct FSwordAbility
{
	GENERATED_BODY()

	/** What code and tests call this ability. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ability")
	FName Name;

	/** The input action that triggers it. Which key that is lives in the input mapping context. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ability")
	TObjectPtr<UInputAction> Input;

	/** The animation. Put a Sword Cancel Window notify over its recovery. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ability")
	TObjectPtr<UAnimMontage> Montage;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ability")
	ESwordAbilityKind Kind = ESwordAbilityKind::Action;

	/** Seconds from one use to the next. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ability", meta = (ClampMin = "0"))
	float Cooldown = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ability")
	bool bAllowInAir = false;

	/** May start in the middle of an attack or another ability, outside its cancel window (dash). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ability")
	bool bInterruptsActions = false;

	/** Nothing cuts it short before its cancel window, not even a dash (ultimate). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ability")
	bool bUninterruptible = false;

	/** Scales how far the animation carries the character. Below 1 shortens a dash or a lunge. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ability", meta = (ClampMin = "0", ClampMax = "3"))
	float RootMotionScale = 1.f;

	/** Walking speed while a Hold ability is up, in cm/s. 0 roots the character. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ability", meta = (ClampMin = "0"))
	float HoldWalkSpeed = 0.f;

	/** Turn toward where the camera looks: at the start for an action, all the time for a hold. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ability")
	bool bFaceAim = true;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FSwordAbilityStarted, FName, Ability);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FSwordAbilityEnded, FName, Ability, bool, bCutShort);

/**
 * The character's abilities besides the basic combo: block, special attacks, dash, ultimate, and
 * the double jump. Each ability is a row in Abilities: an input action, a montage and its rules.
 *
 * The rules are the same as for the combo. An ability is committed until its montage reaches a
 * Sword Cancel Window notify. While committed, movement and jumping are held, attack clicks are
 * remembered, and another ability only starts if it is marked Interrupts Actions. A press that
 * cannot start yet is remembered for BufferTime and starts the moment it can. Once the cancel
 * window is open, another ability, an attack, a jump or a move key ends the animation.
 */
UCLASS(ClassGroup = (Sword), meta = (BlueprintSpawnableComponent, DisplayName = "Sword Abilities"))
class MYGAME_API USwordAbilityComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	USwordAbilityComponent();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Abilities")
	TArray<FSwordAbility> Abilities;

	/** A press that cannot start yet is remembered this long, in seconds. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Abilities", meta = (ClampMin = "0", ClampMax = "1"))
	float BufferTime = 0.25f;

	/** How fast an ability turns the character toward the aim, in degrees per second. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Abilities", meta = (ClampMin = "30"))
	float AimTurnRate = 1080.f;

	/** An action turns toward the aim for this long after it starts, in seconds. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Abilities", meta = (ClampMin = "0"))
	float AimTurnTime = 0.25f;

	/**
	 * The character always faces where the camera looks and strafes: A, S and D move the legs
	 * sideways and backwards without turning the body. Off leaves the character's own setting.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Facing")
	bool bFaceCamera = true;

	/** How fast the body follows the camera, in degrees per second. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Facing", meta = (ClampMin = "30", EditCondition = "bFaceCamera"))
	float FaceCameraTurnRate = 720.f;

	/**
	 * Top speed when moving sideways or backwards while facing the camera, in cm/s. Running
	 * forward keeps the character's own walk speed. Match it to the strafe animations, or the feet
	 * slide. 0 means no limit.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Facing", meta = (ClampMin = "0", EditCondition = "bFaceCamera"))
	float StrafeSpeed = 300.f;

	/** Movement within this many degrees of straight ahead counts as running forward. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Facing", meta = (ClampMin = "0", ClampMax = "180", EditCondition = "bFaceCamera"))
	float ForwardRunAngle = 60.f;

	/** Jumps before landing. 2 is a double jump. 0 leaves the character's own setting. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Jumping", meta = (ClampMin = "0"))
	int32 MaxJumps = 2;

	/** How much steering there is in the air, 0 to 1. Negative leaves the character's own setting. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Jumping", meta = (ClampMax = "1"))
	float AirControl = 0.8f;

	/** Played on the second and later jumps. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Jumping")
	TObjectPtr<UAnimMontage> DoubleJumpMontage;

	/** Played on any jump made while pushing left (A). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Jumping")
	TObjectPtr<UAnimMontage> JumpLeftMontage;

	/** Played on any jump made while pushing right (D). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Jumping")
	TObjectPtr<UAnimMontage> JumpRightMontage;

	UPROPERTY(BlueprintAssignable, Category = "Abilities")
	FSwordAbilityStarted OnAbilityStarted;

	/** bCutShort is true when something else ended it before its animation finished. */
	UPROPERTY(BlueprintAssignable, Category = "Abilities")
	FSwordAbilityEnded OnAbilityEnded;

	/** What the button does when it goes down. Starts the ability, or remembers the press. */
	UFUNCTION(BlueprintCallable, Category = "Abilities")
	void PressAbility(FName Ability);

	UFUNCTION(BlueprintCallable, Category = "Abilities")
	void ReleaseAbility(FName Ability);

	/** The ability whose animation is playing, or None. */
	UFUNCTION(BlueprintPure, Category = "Abilities")
	FName GetActiveAbility() const;

	/** True while a Hold ability is up (the block). */
	UFUNCTION(BlueprintPure, Category = "Abilities")
	bool IsBlocking() const;

	/** True while an ability is playing and has not reached its cancel window. */
	UFUNCTION(BlueprintPure, Category = "Abilities")
	bool IsCommitted() const;

	UFUNCTION(BlueprintPure, Category = "Abilities")
	float GetCooldownRemaining(FName Ability) const;

	UFUNCTION(BlueprintCallable, Category = "Abilities")
	void ResetCooldowns();

	/** For tests: holds or lets go of the ability's input action, as if its key were pressed. */
	UFUNCTION(BlueprintCallable, Category = "Abilities")
	void InjectAbilityInput(FName Ability, bool bDown);

	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	int32 FindAbility(FName Ability) const;
	bool CanStart(int32 Index) const;
	void Start(int32 Index);
	void Press(int32 Index);
	void Release(int32 Index);
	void BindInput();
	UAnimInstance* GetAnimInstance() const;
	bool ActiveInCancelWindow() const;
	bool IsJumpMontage(const UAnimMontage* Montage) const;
	void FinishActive(bool bCutShort);
	double Now() const;

	UPROPERTY(Transient)
	TObjectPtr<ACharacter> Character;

	TWeakObjectPtr<UInputComponent> BoundInput;
	TWeakObjectPtr<AActor> TickAfter;
	TArray<double> CooldownEnd;
	int32 ActiveIndex = INDEX_NONE;
	double ActiveSince = 0.0;
	int32 HeldIndex = INDEX_NONE;
	int32 BufferedIndex = INDEX_NONE;
	double BufferedAt = 0.0;
	int32 LastJumpCount = 0;
	float BaseWalkSpeed = 0.f;
};
