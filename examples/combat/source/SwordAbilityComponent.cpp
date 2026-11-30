#include "SwordAbilityComponent.h"

#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Camera/CameraComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "InputAction.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "SwordComboLibrary.h"
#include "SwordHealthComponent.h"

USwordAbilityComponent::USwordAbilityComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	SetIsReplicatedByDefault(true);		// for the server calls below; no replicated properties
	// Same group as the movement component, which is made to tick after this one in BeginPlay:
	// this component has to see the frame's move input before movement uses it up.
	PrimaryComponentTick.TickGroup = TG_PrePhysics;
}

void USwordAbilityComponent::BeginPlay()
{
	Super::BeginPlay();

	Character = Cast<ACharacter>(GetOwner());
	CooldownEnd.Init(0.0, Abilities.Num());
	if (!Character)
	{
		return;
	}
	if (UCharacterMovementComponent* Movement = Character->GetCharacterMovement())
	{
		Movement->AddTickPrerequisiteComponent(this);
		BaseWalkSpeed = Movement->MaxWalkSpeed;
		if (AirControl >= 0.f)
		{
			Movement->AirControl = AirControl;
		}
		if (RiseGravity > 0.f && Movement->GravityScale > 0.f)
		{
			// Same jump height under the stronger gravity: height = speed squared / (2 x gravity).
			Movement->JumpZVelocity *= FMath::Sqrt(RiseGravity / Movement->GravityScale);
			Movement->GravityScale = RiseGravity;
		}
		if (bFaceCamera)
		{
			// Strafing: the body follows the camera and the legs follow the movement direction.
			Movement->bOrientRotationToMovement = false;
			Movement->bUseControllerDesiredRotation = true;
			Movement->RotationRate.Yaw = FaceCameraTurnRate;
			Character->bUseControllerRotationYaw = false;
		}
	}
	if (MaxJumps > 0)
	{
		Character->JumpMaxCount = MaxJumps;
	}
	Camera = Character->FindComponentByClass<UCameraComponent>();
	BaseFov = Camera ? Camera->FieldOfView : -1.f;
}

bool USwordAbilityComponent::IsJumpMontage(const UAnimMontage* Montage) const
{
	return Montage && (Montage == DoubleJumpMontage || Montage == JumpLeftMontage || Montage == JumpRightMontage);
}

void USwordAbilityComponent::FinishActive(bool bCutShort)
{
	if (!Abilities.IsValidIndex(ActiveIndex))
	{
		return;
	}
	const FName Ended = Abilities[ActiveIndex].Name;
	if (Character && Character->IsLocallyControlled() && !Character->HasAuthority())
	{
		ServerClearActive();
	}
	const UAnimInstance* Anim = GetAnimInstance();
	UAnimMontage* Montage = ActiveMontage ? ActiveMontage.Get() : Abilities[ActiveIndex].Montage.Get();
	ActiveMontage = nullptr;
	bDashDriven = false;
	if (ActiveEffect)
	{
		ActiveEffect->Deactivate();		// stops spawning; what is already out fades by itself
		ActiveEffect = nullptr;
	}
	const bool bDashFading = Abilities[ActiveIndex].Kind == ESwordAbilityKind::Dash && Anim && Anim->Montage_IsPlaying(Montage);
	if (Abilities[ActiveIndex].Kind == ESwordAbilityKind::Dash)
	{
		DashBrakeUntil = Now() + DashBrakeTime;
	}
	ActiveIndex = INDEX_NONE;
	if (bDashFading)
	{
		// The dash still carries the character while it fades out. Resetting the scale now would
		// let that tail run at full distance; TickComponent resets it once the fade is over.
		FadingDash = Montage;
	}
	else if (Character)
	{
		Character->SetAnimRootMotionTranslationScale(1.f);
	}
	OnAbilityEnded.Broadcast(Ended, bCutShort);
}

double USwordAbilityComponent::Now() const
{
	const UWorld* World = GetWorld();
	return World ? World->GetTimeSeconds() : 0.0;
}

UAnimInstance* USwordAbilityComponent::GetAnimInstance() const
{
	return Character && Character->GetMesh() ? Character->GetMesh()->GetAnimInstance() : nullptr;
}

int32 USwordAbilityComponent::FindAbility(FName Ability) const
{
	return Abilities.IndexOfByPredicate([Ability](const FSwordAbility& A) { return A.Name == Ability; });
}

