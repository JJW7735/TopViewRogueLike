// Fill out your copyright notice in the Description page of Project Settings.

#include "RLProjectile.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "RLCharacter.h"
#include "RLHealthComponent.h"
#include "RLCombatFeedbackSubsystem.h"
#include "RLGameplayAbility_Skill.h"
#include "RLGameplayTags.h"
#include "Kismet/KismetSystemLibrary.h"
#include "DrawDebugHelpers.h"

ARLProjectile::ARLProjectile()
{
	PrimaryActorTick.bCanEverTick = false;

	CollisionComp = CreateDefaultSubobject<USphereComponent>(TEXT("CollisionComp"));
	CollisionComp->InitSphereRadius(20.f);
	CollisionComp->SetCollisionProfileName(TEXT("RLProjectile"));
	CollisionComp->OnComponentBeginOverlap.AddDynamic(this, &ARLProjectile::OnHit);
	RootComponent = CollisionComp;

	MeshComp = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("MeshComp"));
	MeshComp->SetupAttachment(RootComponent);
	MeshComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	MeshComp->SetGenerateOverlapEvents(false);

	MovementComp = CreateDefaultSubobject<UProjectileMovementComponent>(TEXT("MovementComp"));
	MovementComp->UpdatedComponent = CollisionComp;
	MovementComp->InitialSpeed = 1500.f;
	MovementComp->MaxSpeed = 1500.f;
	MovementComp->ProjectileGravityScale = 0.f;
	MovementComp->bRotationFollowsVelocity = true;

	InitialLifeSpan = 3.0f;
}

void ARLProjectile::BeginPlay()
{
	Super::BeginPlay();
	SetLifeSpan(MaxLifeTime);

	// ★ 시체(래그돌)·이펙트 액터의 물리 바디(PhysicsBody 등)는 RLProjectile 채널을 기본값 Block으로 받아서
	//   투사체가 공중에 멈춥니다. BP가 Custom 프로필로 덮어써도 적용되도록 런타임에 무시로 고정합니다.
	CollisionComp->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Ignore);
	CollisionComp->SetCollisionResponseToChannel(ECC_Vehicle, ECR_Ignore);
	CollisionComp->SetCollisionResponseToChannel(ECC_Destructible, ECR_Ignore);

	if (GetInstigator())
	{
		CollisionComp->IgnoreActorWhenMoving(GetInstigator(), true);
	}
}

void ARLProjectile::OnHit(UPrimitiveComponent* OverlappedComp, AActor* OtherActor,
	UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep,
	const FHitResult& SweepResult)
{
	// ★ 이미 이 발이 터지기로 확정됐으면, 같은 프레임에 뒤늦게 들어오는 다른 액터의
	// BeginOverlap 이벤트는 전부 무시합니다 (Destroy()가 즉시 이후 이벤트를 막아주지 않기 때문).
	if (bHasExploded)
	{
		return;
	}

	if (!OtherActor || OtherActor == this || OtherActor == GetInstigator())
	{
		return;
	}

	ARLCharacter* HitCharacter = Cast<ARLCharacter>(OtherActor);
	if (!HitCharacter)
	{
		return;
	}

	// ★ 사망 페이드 중인 시체는 메시가 아직 투사체와 오버랩되므로, 여기서 걸러야 시체에 막혀 터지지 않고 관통합니다.
	if (const URLHealthComponent* HitHealth = HitCharacter->GetHealthComponent(); HitHealth && HitHealth->bIsDead)
	{
		return;
	}

	// 관통 시 이미 맞힌 적의 다른 컴포넌트(캡슐/메시)에 재오버랩되는 중복 타격 방지
	if (HitActors.Contains(HitCharacter))
	{
		return;
	}

	// ★ 같은 팀이면 아예 "맞은 것"으로 치지 않고 그냥 관통시킵니다.
	// (ReceiveCustomDamage 안에서도 같은 팀이면 데미지를 무시하지만, 그것만으로는 부족합니다 -
	//  여기서 return을 안 하면 아래 CurrentHitCount가 올라가고 MaxPierceCount에 도달해 Destroy()가
	//  호출되어서, 데미지는 안 들어가더라도 투사체가 아군 몸에 닿는 순간 사라져버립니다.)
	if (ARLCharacter* InstigatorCharacter = Cast<ARLCharacter>(GetInstigator()))
	{
		if (InstigatorCharacter->TeamID == HitCharacter->TeamID)
		{
			return;
		}
	}

	HitActors.Add(HitCharacter);

	FRLDamageData FinalDamageData = DamageData;
	FinalDamageData.DamageCauser = GetInstigator();

	if (URLCombatFeedbackSubsystem* FeedbackSub = URLCombatFeedbackSubsystem::Get(this))
	{
		AActor* AttackerActor = GetInstigator() ? static_cast<AActor*>(GetInstigator()) : static_cast<AActor*>(this);
		FeedbackSub->PushDamageContext(AttackerActor, FinalDamageData, SourceSkill);
	}

	HitCharacter->ReceiveCustomDamage(FinalDamageData, SweepResult);

	const FVector HitLoc = !SweepResult.ImpactPoint.IsZero() ? FVector(SweepResult.ImpactPoint) : HitCharacter->GetActorLocation();

	// ★ 스킬 이벤트: 투사체 적중 (투사체는 GA가 아닌 액터라 여기서 직접 시전자에게 이벤트 송신)
	if (SourceSkill && GetInstigator())
	{
		URLGameplayAbility_Skill::SendSkillEvent(GetInstigator(), RLGameplayTags::Skill_Event_ProjectileHit, SourceSkill, HitLoc, HitCharacter);
	}

	CurrentHitCount++;
	if (CurrentHitCount >= MaxPierceCount)
	{
		// ★ 파괴가 확정되는 이 시점에 플래그를 먼저 세워서, 스플래시 처리 중이나 그 직후에
		// 같은 프레임에서 들어올 수 있는 다른 오버랩 이벤트를 확실히 차단합니다.
		bHasExploded = true;

		if (bSplashDamage)
		{
			ApplySplashDamage(HitCharacter, HitLoc);
		}

		Destroy();
	}
}

