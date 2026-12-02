# JJW
> 최종 갱신: 2026-12-02

## 스킬 증강 + 속성 시스템 제작 가이드 (팀원 제작용, 2026-12-02 설계 확정 / 미구현)
> 판마다 빌드가 달라지게 하려는 시스템. 지금 보상(카드·유물·축복·메타)은 전부 고정 스탯이라 매 판 감각이 같음 → **스킬 자체를 바꾸는 증강**과 **화염/냉기/번개 속성**을 추가.
> 아래는 2026-11-30 회의에서 확정한 결정 + 실제 코드에서 확인한 연결 지점. 줄 번호는 2026-12-02 main(25075ff7) 기준이라 조금 밀려 있을 수 있음.

### 1. 확정된 규칙
| 항목 | 결정 |
|---|---|
| 획득 시점 | **런 시작 시 1개** + **보스/중간보스 상자마다 1개** (지금 맵 기준 1-B 보스, 2-3 중간보스 → 한 판 3개). 보스가 늘면 개수도 늘어남 |
| 슬롯 | **슬롯(LMB/Q/W/E/R)당 증강 1개**, 중첩 없음. 증강 붙은 슬롯은 다음 선택지에서 빠짐 |
| 증강 대상 판정 | **태그 기반**. 증강 하나가 태그만 맞으면 모든 캐릭터 스킬에 붙음 (예: 돌진 태그 → 블레이드/디스트로이어 돌진 둘 다) |
| 태그 역할 | 스킬 태그(돌진·차징 등)는 **"붙일 수 있나" 판정에만** 씀. 뽑기 가중치와 무관 (돌진 태그 있다고 돌진 증강이 더 잘 나오는 거 아님) |
| 뽑기 가중치 | 증강 DA의 `SelectionWeight`만 사용 |
| 속성 | 화염 / 냉기 / 번개 3종 |
| 선택 UI | 기존 보상 3지선다 UI(`WBP_RewardSelect`) 재사용, 증강 카드는 테두리 색만 구분 |
| 붙일 증강이 없을 때 | 보스 상자는 일반 보상 카드로 대체 |
| 이번에 안 하는 것 | 증강 중첩/상위 증강, 증강 버리기·영혼 환급(보스 늘면 추가 예정), 테마 태그(AD/AP/속성) 가중치, 리롤/스킵, 저주 보상 |

### 2. 구조 (방식)
```
URLAugmentData (새 DataAsset)            ← 증강 하나 = DA 하나 (+필요하면 BP 하나)
 ├─ 조건: RequiredSkillTags / BlockedSkillTags / AllowedCharacters
 ├─ 값 덮어쓰기: CastType, Cooldown×, Damage×, AD/AP 계수 ±, 속성, MinChargeTime ...
 └─ 추가 효과: EffectAbility (URLAugmentAbility 파생 BP, 선택)

URLSkillComponent::ApplyAugment(Slot, Augment)
 1. 슬롯의 "원본" 스킬 DA를 DuplicateObject로 복사
 2. 복사본에 증강 값 덮어쓰기 → EquipSkill(Slot, 복사본)  ← 기존 GA가 그대로 읽음
 3. EffectAbility 있으면 GA 부여 (대상 슬롯 전달)
 * 원본 DA는 절대 수정하지 않음 (에셋이 바뀌어 버림)
```
- **증강 두 종류**
  - **값 변경형** (C++/BP 작업 없이 DA만): 차징 없이 즉시 발사, AD→AP 계수 전환, 쿨타임 감소, 속성 부여
  - **추가 효과형** (BP 하나 추가): 돌진 끝 위치에 장판, 투사체 적중 시 폭발 → 스킬 이벤트를 받아서 효과 실행
- **스킬 이벤트** (GameplayEvent, 시전자에게 보냄. `OptionalObject` = 스킬 DA 복사본)
  - `Skill.Event.Cast` 시전 시작 / `Skill.Event.Hit` 적중 / `Skill.Event.DashEnd` 돌진 끝 / `Skill.Event.ProjectileHit` 투사체 적중
  - `URLAugmentAbility` BP는 `OnSkillEvent(Tag, Location, Target)`만 구현. 자기 슬롯 스킬의 이벤트에만 반응
