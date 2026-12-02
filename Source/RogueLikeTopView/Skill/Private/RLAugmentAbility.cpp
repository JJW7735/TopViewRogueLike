#include "RLAugmentAbility.h"
#include "RLCharacter.h"
#include "RLStatComponent.h"
#include "RLHealthComponent.h"
#include "RLGroundAreaEffect.h"
#include "RLGameplayTags.h"
#include "AbilitySystemComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SceneComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Particles/ParticleSystem.h"
#include "Kismet/GameplayStatics.h"
#include "EngineUtils.h"
#include "TimerManager.h"
#include "Engine/World.h"

URLAugmentAbility::URLAugmentAbility()
{
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::LocalOnly;
}

void URLAugmentAbility::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	const FGameplayAbilitySpec* Spec = GetCurrentAbilitySpec();
	BoundSkillData = Spec ? Cast<URLSkillData>(Spec->SourceObject.Get()) : nullptr;
	OwnerCharacter = ActorInfo ? Cast<ARLCharacter>(ActorInfo->AvatarActor.Get()) : nullptr;
	if (Spec)
	{
		BoundSlot = static_cast<ESkillSlot>(Spec->InputID);
	}

	UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo();
	if (!ASC || !BoundSkillData || !OwnerCharacter)
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	SubscribedEventTags.Reset();
	SubscribedEventTags.AddTag(RLGameplayTags::Skill_Event_Cast);
	SubscribedEventTags.AddTag(RLGameplayTags::Skill_Event_Hit);
	SubscribedEventTags.AddTag(RLGameplayTags::Skill_Event_DashEnd);
	SubscribedEventTags.AddTag(RLGameplayTags::Skill_Event_ProjectileHit);

	EventDelegateHandle = ASC->AddGameplayEventTagContainerDelegate(
		SubscribedEventTags,
		FGameplayEventTagMulticastDelegate::FDelegate::CreateUObject(this, &URLAugmentAbility::HandleSkillGameplayEvent));
}

void URLAugmentAbility::EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
	if (UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo())
	{
		if (EventDelegateHandle.IsValid())
		{
			ASC->RemoveGameplayEventTagContainerDelegate(SubscribedEventTags, EventDelegateHandle);
			EventDelegateHandle.Reset();
		}
	}

	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

void URLAugmentAbility::HandleSkillGameplayEvent(FGameplayTag EventTag, const FGameplayEventData* Payload)
{
	if (!Payload || !BoundSkillData || !OwnerCharacter)
	{
		return;
	}

	// ★ 시전자의 모든 스킬 이벤트가 들어오므로, 반드시 자기 슬롯의 스킬 DA 복사본인지 확인합니다.
	if (Payload->OptionalObject.Get() != BoundSkillData.Get())
	{
		return;
	}

	AActor* TargetActor = const_cast<AActor*>(Payload->Target.Get());
	FVector EventLocation = OwnerCharacter->GetActorLocation();

	if (Payload->TargetData.Num() > 0)
	{
		if (const FHitResult* HitResult = Payload->TargetData.Get(0)->GetHitResult())
		{
			if (!HitResult->ImpactPoint.IsZero())
			{
				EventLocation = HitResult->ImpactPoint;
			}
			else if (!HitResult->Location.IsZero())
			{
				EventLocation = HitResult->Location;
			}
		}
	}
	else if (TargetActor)
	{
		EventLocation = TargetActor->GetActorLocation();
	}

	OnSkillEvent(EventTag, EventLocation, TargetActor);
}

FRLDamageData URLAugmentAbility::MakeAugmentDamageData(float BaseDamage, float ADScaling, float APScaling, FGameplayTag Element) const
{
	FRLDamageData DamageData;
	DamageData.BaseDamage = BaseDamage;
	DamageData.KnockbackForce = 0.0f;
	DamageData.HitStopDuration = 0.0f;
	DamageData.Element = Element;
	DamageData.DamageCauser = OwnerCharacter;

	if (const URLStatComponent* Stat = OwnerCharacter ? OwnerCharacter->GetStatComponent() : nullptr)
	{
		const float BonusDamage = (Stat->AttackPower * ADScaling) + (Stat->AbilityPower * APScaling);
		DamageData.BaseDamage = Stat->EvaluateDamage(BaseDamage + BonusDamage, DamageData.bIsCritical);
	}

	return DamageData;
}

