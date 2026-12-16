#include "RLShopWidget.h"
#include "RLShopSubsystem.h"
#include "RLShopStation.h"
#include "RLCharacter.h"
#include "RLInventoryComponent.h"
#include "RLRewardSelectWidget.h"
#include "Components/TextBlock.h"
#include "Components/Button.h"
#include "Components/Border.h"
#include "Engine/Texture2D.h"
#include "Kismet/GameplayStatics.h"
#include "GameFramework/PlayerController.h"

void URLShopWidget::NativeConstruct()
{
	Super::NativeConstruct();

	// 1. 플레이어 캐릭터 자동 감지
	if (!TargetPlayer.IsValid())
	{
		TargetPlayer = Cast<ARLCharacter>(GetOwningPlayerPawn());
	}

	// 2. 버튼 클릭 이벤트 바인딩
	if (Btn_Exit)
	{
		Btn_Exit->OnClicked.AddUniqueDynamic(this, &URLShopWidget::OnExitButtonClicked);
	}
	if (Btn_Reroll)
	{
		Btn_Reroll->OnClicked.AddUniqueDynamic(this, &URLShopWidget::OnRerollButtonClicked);
	}

	if (Btn_Card1) Btn_Card1->OnClicked.AddUniqueDynamic(this, &URLShopWidget::OnCard1Clicked);
	if (Btn_Card2) Btn_Card2->OnClicked.AddUniqueDynamic(this, &URLShopWidget::OnCard2Clicked);
	if (Btn_Card3) Btn_Card3->OnClicked.AddUniqueDynamic(this, &URLShopWidget::OnCard3Clicked);
	if (Btn_Card4) Btn_Card4->OnClicked.AddUniqueDynamic(this, &URLShopWidget::OnCard4Clicked);

	// 3. 서브시스템 델리게이트 바인딩
	if (URLShopSubsystem* ShopSub = URLShopSubsystem::Get(this))
	{
		ShopSub->OnShopRefreshed.AddUniqueDynamic(this, &URLShopWidget::HandleShopRefreshed);
		ShopSub->OnShopItemPurchased.AddUniqueDynamic(this, &URLShopWidget::HandleShopItemPurchased);
		ShopSub->OnShopRerollCostChanged.AddUniqueDynamic(this, &URLShopWidget::HandleRerollCostChanged);

		HandleRerollCostChanged(ShopSub->GetRerollCost());
	}

	// 4. 플레이어 인벤토리 골드 연동
	if (TargetPlayer.IsValid())
	{
		if (URLInventoryComponent* InvComp = TargetPlayer->GetInventoryComponent())
		{
			InvComp->OnGoldChanged.AddUniqueDynamic(this, &URLShopWidget::HandleGoldChanged);
			HandleGoldChanged(InvComp->GetGold());
		}
	}

	// 5. 전체 상품 UI 갱신
	RefreshAllSlotsUI();

	// 6. 마우스 커서 표시 및 UI 입력 모드 전환
	if (APlayerController* PC = GetOwningPlayer())
	{
		PC->bShowMouseCursor = true;
		FInputModeGameAndUI InputMode;
		InputMode.SetWidgetToFocus(TakeWidget());
		InputMode.SetHideCursorDuringCapture(false);
		InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		PC->SetInputMode(InputMode);
	}

	bIsClosing = false;
	bPausedByWidget = bPauseGameWhenOpen && GetWorld() && !UGameplayStatics::IsGamePaused(GetWorld());
	if (bPausedByWidget)
	{
		UGameplayStatics::SetGamePaused(GetWorld(), true);
	}

	BP_OnShopOpened();
}

void URLShopWidget::NativeDestruct()
{
	// 서브시스템 및 인벤토리 델리게이트 해제 (GC 전 죽은 위젯 호출 방지)
	if (URLShopSubsystem* ShopSub = URLShopSubsystem::Get(this))
	{
		ShopSub->OnShopRefreshed.RemoveDynamic(this, &URLShopWidget::HandleShopRefreshed);
		ShopSub->OnShopItemPurchased.RemoveDynamic(this, &URLShopWidget::HandleShopItemPurchased);
		ShopSub->OnShopRerollCostChanged.RemoveDynamic(this, &URLShopWidget::HandleRerollCostChanged);
	}
	if (TargetPlayer.IsValid())
	{
		if (URLInventoryComponent* InvComp = TargetPlayer->GetInventoryComponent())
		{
			InvComp->OnGoldChanged.RemoveDynamic(this, &URLShopWidget::HandleGoldChanged);
		}
	}

	if (!bIsClosing)
	{
		bIsClosing = true;
		RestorePlayerInput();
		NotifyStationClosed();
	}
	Super::NativeDestruct();
}