- **스킬 태그**
  - 동작 태그 `Skill.Type.*`는 `CastType`에서 **자동 생성** (`GetEffectiveSkillTags()`) → DA마다 손으로 안 달아도 됨
  - 사람이 다는 건 속성 태그 `Skill.Element.Fire/Ice/Lightning` 정도. 슬롯 태그 `Skill.Slot.*`로 "평타 제외" 같은 조건 가능
- **속성**: `FRLDamageData`에 `Element` 태그 추가 → `ARLCharacter::ReceiveCustomDamage`(모든 피해가 지나는 곳)에서 피격자의 속성 컴포넌트(`URLElementStatusComponent`)가 처리
  | 속성 | 효과 (시작값, PIE에서 튜닝) |
  |---|---|
  | 화염 | 화상 스택(지속 피해, 갱신). 5스택 → 주변 폭발 후 스택 0 |
  | 냉기 | 둔화 스택(이속 −10%/스택, `ApplyRemovableStatBonuses`). 5스택 → 빙결 1.5초. **보스는 빙결 면역(둔화만)** |
  | 번개 | 근처 적 2명에게 50% 연쇄 피해. **연쇄 피해는 Element를 비워서 재연쇄 없음** |
  - 폭발/틱/연쇄 피해는 모두 Element 비운 피해로 보내야 무한 루프 안 남
- **선택지 뽑기** `URLRewardSubsystem::RollAugments(Character, 3)`: (증강 없는 슬롯 × 조건 통과 증강) 중 이번 판에 안 고른 것, 서로 다른 3개
  - `FRLRewardData`에 `Augment`, `AugmentSlot` 필드 추가 → `ApplyReward`에서 증강이면 `ApplyAugment` 호출 → 획득 목록(인벤토리 버프 탭)/세이브에 자동으로 남음
- **세이브**: 장착 스킬은 **복사본이 아니라 원본 DA 경로**로 저장 + `{슬롯, 증강 경로}` 목록 저장 → 이어하기 때 원본 장착 후 증강 재적용 (두 번 적용 금지)

### 3. 만드는 순서 (단계마다 커밋)
| # | 작업 | 확인 |
|---|---|---|
| 1 | 네이티브 태그(`Skill.Type/Slot/Element/Event.*`) + `URLSkillData::SkillTags`/`GetEffectiveSkillTags()` + `FRLDamageData::Element` | 빌드 |
| 2 | 속성 컴포넌트 + `ReceiveCustomDamage` 연결 + 피격 이펙트 색을 Element 태그로 판정 | PIE: 5스택 폭발/빙결/연쇄 2명, 보스 빙결 안 됨 |
| 3 | `URLAugmentData`, `URLAugmentAbility`, `ApplyAugment`, 스킬 이벤트 송신 | PIE: 증강 스킬의 쿨타임 UI·아이콘·콤보 정상, 원본 DA 안 바뀜 |
| 4 | `RollAugments` + 보상 카드 연결 + 보스 상자 `bGrantsAugments` + 새 런 시작 시 선택창 | PIE: 1-1 새 런 선택창, 1-B 상자 증강, 이어하기 땐 선택창 안 뜸 |
| 5 | 세이브/복원 | PIE: 증강 후 저장 → 재시작 이어하기 / 포탈 이동 후 유지, 쿨타임 배율 한 번만 |
| 6 | 첫 증강 10종 + 효과 BP 2개 + 카드 테두리 | PIE 체감·밸런스 |
- 매 단계: 에디터 끄고 Rebuild → PIE 확인. **헤더 고치면 라이브 코딩 금지** (위 몬스터 가이드 7번과 같은 이유)

### 4. 첫 증강 10종 (검증용)
| DA | 조건 | 내용 |
|---|---|---|
| `DA_Aug_Element_Fire` / `_Ice` / `_Lightning` | 평타 제외(`Blocked: Skill.Slot.LMB`) | 스킬에 속성 부여 |
| `DA_Aug_InstantCharge` | `Skill.Type.Charge` | 차징 없이 즉시 발사 (MinChargeTime 0) |
| `DA_Aug_DashFireField` + `GA_Aug_DashFireField` | `Skill.Type.Dash` (ChargeDash는 별도 DA) | 돌진 끝 위치에 화염 장판 (`ARLGroundAreaEffect` 재사용) |
| `DA_Aug_ProjectileBurst` + `GA_Aug_ProjectileBurst` | `Skill.Type.Projectile` | 투사체 적중 지점 폭발 |
| `DA_Aug_ToAP` / `DA_Aug_ToAD` | 없음 | AD 계수 −0.4 → AP 계수 +0.6 (반대도) — 크로스 빌드 입구 |
| `DA_Aug_QuickCooldown` | 없음 | 쿨타임 ×0.7, 피해 ×0.85 |
- 경로: DA `Content/DataAsset/Augment/`, BP `Content/Blueprint/Augment/`