bool USwordAbilityComponent::ActiveInCancelWindow() const
{
	const UAnimInstance* Anim = GetAnimInstance();
	if (!Anim || !Abilities.IsValidIndex(ActiveIndex))
	{
		return true;
	}
	if (bDashDriven)
	{
		return false;		// a code-moved dash is committed until it ends
	}
	const UAnimMontage* Montage = ActiveMontage ? ActiveMontage.Get() : Abilities[ActiveIndex].Montage.Get();
	return USwordComboLibrary::InCancelWindow(Montage, Anim->Montage_GetPosition(Montage));
}

FName USwordAbilityComponent::GetActiveAbility() const
{
	return Abilities.IsValidIndex(ActiveIndex) ? Abilities[ActiveIndex].Name : NAME_None;
}

bool USwordAbilityComponent::IsBlocking() const
{
	return Abilities.IsValidIndex(ActiveIndex) && Abilities[ActiveIndex].Kind == ESwordAbilityKind::Hold;
}

bool USwordAbilityComponent::IsCommitted() const
{
	// A hold never commits: an attack or another ability comes straight out of a block.
	if (IsDead())
	{
		return true;		// knocked out: nothing starts, clicks included
	}
	return Abilities.IsValidIndex(ActiveIndex) && Abilities[ActiveIndex].Kind != ESwordAbilityKind::Hold && !ActiveInCancelWindow();
}

bool USwordAbilityComponent::IsDead() const
{
	// Knocked out, or held by a hit reaction: either way nothing can be started.
	const USwordHealthComponent* Health = GetOwner() ? GetOwner()->FindComponentByClass<USwordHealthComponent>() : nullptr;
	return Health && (Health->IsDead() || Health->IsStaggered());
}

void USwordAbilityComponent::ServerSetActive_Implementation(int8 Index, FVector_NetQuantizeNormal Direction, bool bDriven)
{
	if (!Abilities.IsValidIndex(Index) || (Character && Character->IsLocallyControlled()))
	{
		return;
	}
	ActiveIndex = Index;
	ActiveSince = Now();
	DashDirection = Direction;
	bDashDriven = bDriven;
}

void USwordAbilityComponent::ServerClearActive_Implementation()
{
	if (Character && Character->IsLocallyControlled())
	{
		return;
	}
	if (Abilities.IsValidIndex(ActiveIndex) && Abilities[ActiveIndex].Kind == ESwordAbilityKind::Dash)
	{
		DashBrakeUntil = Now() + DashBrakeTime;
	}
	ActiveIndex = INDEX_NONE;
	bDashDriven = false;
}