FReply URLShopWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (InMouseEvent.GetEffectingButton() == EKeys::LeftMouseButton)
	{
		const FVector2D MousePos = InMouseEvent.GetScreenSpacePosition();

		UBorder* CardBorders[] = { Border_Card1, Border_Card2, Border_Card3, Border_Card4 };
		for (int32 i = 0; i < 4; ++i)
		{
			if (CardBorders[i] && CardBorders[i]->GetCachedGeometry().IsUnderLocation(MousePos))
			{
				BuyItem(i);
				return FReply::Handled();
			}
		}
	}

	return Super::NativeOnMouseButtonDown(InGeometry, InMouseEvent);
}

void URLShopWidget::OpenShop(ARLCharacter* InPlayer)
{
	TargetPlayer = InPlayer;

	if (TargetPlayer.IsValid())
	{
		if (URLInventoryComponent* InvComp = TargetPlayer->GetInventoryComponent())
		{
			InvComp->OnGoldChanged.RemoveDynamic(this, &URLShopWidget::HandleGoldChanged);
			InvComp->OnGoldChanged.AddDynamic(this, &URLShopWidget::HandleGoldChanged);
			HandleGoldChanged(InvComp->GetGold());
		}
	}

	RefreshAllSlotsUI();
}

void URLShopWidget::CloseShop()
{
	if (bIsClosing)
	{
		return;
	}
	bIsClosing = true;

	RestorePlayerInput();
	NotifyStationClosed();
	BP_OnShopClosed();
	RemoveFromParent();
}

void URLShopWidget::SetOwningStation(ARLShopStation* InStation)
{
	OwningStation = InStation;
}

void URLShopWidget::NotifyStationClosed()
{
	ARLShopStation* Station = OwningStation.Get();
	OwningStation.Reset();
	if (IsValid(Station))
	{
		Station->SetInteractPromptSuppressed(false);
	}

	// 상점이 열려 있는 동안 숨겨 둔(또는 숨긴 채 새로 생긴) 레벨업 보상 카드 다시 표시
	URLRewardSelectWidget::SetLevelUpWidgetsHiddenByShop(this, false);
}

void URLShopWidget::RestorePlayerInput()
{
	if (bPausedByWidget && GetWorld())
	{
		UGameplayStatics::SetGamePaused(GetWorld(), false);
		bPausedByWidget = false;
	}

	// 다른 모달(일시정지/게임오버 등)로 인해 여전히 일시정지 중이면 입력 모드를 덮어쓰지 않음
	if (GetWorld() && UGameplayStatics::IsGamePaused(GetWorld()))
	{
		return;
	}

	if (APlayerController* PC = GetOwningPlayer())
	{
		PC->bShowMouseCursor = true;
		FInputModeGameAndUI InputMode;
		InputMode.SetHideCursorDuringCapture(false);
		InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		PC->SetInputMode(InputMode);
	}
}

bool URLShopWidget::BuyItem(int32 SlotIndex)
{
	URLShopSubsystem* ShopSub = URLShopSubsystem::Get(this);
	if (!ShopSub)
	{
		BP_OnPurchaseFailed(SlotIndex, TEXT("상점 서브시스템을 찾을 수 없습니다."));
		return false;
	}

	ARLCharacter* Buyer = TargetPlayer.IsValid() ? TargetPlayer.Get() : Cast<ARLCharacter>(GetOwningPlayerPawn());
	if (!Buyer)
	{
		BP_OnPurchaseFailed(SlotIndex, TEXT("플레이어 캐릭터가 유효하지 않습니다."));
		return false;
	}

	FString FailReason;
	const bool bSuccess = ShopSub->BuyShopItem(Buyer, SlotIndex, FailReason);

	if (bSuccess)
	{
		FRLShopItem PurchasedItem;
		ShopSub->GetShopItemAt(SlotIndex, PurchasedItem);
		BP_OnPurchaseSuccess(SlotIndex, PurchasedItem);
	}
	else
	{
		BP_OnPurchaseFailed(SlotIndex, FailReason);
	}

	return bSuccess;
}