### 5. 참고할 기존 코드 (연결 지점)
| 무엇 | 위치 |
|---|---|
| 스킬 DA (계수 `ADScaling`/`APScaling` 이미 둘 다 있음) | `Skill/Public/RLSkillData.h` |
| 스킬 장착/GA 부여 | `URLSkillComponent::EquipSkill` (`Skill/Private/RLSkillComponent.cpp:70`) — 캐릭터 BP는 `EquippedSkills` 맵 디폴트로 스킬 지정 |
| 스킬 GA 공통 부모 (이벤트 보낼 곳) | `URLGameplayAbility_Skill` (`Skill/Private/RLGameplayAbility_Skill.cpp`), 돌진 노티파이 `HandleAnimDashNotify`(:250), 피해 계산(:274) |
| 투사체 적중 | `ARLProjectile::OnHit` (`Combat/Private/RLProjectile.cpp`) — 투사체는 GA가 아니라 액터라 **여기서 시전자에게 이벤트를 보내야 함** |
| 모든 피해 수신 | `ARLCharacter::ReceiveCustomDamage` (`Character/Private/RLCharacter.cpp:274`) |
| 속성 이펙트 색 (지금은 애셋 이름에 "fire" 있는지로 추측) | `URLCombatFeedbackSubsystem::ResolveHitVFXAndColor` (`Combat/Private/RLCombatFeedbackSubsystem.cpp:282`) |
| 보상 뽑기/적용/획득 기록 | `URLRewardSubsystem::RollRewards`(:56) / `ApplyReward` / `RecordAcquiredReward` |
| 보상 상자 카드 추첨 | `ARLRewardChest` (`Reward/Private/RLRewardChest.cpp:177`) |
| 보스 상자 스폰 | `RLEnemyCharacter.cpp:316` (보스 판정 `IsBossEnemy()`) |
| 새 런 시작 / 이어하기 분기 | `ARLCharacter::BeginPlay` (`RLCharacter.cpp` ~236-270, `bPendingRunApply`) |
| 런 세이브 구조 / 저장·복원 | `FRLRunSaveData` (`Save/Public/RLSaveGame.h`), `FillRunData`·`ApplyPlayerData` (`Save/Private/RLSaveSubsystem.cpp` ~1010, ~1150) |
| 상자 저장(이어하기 복원) | `FRLUnopenedChestSaveData` — 증강 상자 여부(`bGrantsAugments`)도 같이 저장해야 함 |

### 6. 주의점
- **원본 스킬 DA를 직접 수정하지 말 것.** 런타임에 바꾸면 에디터 에셋까지 바뀐 채로 남을 수 있음 → 항상 `DuplicateObject` 복사본
- 복사본은 UPROPERTY로 들고 있어야 GC 안 됨 (위 GAS 주의점의 런타임 `NewObject` 아이템 문제와 같음)
- 증강 GA는 같은 시전자의 **모든 스킬 이벤트**를 받으므로 `OptionalObject`가 자기 슬롯 스킬인지 꼭 확인
- 속성 2차 피해(화상 틱, 폭발, 연쇄)는 Element 비워서 보내기 (재발동/무한 루프 방지)
- 냉기 빙결은 기존 스턴 경로 재사용, 보스는 제외 (패턴/몽타주 꼬임 방지)
- **미확인**: 디스트로이어·소서리스 스킬 DA의 CastType 구성 → 캐릭터별로 붙을 수 있는 증강이 6개 이상인지 6단계 전에 확인. 부족하면 선택지가 3장보다 적게 뜸
- 크로스 빌드 체감: 지금 AD 캐릭터 스킬은 `APScaling = 0`일 가능성이 높음(미확인) → AP 카드가 효과 없음. `DA_Aug_ToAP`가 이걸 여는 역할

## 몬스터 제작 가이드 (일반 몬스터 추가 작업용 — 팀원/AI 참고)
> 2026-11-01 기준 실제 에셋/코드에서 확인한 값. 보스 작업(JJW)과 겹치지 않게 **일반 몬스터는 아래 구조만 따르면 C++ 수정 없이** 추가 가능.