void USwordAbilityComponent::TickRemote(float DeltaTime)
{
	UCharacterMovementComponent* Movement = Character->GetCharacterMovement();
	UAnimInstance* Anim = GetAnimInstance();
	if (!Movement)
	{
		return;
	}
	const bool bActive = Abilities.IsValidIndex(ActiveIndex);

	// Every machine: in the air an attack does not move the character (see TickComponent).
	if (Anim && bKeepMomentumInAir)
	{
		const bool bIgnore = Movement->IsFalling() && !(bActive && Abilities[ActiveIndex].Kind == ESwordAbilityKind::Dash);
		if (bIgnore != bRootMotionIgnored)
		{
			Anim->SetRootMotionMode(bIgnore ? ERootMotionMode::IgnoreRootMotion : ERootMotionMode::RootMotionFromMontagesOnly);
			bRootMotionIgnored = bIgnore;
		}
	}
	if (!Character->HasAuthority())
	{
		return;		// someone else's character on a client: the server sends its movement
	}

	// The server's copy of a client's character: the same movement rules the client applies.
	if (bActive && bDashDriven)
	{
		const FSwordAbility& Dash = Abilities[ActiveIndex];
		const float Progress = float(Now() - ActiveSince) / FMath::Max(0.05f, Dash.DashDuration);
		if (Progress >= 1.f)
		{
			bDashDriven = false;
			DashBrakeUntil = Now() + DashBrakeTime;
		}
		else
		{
			Movement->Velocity = DashDirection * (Dash.DashDistance / FMath::Max(0.05f, Dash.DashDuration) * (1.3f - 0.6f * Progress));
		}
	}
	if (!bDashDriven && Now() < DashBrakeUntil)
	{
		const FVector Flat = FVector(Movement->Velocity.X, Movement->Velocity.Y, 0.f).GetClampedToMaxSize(Movement->MaxWalkSpeed);
		Movement->Velocity = FVector(Flat.X, Flat.Y, Movement->Velocity.Z);
	}
	if (RiseGravity > 0.f)
	{
		const bool bDescending = Movement->IsFalling() && Movement->Velocity.Z < 0.f;
		Movement->GravityScale = bDescending ? FMath::Max(FallGravity, RiseGravity) : RiseGravity;
	}

	float Speed = BaseWalkSpeed;
	const FVector Wish = Movement->GetCurrentAcceleration().GetSafeNormal2D();		// input does not reach the server; acceleration does
	const bool bHolding = bActive && Abilities[ActiveIndex].Kind == ESwordAbilityKind::Hold;
	if (bHolding && Abilities[ActiveIndex].HoldWalkSpeed > 0.f)
	{
		Speed = Abilities[ActiveIndex].HoldWalkSpeed;
	}
	else if (bFaceCamera && StrafeSpeed > 0.f && !Wish.IsNearlyZero())
	{
		const float Angle = FMath::RadiansToDegrees(FMath::Acos(FVector::DotProduct(Wish, Character->GetActorForwardVector())));
		Speed = Angle <= ForwardRunAngle ? BaseWalkSpeed : FMath::Min(StrafeSpeed, BaseWalkSpeed);
	}
	else if (bFaceCamera && StrafeSpeed > 0.f)
	{
		Speed = Movement->MaxWalkSpeed;
	}
	Movement->MaxWalkSpeed = FMath::FInterpConstantTo(Movement->MaxWalkSpeed, Speed, DeltaTime, 2400.f);
	if (bFaceCamera)
	{
		const bool bBusy = !Wish.IsNearlyZero() || Movement->Velocity.SizeSquared2D() > 100.f || Movement->IsFalling() || bHolding;
		Movement->bUseControllerDesiredRotation = !bFreeCameraWhenIdle || bBusy;
	}
}

float USwordAbilityComponent::GetCooldownRemaining(FName Ability) const
{
	const int32 Index = FindAbility(Ability);
	return CooldownEnd.IsValidIndex(Index) ? FMath::Max(0.f, float(CooldownEnd[Index] - Now())) : 0.f;
}

void USwordAbilityComponent::ResetCooldowns()
{
	CooldownEnd.Init(0.0, Abilities.Num());
}

bool USwordAbilityComponent::CanStart(int32 Index) const
{
	const UAnimInstance* Anim = GetAnimInstance();
	if (!Character || !Anim || !Abilities.IsValidIndex(Index) || !CooldownEnd.IsValidIndex(Index))
	{
		return false;
	}
	const FSwordAbility& Ability = Abilities[Index];
	if (!Ability.Montage || Now() < CooldownEnd[Index] || IsDead())
	{
		return false;
	}
	const UCharacterMovementComponent* Movement = Character->GetCharacterMovement();
	if (!Ability.bAllowInAir && Movement && Movement->IsFalling())
	{
		return false;
	}

	if (Abilities.IsValidIndex(ActiveIndex))
	{
		const FSwordAbility& Current = Abilities[ActiveIndex];
		if (Current.Kind == ESwordAbilityKind::Hold || ActiveInCancelWindow())
		{
			return true;
		}
		return Ability.bInterruptsActions && !Current.bUninterruptible;
	}

	// Something this component did not start, such as the attack combo.
	const UAnimMontage* Other = Anim->GetCurrentActiveMontage();
	if (!Other || IsJumpMontage(Other) || Ability.bInterruptsActions)
	{
		return true;
	}
	return USwordComboLibrary::InCancelWindow(Other, Anim->Montage_GetPosition(Other));
}