bool URLShopWidget::RequestReroll()
{
	URLShopSubsystem* ShopSub = URLShopSubsystem::Get(this);
	if (!ShopSub)
	{
		BP_OnRerollFailed(TEXT("상점 서브시스템을 찾을 수 없습니다."));
		return false;
	}

	ARLCharacter* Buyer = TargetPlayer.IsValid() ? TargetPlayer.Get() : Cast<ARLCharacter>(GetOwningPlayerPawn());
	if (!Buyer)
	{
		BP_OnRerollFailed(TEXT("플레이어 캐릭터가 유효하지 않습니다."));
		return false;
	}

	FString FailReason;
	const bool bSuccess = ShopSub->RerollShop(Buyer, FailReason);

	if (bSuccess)
	{
		BP_OnRerollSuccess(ShopSub->GetRerollCost());
	}
	else
	{
		BP_OnRerollFailed(FailReason);
	}

	return bSuccess;
}

void URLShopWidget::RefreshAllSlotsUI()
{
	URLShopSubsystem* ShopSub = URLShopSubsystem::Get(this);
	if (!ShopSub)
	{
		return;
	}

	const TArray<FRLShopItem>& Items = ShopSub->GetCurrentShopItems();

	if (Items.IsValidIndex(0)) UpdateSlotUIElements(0, Items[0], Border_Card1, Txt_Name1, Txt_Desc1, Txt_Rarity1, Txt_Price1, Border_Icon1);
	if (Items.IsValidIndex(1)) UpdateSlotUIElements(1, Items[1], Border_Card2, Txt_Name2, Txt_Desc2, Txt_Rarity2, Txt_Price2, Border_Icon2);
	if (Items.IsValidIndex(2)) UpdateSlotUIElements(2, Items[2], Border_Card3, Txt_Name3, Txt_Desc3, Txt_Rarity3, Txt_Price3, Border_Icon3);
	if (Items.IsValidIndex(3)) UpdateSlotUIElements(3, Items[3], Border_Card4, Txt_Name4, Txt_Desc4, Txt_Rarity4, Txt_Price4, Border_Icon4);
}