### 1. 클래스 계층
```
ACharacter
 └─ ARLCharacter (C++)          체력/스탯/GAS, 데미지 수신(ReceiveCustomDamage), 판정 함수(Create*Hitbox), 예고 데칼
     └─ ARLEnemyCharacter (C++)  보상/드롭, 분노, 사망 페이드, 공격 패턴 진입점(BeginAttackPattern), 보스 기믹
         └─ BP_EnemyBase          패턴 선택 로직(PatternDataAsset, TrySelectPattern 등) ← BT가 이 BP로 캐스트함
             ├─ BP_Enemy_Ranged   일반 원거리 몬스터
             ├─ BP_Boss (세바로그) └─ BP_Boss_2 (카이메라)
             └─ (새 일반 몬스터는 여기 자식으로)
```
- **새 몬스터는 반드시 `BP_EnemyBase`의 자식 BP로** 만들 것. `BTT_SelectPattern`/`BTT_Attack`이 폰을 `BP_EnemyBase`로 캐스트하므로 다른 부모면 공격이 전부 안 됨.
- 경로: BP `/Game/EnemyAI/Blueprint/Enemy_Character/`, DA `/Game/DataAsset/Enemy/`, 몽타주 `/Game/Animation/AM/`

### 2. 새 일반 몬스터 만드는 순서
1. `BP_EnemyBase` 우클릭 → 자식 블루프린트 생성 (`BP_Enemy_이름`)
2. 클래스 디폴트 설정
   | 항목 | 일반 몬스터 기본값 | 비고 |
   |---|---|---|
   | AIControllerClass | `AIC_Enemy` | 보스만 `AIC_Boss` |
   | PatternDataAsset | 새 DA (`DA_Enemy_이름`) | 아래 3번 |
   | Mesh / AnimClass | `SKM_Manny` / `ABP_EnemyBase` (기존 몬스터) | 다른 메시면 그 스켈레톤용 AnimBP 필요 |
   | Mesh 위치/회전 | Z -90, Yaw -90 | 캡슐 반높이 88 / 반지름 34 기준 |
   | DeathMontage | `AM_Enemy_Death` | |
   | TeamID | Enemy (기본값) | |
   | bIsBoss / bIsElite / bImmuneToStagger | false | 엘리트·면역이면 경직 안 받음(슈퍼아머) |
   | ExpReward / SoulReward / ItemDropChance / Min·MaxGoldDrop | 30 / 2 / 0.35 / 5·20 | 보상 |
   | DisplayName | 몬스터 이름 | |
3. 패턴 DataAsset 생성: 기존 `DA_EnemyBase` 복제 → `Patterns` 배열 수정 (클래스 `URLMonsterPatternDataAsset`)
4. 공격 몽타주 만들기 (아래 5번 규칙 필수)
5. 레벨/아레나에 배치: `ARLArenaManager`의 Waves → `FRLMonsterSpawnEntry`(EnemyClass, Count, SpecificSpawnPointIndex)에 추가

### 3. 패턴 데이터 (`FRLMonsterPatternData`, `Core/Public/RLTypes.h`)
일반 몬스터가 주로 쓰는 항목만 정리 (도끼/도약/균열 관련 항목은 보스 전용이라 무시).
| 항목 | 의미 |
|---|---|
| PatternID | 패턴 이름. **쿨타임이 이 이름 기준**이라 패턴마다 고유하게 |
| AttackMontage | 공격 몽타주 |
| AttackRange | 이 거리 안이어야 패턴 선택됨 |
| Cooldown / SelectionWeight | 재사용 대기(초) / 랜덤 선택 가중치 |
| DamageData | BaseDamage, KnockbackForce, HitStopDuration, bTrueDamage(방어 무시), LifestealRatio(흡혈 0~1) |
| AttackShape | 판정 형태 (아래 표) |
| bUseIndicator / IndicatorDecalMaterial | 예고 데칼 사용 여부 / 머티리얼 |
| IndicatorDecalSize | **판정 크기 겸 데칼 크기** (형태별 의미 아래 표) |
| IndicatorLeadTime | 타격 몇 초 전부터 데칼 표시 |
| SectorSafeZoneAngle / SectorInnerSafeRadius | 부채꼴: 뒤쪽 안전 각도 / 안쪽 안전 반경 |
| HitRangeScales / HitWidthScales | 연타의 N번째 타격 범위 배율 (예: [1, 1.2, 1.5]) |
| AttackChaseSpeed / AttackChaseStopDistance | 공격하면서 앞으로 전진하는 속도 / 멈추는 거리 |
| bIsRangedAttack / ProjectileClass / ProjectileSpeed / ProjectileSpawnForwardOffset | 투사체 패턴 (기본 투사체 `BP_RLProjectile_Base`) |
| bSummonsMinions / SummonClass / SummonCount / SummonRadius | 잔몹 소환 (`Notify_Summon`) |
| bMirrorAnimation | 몽타주 좌우 반전 (카이메라 AnimBP에만 Mirror 노드 있음 → 일반 몬스터 ABP엔 없음) |

