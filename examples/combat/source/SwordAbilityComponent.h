#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/NetSerialization.h"
#include "SwordAbilityComponent.generated.h"

class ACharacter;
class UAnimInstance;
class UAnimMontage;
class UInputAction;
class UInputComponent;
class UCameraComponent;
class UNiagaraSystem;
class UNiagaraComponent;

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

	/** Dash only: played instead of Montage when dashing left or right. The body then keeps facing the camera. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ability|Dash")
	TObjectPtr<UAnimMontage> MontageLeft;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ability|Dash")
	TObjectPtr<UAnimMontage> MontageRight;

	/** Where the left and right dash montages start, in seconds. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ability|Dash", meta = (ClampMin = "0"))
	float StartTimeLeft = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ability|Dash", meta = (ClampMin = "0"))
	float StartTimeRight = 0.f;

	/** Where in the montage to start, in seconds. Skips a wind-up. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ability", meta = (ClampMin = "0"))
	float StartTime = 0.f;

	/**
	 * How far the move carries the character, in cm, moved by code. For a dash it is the dash; for
	 * an action it is a lunge toward the aim at the start of the move. Use it with animations that
	 * stay in place. 0 means only the animation's own root motion moves the character.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ability|Dash", meta = (ClampMin = "0"))
	float DashDistance = 0.f;

	/** How long the code-moved dash or lunge takes, in seconds. Shorter is faster. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ability|Dash", meta = (ClampMin = "0.05"))
	float DashDuration = 0.3f;

	/** How fast the montage plays. Above 1 makes the move quicker; root motion covers the same distance in less time. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ability", meta = (ClampMin = "0.25", ClampMax = "4"))
	float PlayRate = 1.f;

	/** Widens the camera's field of view by this many degrees while the ability runs. A sense of speed for a dash. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ability", meta = (ClampMin = "0", ClampMax = "40"))
	float CameraFovKick = 0.f;

	/**
	 * Effect spawned on the character when the ability starts, facing the way it moves, and switched
	 * off when the ability ends (its particles then fade by themselves). If the effect has a user
	 * parameter called "Skeletal Mesh", it is given the character's mesh (afterimages, body trails).
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ability")
	TObjectPtr<UNiagaraSystem> StartEffect;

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

	/**
	 * While standing still the body does not follow the camera, so the camera can orbit freely.
	 * The body turns to the camera again as soon as the character moves, blocks or attacks.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Facing", meta = (EditCondition = "bFaceCamera"))
	bool bFreeCameraWhenIdle = true;

	/**
	 * In the air, attack and ability animations do not move the character (their root motion is
	 * ignored), so a jump keeps its momentum and air control through an attack. A dash still moves.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Jumping")
	bool bKeepMomentumInAir = true;

	/**
	 * For this long after a dash ends, the character's speed is held to its normal top speed, so
	 * it does not slide on at dash speed. 0 lets the dash's momentum carry on.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Abilities", meta = (ClampMin = "0"))
	float DashBrakeTime = 0.35f;

	/** How fast the camera's field of view moves into a kick and back out, in degrees per second. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Abilities", meta = (ClampMin = "1"))
	float FovKickInSpeed = 160.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Abilities", meta = (ClampMin = "1"))
	float FovKickOutSpeed = 45.f;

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

	/**
	 * Gravity on the way up, as a multiple of normal gravity. Higher makes a jump snappier. The
	 * jump's launch speed is raised to match, so it still reaches the same height. 0 leaves the
	 * character's own gravity and jump alone.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Jumping", meta = (ClampMin = "0", ClampMax = "10"))
	float RiseGravity = 2.f;

	/** Gravity on the way down. Higher than Rise Gravity makes the fall quicker than the rise, which reads as weight. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Jumping", meta = (ClampMin = "0", ClampMax = "10", EditCondition = "RiseGravity > 0"))
	float FallGravity = 3.f;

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

public:
	/**
	 * For tests: how many keys the local player really has mapped to this action right now, through
	 * the mapping contexts that are active. 0 means pressing the key would do nothing.
	 */
	UFUNCTION(BlueprintCallable, Category = "Abilities|Testing")
	int32 CountKeysMappedTo(const UInputAction* Action) const;

private:

	// Network. The owning player runs everything locally, at once, and tells the server which
	// ability is active so the server can move the character the same way (a dash, a lunge, a slow
	// block walk) and knows when it is blocking. The server believes the client (prototype rule).
	UFUNCTION(Server, Reliable)
	void ServerSetActive(int8 Index, FVector_NetQuantizeNormal Direction, bool bDriven);

	UFUNCTION(Server, Reliable)
	void ServerClearActive();

	/** The tick for a character somebody else controls. */
	void TickRemote(float DeltaTime);
	bool IsDead() const;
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
	float BaseFov = -1.f;
	bool bRootMotionIgnored = false;
	double DashBrakeUntil = 0.0;
	FVector DashDirection = FVector::ForwardVector;
	bool bDashDriven = false;

	UPROPERTY(Transient)
	TObjectPtr<UNiagaraComponent> ActiveEffect;

	/** The montage the active ability is playing (a dash may pick a left or right one). */
	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> ActiveMontage;

	/** A dash whose animation is still fading out: its distance scale stays on until it has stopped. */
	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> FadingDash;

	UPROPERTY(Transient)
	TObjectPtr<UCameraComponent> Camera;
};