void ARLProjectile::ApplySplashDamage(AActor* DirectHitActor, const FVector& Origin)
{
	TArray<AActor*> OverlappedActors;
	TArray<TEnumAsByte<EObjectTypeQuery>> ObjectTypes;
	ObjectTypes.Add(UEngineTypes::ConvertToObjectType(ECC_Pawn));

	TArray<AActor*> ActorsToIgnore;
	ActorsToIgnore.Add(DirectHitActor); // 직격 대상은 이미 데미지를 받았으니 중복 제외
	if (GetInstigator())
	{
		ActorsToIgnore.Add(GetInstigator()); // 캐스터 본인 제외
	}

	UKismetSystemLibrary::SphereOverlapActors(
		this,
		Origin,
		SplashRadius,
		ObjectTypes,
		ARLCharacter::StaticClass(),
		ActorsToIgnore,
		OverlappedActors
	);

	// ★ 디버그 시각화: 폭발 반경(주황색, 2초)과, 실제로 스플래시에 걸린 대상 위치(초록색 점)를 그려줍니다.
	// 눈으로 "반경이 어디까지인지"와 "누가 실제로 판정에 걸렸는지"를 바로 확인할 수 있습니다.
	if (bDrawSplashDebug)
	{
		DrawDebugSphere(GetWorld(), Origin, SplashRadius, 24, FColor::Orange, false, 2.0f, 0, 2.0f);
		for (AActor* DebugActor : OverlappedActors)
		{
			if (DebugActor)
			{
				DrawDebugSphere(GetWorld(), DebugActor->GetActorLocation(), 30.0f, 12, FColor::Green, false, 2.0f, 0, 3.0f);
			}
		}
		// 직격 대상도 빨간 점으로 같이 표시
		if (DirectHitActor)
		{
			DrawDebugSphere(GetWorld(), DirectHitActor->GetActorLocation(), 30.0f, 12, FColor::Red, false, 2.0f, 0, 3.0f);
		}
	}

	FRLDamageData SplashDamageData = DamageData;
	SplashDamageData.DamageCauser = GetInstigator();
	SplashDamageData.BaseDamage *= SplashDamageMultiplier;

	// 폭발 중심(Origin) 기준으로 넉백 방향이 계산되도록 ImpactPoint를 채워줍니다
	// (ARLCharacter::ReceiveCustomDamage가 HitInfo.ImpactPoint로 넉백 방향을 계산하기 때문)
	FHitResult SplashHit;
	SplashHit.ImpactPoint = Origin;

	URLCombatFeedbackSubsystem* FeedbackSub = URLCombatFeedbackSubsystem::Get(this);
	AActor* AttackerActor = GetInstigator() ? static_cast<AActor*>(GetInstigator()) : static_cast<AActor*>(this);

	for (AActor* SplashTarget : OverlappedActors)
	{
		if (ARLCharacter* SplashCharacter = Cast<ARLCharacter>(SplashTarget))
		{
			if (FeedbackSub)
			{
				FeedbackSub->PushDamageContext(AttackerActor, SplashDamageData, SourceSkill);
			}
			SplashCharacter->ReceiveCustomDamage(SplashDamageData, SplashHit);
		}
	}
}