**AttackShape별 동작** (`BTT_Attack`이 분기 — BP 배선은 건드리지 말 것)
| AttackShape | 판정 | IndicatorDecalSize 의미 | 몽타주 노티파이 |
|---|---|---|---|
| Box | 정면 직사각형 | X = 앞 길이 절반(=중심까지 거리), Y = 좌우 폭 절반 | `Notify_Hit` (연타면 여러 개, `Notify_Hit`로 시작하는 이름 모두 인식) |
| Sector | 자기 중심 원/부채꼴 | Y = 반지름 | `Notify_Hit` |
| Location | 플레이어 위치 추적 원 → 타격 0.5초 전 고정 | Y = 반지름 | `Notify_Hit` |
| Projectile | 정면 투사체 (bIsRangedAttack도 true) | 사용 안 함 | `Notify_Hit` |
| Dash | 정면 돌진, 몸통 충돌 판정 | X×2 = 돌진 거리, Y = 폭 | `Notify_DashStart` |
| AxeLeap / AxeReturn / AxeDoubleReturn | 보스2 전용 | — | — |
- 그 밖의 노티파이: `Notify_AttackEnd`(그 시점에 공격 종료 처리), `Notify_Summon`(소환), `Notify_JumpLaunch` / `Notify_LandImpact`(기존 일반 몬스터 점프 공격 `AM_Enemy_JumpSmash`용 — BP_EnemyBase의 `ReceivedNotify_SpawnTargetDecal` / `ReceivedNotify_LandImpact` 이벤트로 연결됨)
- 참고 예시 DA: `DA_EnemyBase`(근접 BasicAttack + JumpAttack), `DA_Enemy_Ranged`(투사체 Throw)

### 4. 예고 데칼 머티리얼 (`/Game/Effect/Material/`)
| 머티리얼 | 용도 |
|---|---|
| `M_Square_Red` | Box / Dash 직사각형 |
| `M_Indicator_Red` | Location / Sector 원형 |
| `M_Sector_Red` | Sector 부채꼴(안전각 있음) |
| `MI_*_Green` | 보스 균열(카운터) 강화판 전용 — 일반 몬스터는 빨강 사용 |
- 데칼과 판정은 같은 값(IndicatorDecalSize)을 쓰므로 **보이는 범위 = 맞는 범위**. 데칼은 캐릭터 발 위치 기준으로 깔리고, 박스/부채꼴 판정은 바닥~캐릭터 키 높이를 덮음 (2026-10-29 수정, 큰 몬스터도 OK)

### 5. 몽타주 규칙 (가장 자주 터지는 버그)
- **슬롯 이름은 그 몬스터 AnimBP에 있는 슬롯과 같아야 재생됨.** `ABP_EnemyBase`(일반 몬스터) = **DefaultSlot**, 카이메라/세바로그 보스 AnimBP = **FullBody**. 안 맞으면 몽타주가 재생 안 되고 멈춤.
- **노티파이는 반드시 Montage Notify**(Add Notify → Montage Notify, 디테일의 Notify Name에 `Notify_Hit` 등 입력). 스켈레톤 노티파이는 BTT_Attack의 PlayMontage 노드가 이벤트를 못 받음.
- Paragon 에셋의 `_MSA`, `Q_Intro` 등 **Additive 애니메이션은 몽타주에 일반 애니와 같이 못 넣음** → 애니메이션 복제 후 Additive Anim Type = None으로 바꾼 `*_Full` 복제본 사용
- 몽타주 세그먼트 추가/길이 변경은 에디터에서 직접 (MCP로 바꾸면 SequenceLength가 갱신 안 됨)