void USwordAbilityComponent::Start(int32 Index)
{
	UAnimInstance* Anim = GetAnimInstance();
	const FSwordAbility& Ability = Abilities[Index];

	if (Abilities.IsValidIndex(ActiveIndex))
	{
		// A hold sits in its own montage slot, so the next montage does not stop it by itself.
		if (Abilities[ActiveIndex].Kind == ESwordAbilityKind::Hold)
		{
			Anim->Montage_Stop(0.15f, ActiveMontage ? ActiveMontage.Get() : Abilities[ActiveIndex].Montage.Get());
		}
		FinishActive(true);
	}

	UAnimMontage* Montage = Ability.Montage;
	FVector MoveDirection = Character->GetActorForwardVector();
	if (Ability.Kind == ESwordAbilityKind::Dash)
	{
		// Toward the direction being pushed, or straight ahead when no key is down.
		const FVector Wish = Character->GetLastMovementInputVector().GetSafeNormal2D();
		if (!Wish.IsNearlyZero(0.01))
		{
			MoveDirection = Wish;
			const float Side = FVector::DotProduct(Wish, Character->GetActorRightVector());
			UAnimMontage* Sideways = Side < -0.6f ? Ability.MontageLeft.Get() : Side > 0.6f ? Ability.MontageRight.Get() : nullptr;
			if (Sideways)
			{
				// A sideways dash has its own animation: the body keeps facing the camera.
				Montage = Sideways;
			}
			else
			{
				Character->SetActorRotation(FRotator(0.f, Wish.Rotation().Yaw, 0.f));
			}
		}
	}

	const float StartAt = Montage == Ability.MontageLeft && Montage != Ability.Montage ? Ability.StartTimeLeft
		: Montage == Ability.MontageRight && Montage != Ability.Montage ? Ability.StartTimeRight : Ability.StartTime;
	if (Anim->Montage_Play(Montage, Ability.PlayRate, EMontagePlayReturnType::MontageLength, StartAt) <= 0.f)
	{
		return;
	}
	ActiveMontage = Montage;
	DashDirection = MoveDirection;
	bDashDriven = Ability.Kind != ESwordAbilityKind::Hold && Ability.DashDistance > 0.f;
	if (const AController* Aimer = Character->GetController(); Aimer && Ability.Kind == ESwordAbilityKind::Action && Ability.bFaceAim)
	{
		// An action lunges where the camera looks, which is where the body is turning to.
		DashDirection = FRotator(0.f, Aimer->GetControlRotation().Yaw, 0.f).Vector();
	}
	if (Ability.StartEffect)
	{
		// Facing the way the character is about to move.
		ActiveEffect = UNiagaraFunctionLibrary::SpawnSystemAttached(Ability.StartEffect, Character->GetRootComponent(), NAME_None,
			Character->GetActorLocation(), MoveDirection.Rotation(), EAttachLocation::KeepWorldPosition, true);
		if (ActiveEffect)
		{
			UNiagaraFunctionLibrary::OverrideSystemUserVariableSkeletalMeshComponent(ActiveEffect, TEXT("Skeletal Mesh"), Character->GetMesh());
		}
	}
	if (Ability.Kind == ESwordAbilityKind::Hold && Ability.Montage && Ability.Montage->CompositeSections.Num() > 0)
	{
		const FName Section = Ability.Montage->GetSectionName(Ability.Montage->CompositeSections.Num() - 1);
		Anim->Montage_SetNextSection(Section, Section, Ability.Montage);
	}

	Character->SetAnimRootMotionTranslationScale(Ability.RootMotionScale);
	ActiveIndex = Index;
	ActiveSince = Now();
	CooldownEnd[Index] = ActiveSince + Ability.Cooldown;
	BufferedIndex = INDEX_NONE;
	OnAbilityStarted.Broadcast(Ability.Name);
	if (Character->IsLocallyControlled() && !Character->HasAuthority())
	{
		ServerSetActive(int8(Index), DashDirection, bDashDriven);
	}
}

void USwordAbilityComponent::Press(int32 Index)
{
	if (!Abilities.IsValidIndex(Index))
	{
		return;
	}
	if (Abilities[Index].Kind == ESwordAbilityKind::Hold)
	{
		HeldIndex = Index;
	}
	if (CanStart(Index))
	{
		Start(Index);
	}
	else
	{
		BufferedIndex = Index;
		BufferedAt = Now();
	}
}

void USwordAbilityComponent::Release(int32 Index)
{
	if (HeldIndex == Index)
	{
		HeldIndex = INDEX_NONE;
		if (BufferedIndex == Index)
		{
			BufferedIndex = INDEX_NONE;
		}
	}
}

void USwordAbilityComponent::PressAbility(FName Ability)
{
	Press(FindAbility(Ability));
}

