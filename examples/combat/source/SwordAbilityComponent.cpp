#include "SwordAbilityComponent.h"

#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "InputAction.h"
#include "SwordComboLibrary.h"

USwordAbilityComponent::USwordAbilityComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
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
	ActiveIndex = INDEX_NONE;
	if (Character)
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
	const UAnimMontage* Montage = Abilities[ActiveIndex].Montage;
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
	return Abilities.IsValidIndex(ActiveIndex) && Abilities[ActiveIndex].Kind != ESwordAbilityKind::Hold && !ActiveInCancelWindow();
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
	if (!Ability.Montage || Now() < CooldownEnd[Index])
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
			Anim->Montage_Stop(0.15f, Abilities[ActiveIndex].Montage);
		}
		FinishActive(true);
	}

	if (Ability.Kind == ESwordAbilityKind::Dash)
	{
		// Toward the direction being pushed, or straight ahead when no key is down.
		const FVector Wish = Character->GetLastMovementInputVector();
		if (!Wish.IsNearlyZero(0.01))
		{
			Character->SetActorRotation(FRotator(0.f, Wish.Rotation().Yaw, 0.f));
		}
	}

	if (Anim->Montage_Play(Ability.Montage, 1.f) <= 0.f)
	{
		return;
	}
	if (Ability.Kind == ESwordAbilityKind::Hold && Ability.Montage->CompositeSections.Num() > 0)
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

	// Has the active ability's animation ended, or been replaced by something else?
	if (Abilities.IsValidIndex(ActiveIndex) && !Anim->Montage_IsActive(Abilities[ActiveIndex].Montage))
	{
		FinishActive(Anim->GetCurrentActiveMontage() != nullptr);
	}

	if (Abilities.IsValidIndex(ActiveIndex))
	{
		const FSwordAbility& Ability = Abilities[ActiveIndex];
		UAnimMontage* Montage = Ability.Montage;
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
			Anim->Montage_Stop(Character->bPressedJump ? 0.12f : 0.25f, Montage);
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

	// Walking speed: slow under a hold, strafe speed when not heading forward, else the run speed.
	if (UCharacterMovementComponent* Movement = Character->GetCharacterMovement())
	{
		float Speed = BaseWalkSpeed;
		const FVector Wish = Character->GetPendingMovementInputVector().GetSafeNormal2D();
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