### 6. AI 흐름
- `AIC_Enemy` → `BT_Enemy` (블랙보드 `BB_Enemy`: TargetActor, IsInAttackRange, TargerAttackRange)
- `BTS_CheckAttackRange`가 거리 체크 → `BTT_SelectPattern`이 DA의 패턴 중 사거리·쿨타임 맞는 것을 가중치 랜덤 선택 → `BTT_Attack`이 몽타주 재생 + 노티파이마다 AttackShape에 맞는 판정 호출
- 데미지는 전부 `ARLCharacter::ReceiveCustomDamage` 한 곳으로 모임 (같은 TeamID끼리는 피해 없음)

### 7. 주의점
- 레벨에 **이미 배치된 몬스터 인스턴스**는 BP 클래스 디폴트를 바꿔도 반영 안 될 수 있음 → 인스턴스 값 확인하거나 재배치
- MCP로 DA `Patterns` 배열 수정 시 "크기 변경 + 기존 원소 변경"을 한 번에 하면 실패 → 원소 추가 후 따로 수정
- C++ 헤더(.h, 주석 포함)를 고쳤으면 **라이브 코딩 금지** → 에디터 끄고 빌드 (구조체가 LIVECODING 타입으로 꼬여서 BP 컴파일 다 깨짐)
- 보스 전용 시스템(도끼 패턴, 영혼의 균열, 미러링, 보호막)은 `IsBossEnemy()`/패턴 플래그로만 동작 → 일반 몬스터는 신경 안 써도 됨

## GAS(Gameplay Ability System) 구조 전환 — 2026-10-17 ~ 10-18 완료, main 머지됨
커스텀 스탯/체력/스킬 시스템을 언리얼 GAS 기반으로 단계적으로 옮김. 브랜치 `feat/gas-migration` → main 머지(98b5596e).

### 뭐가 바뀌었나 (단계별)
| 단계 | 내용 | 커밋 |
|---|---|---|
| 0 | GAS 플러그인/모듈 추가, `GAS/` 폴더 신설, `ARLCharacter`에 ASC 부착 (싱글플레이라 캐릭터가 Owner=Avatar) | fbc0fd0c |
| 1-체력 | `RLHealthComponent`를 GAS Facade로 전환. 피해/회복은 `URLGE_Damage`/`URLGE_Heal`(SetByCaller), 사망은 `State.Dead` 태그 | df0d06af |
| 1-스탯 | `RLStatComponent` 전투 스탯 8종을 AttributeSet으로 이전. 인벤토리/보상/상점/세이브에 흩어져 있던 스탯 switch문을 `AddStatBonus` 하나로 통합 | 0ddb62f3 |
| 2 | 스탯 변경을 지속시간별 GE로 분리: 보상·상점·메타강화=Instant(영구), 패시브 아이템=Infinite(해제 가능), 소울 셰터=Override, 스킬 속도 버프=Duration (기존 이동속도 600 고정 버그도 수정). 세이브는 아이템 효과 뺀 기본값만 저장 | b9b3859d |
| 3 | 데미지 파이프라인을 `URLDamageExecution`(ExecutionCalculation)으로 전환. 대상의 Defense/DamageReduction을 캡처해서 경감. 몬스터 `ApplyDamage` 공격에도 플레이어 방어력이 적용되도록 수정(예전엔 무시됐음) | 7380ffc2, 38d8accb |
| 4 | 스킬 시스템을 CastType별 GameplayAbility 8종으로 전환. 쿨타임=GE, 진행=AbilityTask | 6e002ff4 |
| 5 | 스킬 VFX(차지/릴리즈/버프 오라)를 GameplayCue로 전환 | cf9da869 |

### 전체 구조
```
ARLCharacter
 ├─ URLAbilitySystemComponent (ASC)      ← 실제 값/효과/어빌리티가 전부 여기
 │   ├─ URLAttributeSet                   Health, MaxHealth, AttackPower, AbilityPower,
 │   │                                    CritChance, CritDamageMultiplier, AttackSpeed,
 │   │                                    Defense, DamageReduction, MoveSpeed
 │   │                                    + IncomingDamage(메타 어트리뷰트, 피해 계산용)
 │   ├─ GameplayEffect                     (GAS/RLGameplayEffects)
 │   └─ GameplayAbility                    (Skill/RLSkillAbilities)
 │
 ├─ RLHealthComponent  ─┐
 ├─ RLStatComponent    ─┼─ Facade: 기존 API/델리게이트 그대로 유지, 내부에서 ASC 호출
 └─ RLSkillComponent   ─┘          → UI, BP_EnemyBase, 보스 BTT 등 BP는 수정 없이 동작
```