// ========================================================
// ARLAugmentFireField: 전용 화염 장판 (실제 화염 VFX + 주기 화염 피해)
// ========================================================
ARLAugmentFireField::ARLAugmentFireField()
{
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void ARLAugmentFireField::BeginPlay()
{
	Super::BeginPlay();

	SetLifeSpan(Duration);

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	// 화염 장판 비주얼 스폰 (기본: NS_Free_Spells_Aura_Fire, 폴백: P_ky_fireStorm)
	UFXSystemAsset* VFXAsset = FieldVFX.Get();
	if (!VFXAsset)
	{
		VFXAsset = LoadObject<UNiagaraSystem>(nullptr, TEXT("/Game/Fab/Free_Spells/VFX_Niagara/NS_Free_Spells_Aura_Fire.NS_Free_Spells_Aura_Fire"));
	}
	if (!VFXAsset)
	{
		VFXAsset = LoadObject<UParticleSystem>(nullptr, TEXT("/Game/Fab/FXVarietyPack/Particles/P_ky_fireStorm.P_ky_fireStorm"));
	}

	const FVector SpawnLoc = GetActorLocation() + FVector(0.0f, 0.0f, 10.0f);
	const float ScaleFactor = FMath::Max(0.5f, FieldRadius / 180.0f);

	if (UNiagaraSystem* NiagaraSys = Cast<UNiagaraSystem>(VFXAsset))
	{
		UNiagaraFunctionLibrary::SpawnSystemAttached(
			NiagaraSys, GetRootComponent(), NAME_None, FVector(0.0f, 0.0f, 10.0f), FRotator::ZeroRotator,
			FVector(ScaleFactor), EAttachLocation::KeepRelativeOffset, true, ENCPoolMethod::None, true);
	}
	else if (UParticleSystem* CascadeSys = Cast<UParticleSystem>(VFXAsset))
	{
		UGameplayStatics::SpawnEmitterAttached(
			CascadeSys, GetRootComponent(), NAME_None, FVector(0.0f, 0.0f, 10.0f), FRotator::ZeroRotator,
			FVector(ScaleFactor), EAttachLocation::KeepRelativeOffset, true);
	}

	// 생성 직후 1회 타격 + TickInterval 간격으로 반복 화염 피해
	OnFieldTick();
	World->GetTimerManager().SetTimer(TickTimerHandle, this, &ARLAugmentFireField::OnFieldTick, TickInterval, true);
}

void ARLAugmentFireField::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(TickTimerHandle);
	}
	Super::EndPlay(EndPlayReason);
}

void ARLAugmentFireField::OnFieldTick()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	const ARLCharacter* InstigatorChar = Cast<ARLCharacter>(GetInstigator());
	const ERLTeam AttackerTeam = InstigatorChar ? InstigatorChar->TeamID : ERLTeam::Player;
	const FVector Origin = GetActorLocation();
	const float RadiusSq = FieldRadius * FieldRadius;

	TArray<ARLCharacter*> Targets;
	for (TActorIterator<ARLCharacter> It(World); It; ++It)
	{
		ARLCharacter* Candidate = *It;
		if (!Candidate || Candidate->TeamID == AttackerTeam)
		{
			continue;
		}
		if (Candidate->GetHealthComponent() && Candidate->GetHealthComponent()->bIsDead)
		{
			continue;
		}
		if (FVector::DistSquared2D(Origin, Candidate->GetActorLocation()) <= RadiusSq)
		{
			Targets.Add(Candidate);
		}
	}

	for (ARLCharacter* Target : Targets)
	{
		if (IsValid(Target) && (!Target->GetHealthComponent() || !Target->GetHealthComponent()->bIsDead))
		{
			Target->ReceiveCustomDamageAtLocation(DamageData, Origin);
		}
	}
}

// ========================================================
// URLGA_Aug_DashFireField: 돌진 끝 위치에 화염 장판 생성
// ========================================================
URLGA_Aug_DashFireField::URLGA_Aug_DashFireField()
{
}