void URLShopWidget::UpdateSlotUIElements(int32 SlotIndex, const FRLShopItem& Item,
	UBorder* BorderCard, UTextBlock* TxtName, UTextBlock* TxtDesc,
	UTextBlock* TxtRarity, UTextBlock* TxtPrice, UBorder* BorderIcon)
{
	if (TxtName)
	{
		TxtName->SetText(Item.ItemName);
	}

	if (TxtDesc)
	{
		TxtDesc->SetText(Item.Description);
	}

	if (TxtRarity)
	{
		TxtRarity->SetText(Item.GetRarityDisplayName());
		TxtRarity->SetColorAndOpacity(FSlateColor(Item.GetRarityColor()));
	}

	if (TxtPrice)
	{
		if (Item.bIsSoldOut)
		{
			TxtPrice->SetText(NSLOCTEXT("RLShop", "SoldOut", "품절"));
			TxtPrice->SetColorAndOpacity(FSlateColor(FLinearColor(0.37626f, 0.32778f, 0.26225f, 1.0f))); // bone-dim (#a59b8c)
		}
		else
		{
			TxtPrice->SetText(FText::AsNumber(Item.Price));

			// 현재 골드로 구매 가능한지에 따라 가격 색상 변경
			int32 CurrentGold = 0;
			if (TargetPlayer.IsValid() && TargetPlayer->GetInventoryComponent())
			{
				CurrentGold = TargetPlayer->GetInventoryComponent()->GetGold();
			}

			if (CurrentGold >= Item.Price)
			{
				TxtPrice->SetColorAndOpacity(FSlateColor(FLinearColor(0.69387f, 0.45079f, 0.10702f, 1.0f))); // gold-500 (#d9b35c, HUD 골드와 동일)
			}
			else
			{
				TxtPrice->SetColorAndOpacity(FSlateColor(FLinearColor(0.74540f, 0.08438f, 0.11193f, 1.0f))); // 밝은 blood (#e0525e, 골드 부족)
			}
		}
	}

	// 주의: 런타임 위젯의 GetArchetype()은 WBP 디자이너 위젯이 아니라 UBorder 클래스 기본값(흰색 Image 브러시, 테두리 없음)이다.
	// (에디터/PIE에서는 WidgetTree를 복제해 만들기 때문) 그래서 디자이너 값에 기대지 않고, 필요한 브러시 값을 매번 전부 직접 지정한다.
	if (BorderCard)
	{
		static const FLinearColor Stone800(0.01764f, 0.01370f, 0.01096f, 1.0f); // #241f1b
		static const FLinearColor Stone950(0.00605f, 0.00478f, 0.00368f, 1.0f); // #120f0c

		FSlateBrush CardBrush = BorderCard->Background; // 모서리 반경 등 나머지 디자이너 값은 유지
		CardBrush.DrawAs = ESlateBrushDrawType::RoundedBox;
		CardBrush.SetResourceObject(nullptr);
		CardBrush.TintColor = FSlateColor(Item.bIsSoldOut ? Stone950 : Stone800);
		CardBrush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
		CardBrush.OutlineSettings.Width = 2.0f;
		CardBrush.OutlineSettings.Color = FSlateColor(Item.GetRarityColor());
		CardBrush.OutlineSettings.bUseBrushTransparency = false;

		BorderCard->SetBrush(CardBrush);
		BorderCard->SetBrushColor(FLinearColor::White);
		BorderCard->SetRenderOpacity(Item.bIsSoldOut ? 0.5f : 1.0f); // 품절: 카드 전체(글자/아이콘 포함) 흐리게
	}

	// 아이콘 표시: DataAsset의 Icon을 로드해 Border_Icon 브러시로 설정
	if (BorderIcon)
	{
		static const FLinearColor IconPlaceholder(0.25415f, 0.14413f, 0.04817f, 0.25f); // bronze-500 25% (WBP 플레이스홀더와 동일)

		FSlateBrush IconBrush = BorderIcon->Background;

		if (UTexture2D* IconTex = Item.Icon.LoadSynchronous())
		{
			IconBrush.DrawAs = ESlateBrushDrawType::Image; // 지금까지 보이던 아이콘 모양 그대로
			IconBrush.SetResourceObject(IconTex);
			IconBrush.TintColor = FSlateColor(FLinearColor::White); // 아이콘이 흐려지지 않게
		}
		else
		{
			IconBrush.DrawAs = ESlateBrushDrawType::RoundedBox; // 아이콘 없음: 반투명 플레이스홀더 박스
			IconBrush.SetResourceObject(nullptr); // 새로고침 시 이전 아이콘이 남지 않게
			IconBrush.TintColor = FSlateColor(IconPlaceholder);
		}

		BorderIcon->SetBrush(IconBrush);
		BorderIcon->SetBrushColor(FLinearColor::White);
	}
}

void URLShopWidget::HandleGoldChanged(int32 NewGold)
{
	if (Txt_Gold)
	{
		Txt_Gold->SetText(FText::AsNumber(NewGold));
	}

	// 가격 색상 갱신
	RefreshAllSlotsUI();
}

void URLShopWidget::HandleShopRefreshed(const TArray<FRLShopItem>& Items)
{
	RefreshAllSlotsUI();
}

void URLShopWidget::HandleShopItemPurchased(int32 SlotIndex, const FRLShopItem& PurchasedItem)
{
	RefreshAllSlotsUI();
}

void URLShopWidget::HandleRerollCostChanged(int32 NewRerollCost)
{
	if (Txt_Reroll)
	{
		// "새로고침" 라벨과 코인 아이콘은 WBP(HB_Reroll)에 있고, 여기서는 비용 숫자만 채운다.
		Txt_Reroll->SetText(FText::AsNumber(NewRerollCost));
	}
}

void URLShopWidget::OnExitButtonClicked()
{
	CloseShop();
}

void URLShopWidget::OnRerollButtonClicked()
{
	RequestReroll();
}