**GameplayEffect 종류 (`GAS/RLGameplayEffects`)**
- `URLGE_Damage` / `URLGE_Heal` — SetByCaller(`Data.Damage`/`Data.Heal`)로 양 전달
- `URLGE_StatBonus_Instant` — 런 영구 스탯 증가 (보상, 상점, 메타강화)
- `URLGE_StatBonus_Infinite` — 해제 가능한 스탯 (패시브 아이템, 슬롯 기준으로 재적용)
- `URLGE_StatBonus_Duration` / `URLGE_SkillBuff` — 시간제 버프 (버프 스킬, 오라 큐 포함)
- `URLGE_SkillCooldown` — 스킬 쿨타임 (`Data.Cooldown`)
- `URLGE_SoulCrackShield` — 보스 소울 크랙 기믹 보호막

**데미지 흐름**
1. 공격자 쪽: 스킬 시전 시 `CalculateFinalDamage`에서 AD/AP 스케일링 + 치명타 계산
2. `RLHealthComponent::ApplyIncomingDamage` → 공격자 ASC가 대상에게 `URLGE_Damage` 적용
3. `URLDamageExecution`이 대상 Defense/DamageReduction으로 경감 → `IncomingDamage` → Health 감소
4. `State.IgnoreDefense`(대상) 또는 `Data.TrueDamage`면 경감 생략, `State.Invulnerable`이면 무적
5. BP `Event AnyDamage`는 경감 후 값으로 계속 알림 (기존 BP 호환)

**스킬 (`Skill/RLGameplayAbility_Skill`, `Skill/RLSkillAbilities`)**
- 베이스 `URLGameplayAbility_Skill` + CastType별 파생 8종: `Instant`, `Projectile`, `Dash`, `Buff`, `Cast`, `GroundTarget`, `Charge`, `Hold`
- 스킬 DataAsset(`RLSkillData`)은 AbilitySpec의 SourceObject로 넘기고, 슬롯(Q/W/E/R/LMB)은 InputID로 구분
- 차지/홀드 등 진행 중 처리는 `URLAbilityTask_Tick`
- `RLSkillComponent`는 Facade로 남아서 입력 처리, ABP 노티파이(`TriggerActiveSkillHit`, Dash), `OnSkillCooldownChanged`, 세이브 API를 그대로 제공

**GameplayCue (`GAS/RLGameplayCueNotifies`)**
- `URLGameplayCueNotify_SkillBurst`(Static, 1회성) / `ARLGameplayCueNotify_SkillLoop`(Actor, 지속형)
- 큐의 SourceObject(스킬 DA)에 있는 Charge/Release VFX를 띄우는 공용 구조 → 스킬마다 큐 BP를 따로 안 만들어도 됨
- 태그 `GameplayCue.Skill.Release` / `.Charge` / `.Buff`, 에셋은 `Content/GAS/GameplayCues/GC_Skill_*` (`DefaultGame.ini`의 GameplayCueNotifyPaths에 등록)

**네이티브 태그 (`GAS/RLGameplayTags`)**
- `State.*`: Dead, Invulnerable, IgnoreDefense, Stunned, SuperArmor, Casting, Skill.Aiming/Charging/Holding
- `Data.*`: Damage, Heal, Cooldown, Duration, TrueDamage, Stat.(스탯 9종)
- `InputTag.*`: Skill.LMB/Q/W/E/R, Dodge (정의만 해둠, 바인딩은 아직 슬롯 핸들 맵 사용)
- `GameplayCue.Skill.*`: Release, Charge, Buff

### 작업할 때 규칙 / 주의점
- 스탯은 변수에 직접 쓰지 말 것 → `AddStatBonus`(영구) / `ApplyRemovableStatBonuses`(해제 가능) / `IncreaseMaxHealth` / `Heal` 사용
- 컴포넌트의 미러 변수는 BlueprintReadOnly(표시용). BP 클래스 디폴트 값은 컴포넌트 BeginPlay에서 AttributeSet 시작값으로 들어가고, 세이브 복원/메타강화는 그 뒤에 적용됨
- 세이브 복원 순서: 스탯 → 인벤토리 → 체력 (`StatSaveVersion=1`, 아이템 효과는 저장값에 미포함 → 이중 적용 방지)
- 캐릭터 BP에서 스킬을 `SkillComponent.EquippedSkills` 맵 디폴트로 지정 → BeginPlay에서 GiveAbility됨
- C++ 태그 추가는 `RLGameplayTags`에 네이티브 태그로
- 런타임 `NewObject` 아이템은 UPROPERTY 참조 없으면 맵 이동 중 GC되어 세이브 복원 실패 (치트 아이템은 AddToRoot로 해결, `TestGiveTestItems` 반지/장화는 아직 같은 문제)
- 미검증: Cast·Hold 타입 스킬(현재 쓰는 스킬 없음), InputTag 기반 입력 바인딩 미도입