void USwordAbilityComponent::ReleaseAbility(FName Ability)
{
	Release(FindAbility(Ability));
}

void USwordAbilityComponent::InjectAbilityInput(FName Ability, bool bDown)
{
	const int32 Index = FindAbility(Ability);
	const APlayerController* Player = Character ? Cast<APlayerController>(Character->GetController()) : nullptr;
	UEnhancedInputLocalPlayerSubsystem* Input = Player ? ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(Player->GetLocalPlayer()) : nullptr;
	if (!Input || !Abilities.IsValidIndex(Index) || !Abilities[Index].Input)
	{
		return;
	}
	if (bDown)
	{
		Input->StartContinuousInputInjectionForAction(Abilities[Index].Input, FInputActionValue(true), {}, {});
	}
	else
	{
		Input->StopContinuousInputInjectionForAction(Abilities[Index].Input);
	}
}

int32 USwordAbilityComponent::CountKeysMappedTo(const UInputAction* Action) const
{
	const APlayerController* Player = Character ? Cast<APlayerController>(Character->GetController()) : nullptr;
	const UEnhancedInputLocalPlayerSubsystem* Input = Player ? ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(Player->GetLocalPlayer()) : nullptr;
	return Input && Action ? Input->QueryKeysMappedToAction(Action).Num() : 0;
}

void USwordAbilityComponent::BindInput()
{
	UEnhancedInputComponent* Input = Character ? Cast<UEnhancedInputComponent>(Character->InputComponent) : nullptr;
	if (!Input || BoundInput == Input)
	{
		return;
	}
	BoundInput = Input;
	TWeakObjectPtr<USwordAbilityComponent> Self(this);
	for (int32 Index = 0; Index < Abilities.Num(); ++Index)
	{
		if (const UInputAction* Action = Abilities[Index].Input)
		{
			Input->BindActionValueLambda(Action, ETriggerEvent::Started, [Self, Index](const FInputActionValue&)
			{
				if (Self.IsValid()) { Self->Press(Index); }
			});
			Input->BindActionValueLambda(Action, ETriggerEvent::Completed, [Self, Index](const FInputActionValue&)
			{
				if (Self.IsValid()) { Self->Release(Index); }
			});
		}
	}
}

void USwordAbilityComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	UAnimInstance* Anim = GetAnimInstance();
	if (!Character || !Anim)
	{
		return;
	}
	if (!Character->IsLocallyControlled())
	{
		TickRemote(DeltaTime);
		return;
	}
	if (IsDead())
	{
		Character->ConsumeMovementInputVector();
		Character->StopJumping();
		return;
	}
	BindInput();
	// Input is handled in the controller's tick; run after it so this frame's presses are in.
	if (AController* Controller = Character->GetController(); Controller && TickAfter != Controller)
	{
		if (TickAfter.IsValid())
		{
			RemoveTickPrerequisiteActor(TickAfter.Get());
		}
		AddTickPrerequisiteActor(Controller);
		TickAfter = Controller;
	}

	// A dash that was fading out has stopped (or something new took over): back to normal distance,
	// and no sliding on at dash speed.
	if (FadingDash && (Abilities.IsValidIndex(ActiveIndex) || !Anim->Montage_IsPlaying(FadingDash)))
	{
		if (!Abilities.IsValidIndex(ActiveIndex))
		{
			Character->SetAnimRootMotionTranslationScale(1.f);
		}
		FadingDash = nullptr;
	}

	// Just after a dash: no sliding on at dash speed.
	if (UCharacterMovementComponent* Movement = Character->GetCharacterMovement(); Movement && !bDashDriven && Now() < DashBrakeUntil)
	{
		const FVector Flat = FVector(Movement->Velocity.X, Movement->Velocity.Y, 0.f).GetClampedToMaxSize(Movement->MaxWalkSpeed);
		Movement->Velocity = FVector(Flat.X, Flat.Y, Movement->Velocity.Z);
	}

	// Has the active ability's animation ended, or been replaced by something else?
	// A code-moved dash: carry the character, a little faster at the start than at the end.
	if (Abilities.IsValidIndex(ActiveIndex) && bDashDriven)
	{
		const FSwordAbility& Dash = Abilities[ActiveIndex];
		const float Progress = float(Now() - ActiveSince) / FMath::Max(0.05f, Dash.DashDuration);
		UCharacterMovementComponent* Movement = Character->GetCharacterMovement();
		if (Progress >= 1.f)
		{
			bDashDriven = false;
			if (Dash.Kind == ESwordAbilityKind::Dash)
			{
				Anim->Montage_Stop(0.2f, ActiveMontage);
			}
			else
			{
				DashBrakeUntil = Now() + DashBrakeTime;		// a lunge ends; the punch plays on
			}
		}
		else if (Movement)
		{
			const float Speed = Dash.DashDistance / FMath::Max(0.05f, Dash.DashDuration) * (1.3f - 0.6f * Progress);
			Movement->Velocity = DashDirection * Speed;		// level: no rising or falling during the dash
		}
	}

	if (Abilities.IsValidIndex(ActiveIndex) && !Anim->Montage_IsActive(ActiveMontage ? ActiveMontage.Get() : Abilities[ActiveIndex].Montage.Get()))
	{
		FinishActive(Anim->GetCurrentActiveMontage() != nullptr);
	}

	if (Abilities.IsValidIndex(ActiveIndex))
	{
		const FSwordAbility& Ability = Abilities[ActiveIndex];
		UAnimMontage* Montage = ActiveMontage ? ActiveMontage.Get() : Ability.Montage.Get();
		const bool bHold = Ability.Kind == ESwordAbilityKind::Hold;
		const bool bOpen = !bHold && ActiveInCancelWindow();
		const bool bWantsMove = !Character->GetPendingMovementInputVector().IsNearlyZero(0.01);

		const UAnimMontage* Latest = Anim->GetCurrentActiveMontage();
		if (bHold && (HeldIndex != ActiveIndex || (Latest && Latest != Montage && !IsJumpMontage(Latest))))
		{
			// Let go, or an attack started over the top of it.
			Anim->Montage_Stop(0.2f, Montage);
		}
		else if (bHold)
		{
			if (Ability.HoldWalkSpeed <= 0.f)
			{
				Character->ConsumeMovementInputVector();
			}
			Character->StopJumping();
		}
		else if (bOpen && (bWantsMove || Character->bPressedJump))
		{
			// The cancel window is open: moving or jumping walks out of the animation.
			Anim->Montage_Stop(Character->bPressedJump || Ability.Kind == ESwordAbilityKind::Dash ? 0.12f : 0.25f, Montage);
		}
		else
		{
			// Committed: no walking and no jumping.
			Character->ConsumeMovementInputVector();
			Character->StopJumping();
		}

		const bool bTurn = Ability.bFaceAim && Ability.Kind != ESwordAbilityKind::Dash && (bHold || Now() - ActiveSince <= AimTurnTime);
		if (const AController* Controller = Character->GetController(); bTurn && Controller)
		{
			const float Remaining = FMath::FindDeltaAngleDegrees(Character->GetActorRotation().Yaw, Controller->GetControlRotation().Yaw);
			const float Step = FMath::Clamp(Remaining, -AimTurnRate * DeltaTime, AimTurnRate * DeltaTime);
			if (!FMath::IsNearlyZero(Step, 0.01f))
			{
				Character->AddActorWorldRotation(FRotator(0.f, Step, 0.f));
			}
		}
	}

	// In the air an attack must not take over the movement: without this, its root motion replaces
	// the jump's velocity and the character stops and drops straight down. A dash is the exception.
	if (UCharacterMovementComponent* Movement = Character->GetCharacterMovement(); Movement && bKeepMomentumInAir)
	{
		const bool bDashing = Abilities.IsValidIndex(ActiveIndex) && Abilities[ActiveIndex].Kind == ESwordAbilityKind::Dash;
		const bool bIgnore = Movement->IsFalling() && !bDashing;
		if (bIgnore != bRootMotionIgnored)
		{
			Anim->SetRootMotionMode(bIgnore ? ERootMotionMode::IgnoreRootMotion : ERootMotionMode::RootMotionFromMontagesOnly);
			bRootMotionIgnored = bIgnore;
		}
	}

	// Heavier on the way down than on the way up.
	if (UCharacterMovementComponent* Movement = Character->GetCharacterMovement(); Movement && RiseGravity > 0.f)
	{
		const bool bDescending = Movement->IsFalling() && Movement->Velocity.Z < 0.f;
		Movement->GravityScale = bDescending ? FMath::Max(FallGravity, RiseGravity) : RiseGravity;
	}

	// Camera kick: widen the view while an ability that asks for it runs, then ease back.
	if (Camera && BaseFov > 0.f)
	{
		const float Kick = Abilities.IsValidIndex(ActiveIndex) ? Abilities[ActiveIndex].CameraFovKick : 0.f;
		const float Target = BaseFov + Kick;
		const float Speed = Target > Camera->FieldOfView ? FovKickInSpeed : FovKickOutSpeed;
		Camera->SetFieldOfView(FMath::FInterpConstantTo(Camera->FieldOfView, Target, DeltaTime, Speed));
	}

	// Walking speed: slow under a hold, strafe speed when not heading forward, else the run speed.
	if (UCharacterMovementComponent* Movement = Character->GetCharacterMovement())
	{
		float Speed = BaseWalkSpeed;
		const FVector Wish = Character->GetPendingMovementInputVector().GetSafeNormal2D();
		if (bFaceCamera)
		{
			// Standing still, the camera orbits freely; moving, blocking or attacking turns the body to it.
			const bool bHolding = Abilities.IsValidIndex(ActiveIndex) && Abilities[ActiveIndex].Kind == ESwordAbilityKind::Hold;
			const bool bBusy = !Wish.IsNearlyZero() || Movement->Velocity.SizeSquared2D() > 100.f || Movement->IsFalling() || bHolding;
			Movement->bUseControllerDesiredRotation = !bFreeCameraWhenIdle || bBusy;
		}
		if (Abilities.IsValidIndex(ActiveIndex) && Abilities[ActiveIndex].Kind == ESwordAbilityKind::Hold && Abilities[ActiveIndex].HoldWalkSpeed > 0.f)
		{
			Speed = Abilities[ActiveIndex].HoldWalkSpeed;
		}
		else if (bFaceCamera && StrafeSpeed > 0.f && !Wish.IsNearlyZero())
		{
			const float Angle = FMath::RadiansToDegrees(FMath::Acos(FVector::DotProduct(Wish, Character->GetActorForwardVector())));
			Speed = Angle <= ForwardRunAngle ? BaseWalkSpeed : FMath::Min(StrafeSpeed, BaseWalkSpeed);
		}
		else if (bFaceCamera && StrafeSpeed > 0.f)
		{
			// No key down: keep the current limit so a strafe coasts to a stop at strafe speed.
			Speed = Movement->MaxWalkSpeed;
		}
		Movement->MaxWalkSpeed = FMath::FInterpConstantTo(Movement->MaxWalkSpeed, Speed, DeltaTime, 2400.f);
	}

	// A remembered press starts the moment it can.
	if (Abilities.IsValidIndex(BufferedIndex))
	{
		const bool bHeldOn = Abilities[BufferedIndex].Kind == ESwordAbilityKind::Hold && HeldIndex == BufferedIndex;
		if (CanStart(BufferedIndex))
		{
			Start(BufferedIndex);
		}
		else if (!bHeldOn && Now() - BufferedAt > BufferTime)
		{
			BufferedIndex = INDEX_NONE;
		}
	}

	// Jumps: a sideways jump and the second jump get their own animation; a plain first jump is
	// the animation blueprint's.
	UAnimMontage* Current = Anim->GetCurrentActiveMontage();
	const int32 JumpCount = Character->JumpCurrentCount;
	if (JumpCount > LastJumpCount && !Abilities.IsValidIndex(ActiveIndex) && (!Current || IsJumpMontage(Current)))
	{
		const FVector Wish = Character->GetLastMovementInputVector().GetSafeNormal2D();
		const float Side = FVector::DotProduct(Wish, Character->GetActorRightVector());
		UAnimMontage* Jump = Side < -0.6f ? JumpLeftMontage : Side > 0.6f ? JumpRightMontage : nullptr;
		if (!Jump && JumpCount >= 2)
		{
			Jump = DoubleJumpMontage;
		}
		if (Jump)
		{
			Anim->Montage_Play(Jump, 1.f);
		}
	}
	else if (IsJumpMontage(Current) && Character->GetCharacterMovement() && !Character->GetCharacterMovement()->IsFalling())
	{
		// Landed before the jump animation finished.
		Anim->Montage_Stop(0.15f, Current);
	}
	LastJumpCount = JumpCount;
}