void URLGA_Aug_DashFireField::OnSkillEvent_Implementation(FGameplayTag EventTag, FVector Location, AActor* Target)
{
	if (EventTag != RLGameplayTags::Skill_Event_DashEnd || !OwnerCharacter)
	{
		return;
	}

	UWorld* World = OwnerCharacter->GetWorld();
	if (!World)
	{
		return;
	}

	const FRLDamageData FieldDamage = MakeAugmentDamageData(
		FieldBaseDamage, FieldADScaling, FieldAPScaling, RLGameplayTags::Skill_Element_Fire);

	TSubclassOf<AActor> TargetClass = FireFieldClass;
	if (!TargetClass)
	{
		TargetClass = ARLAugmentFireField::StaticClass();
	}

	// 바닥 높이로 보정 (캐릭터 중심이 아닌 발밑에 장판 스폰)
	FVector GroundLocation = Location;
	if (const UCapsuleComponent* Capsule = OwnerCharacter->GetCapsuleComponent())
	{
		GroundLocation.Z -= Capsule->GetScaledCapsuleHalfHeight();
	}

	FActorSpawnParameters SpawnParams;
	SpawnParams.Owner = OwnerCharacter;
	SpawnParams.Instigator = OwnerCharacter;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	if (AActor* Spawned = World->SpawnActorDeferred<AActor>(TargetClass, FTransform(FRotator::ZeroRotator, GroundLocation), OwnerCharacter, OwnerCharacter, ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
	{
		if (ARLGroundAreaEffect* GroundEffect = Cast<ARLGroundAreaEffect>(Spawned))
		{
			GroundEffect->DamageData = FieldDamage;
			// SourceSkill은 비워두어 장판 틱이 스킬 이벤트를 무한 재발동하지 않도록 함
			GroundEffect->SourceSkill = nullptr;
		}
		if (ARLAugmentFireField* FireField = Cast<ARLAugmentFireField>(Spawned))
		{
			FireField->FieldRadius = FieldRadius;
			FireField->Duration = FieldDuration;
		}
		UGameplayStatics::FinishSpawningActor(Spawned, FTransform(FRotator::ZeroRotator, GroundLocation));
	}
}

// ========================================================
// URLGA_Aug_ProjectileBurst: 투사체 적중 지점 폭발 + 폭발 VFX
// ========================================================
URLGA_Aug_ProjectileBurst::URLGA_Aug_ProjectileBurst()
{
}

void URLGA_Aug_ProjectileBurst::OnSkillEvent_Implementation(FGameplayTag EventTag, FVector Location, AActor* Target)
{
	if (EventTag != RLGameplayTags::Skill_Event_ProjectileHit || !OwnerCharacter)
	{
		return;
	}

	if (UWorld* World = OwnerCharacter->GetWorld())
	{
		UFXSystemAsset* VFXAsset = BurstVFX.Get();
		if (!VFXAsset)
		{
			VFXAsset = LoadObject<UNiagaraSystem>(nullptr, TEXT("/Game/Fab/Free_Spells/VFX_Niagara/NS_Free_Spells_Explosion.NS_Free_Spells_Explosion"));
		}
		if (!VFXAsset)
		{
			VFXAsset = LoadObject<UParticleSystem>(nullptr, TEXT("/Game/Fab/FXVarietyPack/Particles/P_ky_explosion.P_ky_explosion"));
		}

		if (UNiagaraSystem* NiagaraSys = Cast<UNiagaraSystem>(VFXAsset))
		{
			UNiagaraFunctionLibrary::SpawnSystemAtLocation(World, NiagaraSys, Location, FRotator::ZeroRotator, FVector(1.0f), true, true);
		}
		else if (UParticleSystem* CascadeSys = Cast<UParticleSystem>(VFXAsset))
		{
			UGameplayStatics::SpawnEmitterAtLocation(World, CascadeSys, FTransform(FRotator::ZeroRotator, Location, FVector(1.0f)), true);
		}
	}

	// 폭발 피해는 Element를 비워 2차 연쇄/무한 루프 방지
	const FRLDamageData BurstDamage = MakeAugmentDamageData(
		BurstBaseDamage, BurstADScaling, BurstAPScaling, FGameplayTag());

	OwnerCharacter->CreateLocationHitbox(Location, BurstRadius, BurstDamage, false);
}