## 완료
- 엔진 5.7.4 → 5.8 업그레이드 (`.uproject` EngineAssociation 변경, VS 프로젝트 파일 재생성으로 빌드 에러 해결)
- 팀/진영 시스템 추가 (`RLTypes.h`의 `ERLTeam` enum + `RLCharacter`의 `TeamID`) — 근접/장판/투사체 공격 전체에 아군 피해 방지 적용
- 투사체 관통 버그 수정 (아군 맞으면 데미지 없이 통과하도록, `ARLProjectile::OnHit`)
- 소서리스(SK_Wizard) 캐릭터 리타게팅, IK Rig/Retargeter 구축 및 애니메이션 블루프린트(`wizard_ABP_RLCharacter`) 생성
- 소서리스 스킬 몽타주 및 DataAsset 구성 (평타 투사체, Q 파이어볼, W 인페르노, E 라이트닝, R 메테오)
- 장판형 스킬 공용 베이스 액터(`ARLGroundAreaEffect`) 구현 및 `RLSkillComponent`에서 W, R 스킬 AD/AP 스케일링 데미지 누락 버그 수정
- `ARLCharacter::ReceiveCustomDamageAtLocation` 편의 함수 추가 (BP에서 FHitResult 조립 없이 위치 기반 데미지 전달)
- 상호작용 시스템 구축 (`IA_Interact`, `ARLPlayerController` E키 바인딩, `WBP_HUD` 상호작용 UI 연동)
- 포탈(`ARLPortal`) 진입 시 단순 접촉 자동 이동 방식에서 E키 상호작용 시 맵 비동기 로딩/이동하도록 로직 개선
- Unreal MCP(에디터 내장, Experimental) 활성화 및 설정 (플러그인 켜고 Auto Start Server, `.mcp.json` 생성)
- Claude Code CLI 설치(Windows) 및 Unreal MCP 서버 연동 확인
- 에디터 내장 "터미널" 패널(Experimental) 조사 — 한글 미지원(폰트 글리프 없음) 확인, 외부 터미널 사용으로 결론
- `CLAUDE.md` 엔진 버전 5.8로 수정
- `progress/` 폴더 + `/team-status` 커맨드로 팀 진행상황 온디맨드 공유 체계 구축

## 핵심 구조
- 모든 데미지는 `ARLCharacter::ReceiveCustomDamage` 한 곳을 거침 (근접/장판/투사체 공통) — 데미지 관련 로직은 여기만 고치면 셋 다 적용됨
- 블루프린트 장판형 액터는 `ARLCharacter::ReceiveCustomDamageAtLocation` 또는 `ARLGroundAreaEffect` 상속 후 `DamageData` 참조
- `ERLTeam` 기본값은 Enemy. 플레이어 BP는 클래스 디폴트에서 Player로 바꿔야 함
- 투사체는 데미지 무시와 별개로 `ARLProjectile::OnHit`에서 피격 처리(관통 카운트) 자체도 같은 팀이면 막아야 함
- 포탈은 오버랩 시 `ARLCharacter::SetNearbyPortal`로 등록하고, 플레이어가 E키(`TryInteract`)를 누를 때 `ActivatePortal`을 호출하여 이동
- Unreal MCP는 에디터에서 Auto Start Server 켜져 있어야 동작 (에디터 꺼져 있으면 Claude Code 쪽 MCP 연결 실패함)
- Claude Code는 `.claude/commands/`나 `.claude/agents/`에 파일을 추가해도 실행 중 세션엔 자동 반영 안 됨 — 새 커맨드 추가/수정하면 세션 재시작(`/exit` 후 재실행) 필요
- 에디터 내장 터미널(Experimental, Tools 메뉴)은 한글 폰트 미지원이라 한글 깨짐 — 한글로 Claude Code 쓸 땐 외부 PowerShell 터미널 사용
