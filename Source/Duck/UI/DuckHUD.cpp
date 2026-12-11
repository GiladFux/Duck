#include "UI/DuckHUD.h"
#include "Core/DuckGameState.h"
#include "Core/DuckPlayerState.h"
#include "Core/DuckPlayerController.h"
#include "Core/DuckContentRegistry.h"
#include "Character/DuckPlayerCharacter.h"
#include "Character/DuckCharacterClassData.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckAttributeSet.h"
#include "GAS/DuckGameplayAbility.h"
#include "GAS/DuckGameplayTags.h"
#include "Items/DuckInventoryComponent.h"
#include "Items/DuckRelicComponent.h"
#include "Items/DuckItemData.h"
#include "Items/DuckRelicData.h"
#include "Enemies/DuckEnemyCharacter.h"
#include "Boss/DuckBossPylon.h"
#include "Boss/DuckBossPortal.h"
#include "Engine/Canvas.h"
#include "Engine/Font.h"
#include "EngineUtils.h"

ADuckHUD::ADuckHUD()
{
}

void ADuckHUD::AddDamageFeedback(const FDuckDamageFeedback& Feedback)
{
	FDuckActiveDamageNumber Entry;
	Entry.Data = Feedback;
	Entry.RemainingTime = Feedback.bIsCritical ? 1.05f : 0.80f;
	Entry.Velocity = FVector(FMath::FRandRange(-35.f, 35.f), FMath::FRandRange(-35.f, 35.f), 110.f);
	ActiveDamageNumbers.Add(Entry);

	if (!Feedback.bIsHeal)
	{
		HitmarkerTimer = 0.16f;
		bHitmarkerCrit = Feedback.bIsCritical;
	}
}

void ADuckHUD::DrawPanel(float X, float Y, float W, float H, FLinearColor FillColor, FLinearColor BorderColor)
{
	DrawRect(FillColor, X, Y, W, H);
	const float T = 2.f;
	DrawRect(BorderColor, X, Y, W, T);
	DrawRect(BorderColor, X, Y + H - T, W, T);
	DrawRect(BorderColor, X, Y, T, H);
	DrawRect(BorderColor, X + W - T, Y, T, H);
}

void ADuckHUD::DrawProgressBar(float X, float Y, float W, float H, float Pct, FLinearColor FillColor, FLinearColor BgColor, const FString& Label)
{
	Pct = FMath::Clamp(Pct, 0.f, 1.f);
	DrawPanel(X, Y, W, H, BgColor, FLinearColor(0.25f, 0.30f, 0.38f, 0.85f));
	if (Pct > 0.f)
	{
		DrawRect(FillColor, X + 2.f, Y + 2.f, (W - 4.f) * Pct, H - 4.f);
	}
	if (!Label.IsEmpty())
	{
		DrawText(Label, FLinearColor::White, X + 8.f, Y + 2.f, GEngine->GetSmallFont(), 1.0f);
	}
}

void ADuckHUD::DrawHUD()
{
	Super::DrawHUD();
	if (!Canvas) return;

	const float DeltaTime = GetWorld() ? GetWorld()->GetDeltaSeconds() : 0.016f;
	if (HitmarkerTimer > 0.f) HitmarkerTimer = FMath::Max(0.f, HitmarkerTimer - DeltaTime);

	DrawWorldSpaceHealthBars();
	DrawFloatingDamageNumbers(DeltaTime);
	DrawCrosshair();
	DrawTopRightStageInfo();
	DrawBottomLeftVitals();
	DrawBottomCenterAbilities();
	DrawBottomRightRelics();
	DrawBossBarAndBanner();
	DrawInteractPrompt();
	DrawOverlays();
}

void ADuckHUD::DrawCrosshair()
{
	const float CX = Canvas->ClipX * 0.5f;
	const float CY = Canvas->ClipY * 0.5f;
	const FLinearColor Col = (HitmarkerTimer > 0.f)
		? (bHitmarkerCrit ? FLinearColor(1.f, 0.85f, 0.12f, 1.f) : FLinearColor(1.f, 0.32f, 0.25f, 1.f))
		: FLinearColor(1.f, 1.f, 1.f, 0.85f);

	DrawRect(Col, CX - 10.f, CY - 1.f, 6.f, 2.f);
	DrawRect(Col, CX + 4.f, CY - 1.f, 6.f, 2.f);
	DrawRect(Col, CX - 1.f, CY - 10.f, 2.f, 6.f);
	DrawRect(Col, CX - 1.f, CY + 4.f, 2.f, 6.f);
	DrawRect(Col, CX - 1.5f, CY - 1.5f, 3.f, 3.f);
}

void ADuckHUD::DrawTopRightStageInfo()
{
	ADuckGameState* GS = GetWorld()->GetGameState<ADuckGameState>();
	if (!GS) return;

	const float W = 290.f;
	const float H = 108.f;
	const float X = Canvas->ClipX - W - 20.f;
	const float Y = 20.f;

	DrawPanel(X, Y, W, H, FLinearColor(0.04f, 0.06f, 0.10f, 0.82f), GS->ActiveThemeColor);

	const int32 Mins = FMath::FloorToInt(GS->RunElapsedSeconds / 60.f);
	const int32 Secs = FMath::FloorToInt(FMath::Fmod(GS->RunElapsedSeconds, 60.f));

	DrawText(
		FString::Printf(TEXT("STAGE %d   |   %02d:%02d"), GS->StageIndex, Mins, Secs),
		FLinearColor::White,
		X + 12.f, Y + 10.f,
		GEngine->GetMediumFont(), 1.0f);

	DrawText(
		FString::Printf(TEXT("THEME: %s"), *GS->ActiveThemeName),
		GS->ActiveThemeColor,
		X + 12.f, Y + 36.f,
		GEngine->GetSmallFont(), 1.05f);

	DrawText(
		FString::Printf(TEXT("THREAT %.1f  [%s]"), GS->ThreatLevel, *GS->GetThreatTierLabel()),
		FLinearColor(1.0f, 0.62f, 0.25f, 1.f),
		X + 12.f, Y + 60.f,
		GEngine->GetSmallFont(), 1.0f);

	DrawText(
		TEXT("[C] Class  [Tab] Gear  [F5] Boss  [F7] +Loot"),
		FLinearColor(0.72f, 0.78f, 0.88f, 0.9f),
		X + 12.f, Y + 84.f,
		GEngine->GetSmallFont(), 0.9f);
}

void ADuckHUD::DrawBottomLeftVitals()
{
	APlayerController* PC = GetOwningPlayerController();
	ADuckPlayerState* PS = PC ? PC->GetPlayerState<ADuckPlayerState>() : nullptr;
	if (!PS) return;

	const UDuckAttributeSet* AS = PS->GetDuckAttributeSet();
	const UDuckInventoryComponent* Inv = PS->GetInventoryComponent();
	const UDuckCharacterClassData* Cls = PS->GetSelectedClass();
	if (!AS) return;

	const float W = 310.f;
	const float H = 136.f;
	const float X = 20.f;
	const float Y = Canvas->ClipY - H - 20.f;

	const FLinearColor ClassAccent = Cls ? Cls->AccentColor : FLinearColor(0.25f, 0.85f, 1.f, 1.f);
	DrawPanel(X, Y, W, H, FLinearColor(0.04f, 0.06f, 0.10f, 0.84f), ClassAccent);

	const FString Header = FString::Printf(TEXT("%s  |  Kills: %d"),
		Cls ? *Cls->DisplayName.ToString() : TEXT("GUARDIAN"),
		PS->GetKills());
	DrawText(Header, ClassAccent, X + 12.f, Y + 8.f, GEngine->GetMediumFont(), 0.95f);

	const float HpPct = AS->GetMaxHealth() > 0.f ? (AS->GetHealth() / AS->GetMaxHealth()) : 0.f;
	DrawProgressBar(X + 12.f, Y + 34.f, W - 24.f, 22.f, HpPct,
		FLinearColor(0.18f, 0.85f, 0.36f, 1.f),
		FLinearColor(0.12f, 0.06f, 0.06f, 0.9f),
		FString::Printf(TEXT("HP  %.0f / %.0f"), AS->GetHealth(), AS->GetMaxHealth()));

	const float ShCap = FMath::Max(1.f, AS->GetMaxShield());
	const float ShPct = FMath::Clamp(AS->GetShield() / ShCap, 0.f, 1.f);
	DrawProgressBar(X + 12.f, Y + 60.f, W - 24.f, 16.f, ShPct,
		FLinearColor(0.22f, 0.72f, 1.0f, 1.f),
		FLinearColor(0.06f, 0.10f, 0.16f, 0.9f),
		FString::Printf(TEXT("SHIELD  %.0f"), AS->GetShield()));

	const float StamPct = AS->GetMaxStamina() > 0.f ? (AS->GetStamina() / AS->GetMaxStamina()) : 0.f;
	DrawProgressBar(X + 12.f, Y + 80.f, W - 24.f, 14.f, StamPct,
		FLinearColor(1.0f, 0.78f, 0.20f, 1.f),
		FLinearColor(0.14f, 0.12f, 0.05f, 0.9f),
		TEXT(""));

	if (Inv)
	{
		const FString WeaponLabel = Inv->EquippedWeapon
			? FString::Printf(TEXT("%s +%d"), *Inv->EquippedWeapon->DisplayName.ToString(), Inv->WeaponUpgradeLevel)
			: TEXT("Unarmed");
		DrawText(
			FString::Printf(TEXT("GOLD: %d   SHARDS: %d   |   %s"), Inv->Gold, Inv->RiftShards, *WeaponLabel),
			FLinearColor(1.0f, 0.88f, 0.32f, 1.f),
			X + 12.f, Y + 104.f,
			GEngine->GetSmallFont(), 0.98f);
	}
}

void ADuckHUD::DrawBottomCenterAbilities()
{
	APlayerController* PC = GetOwningPlayerController();
	ADuckPlayerState* PS = PC ? PC->GetPlayerState<ADuckPlayerState>() : nullptr;
	if (!PS) return;

	const UDuckCharacterClassData* Cls = PS->GetSelectedClass();
	const UDuckAbilitySystemComponent* ASC = PS->GetDuckASC();
	if (!Cls || !ASC) return;

	struct FSlotInfo
	{
		TSubclassOf<UDuckGameplayAbility> Cls;
		FString Key;
		FGameplayTag CdTag;
	};

	const TArray<FSlotInfo> Slots = {
		{ Cls->PrimaryAbility, TEXT("LMB"), DuckTags::Cooldown_Primary },
		{ Cls->SecondaryAbility, TEXT("RMB"), DuckTags::Cooldown_Secondary },
		{ Cls->UtilityAbility, TEXT("SHIFT"), DuckTags::Cooldown_Utility },
		{ Cls->SpecialAbility, TEXT("R"), DuckTags::Cooldown_Special }
	};

	const float CardW = 92.f;
	const float CardH = 66.f;
	const float Gap = 10.f;
	const float TotalW = Slots.Num() * CardW + (Slots.Num() - 1) * Gap;
	const float StartX = (Canvas->ClipX - TotalW) * 0.5f;
	const float Y = Canvas->ClipY - CardH - 20.f;

	for (int32 i = 0; i < Slots.Num(); ++i)
	{
		const float X = StartX + i * (CardW + Gap);
		const UDuckGameplayAbility* CDO = Slots[i].Cls ? Slots[i].Cls->GetDefaultObject<UDuckGameplayAbility>() : nullptr;
		const FLinearColor Accent = CDO ? CDO->AbilityAccentColor : FLinearColor::White;

		float Rem = 0.f, Total = 0.f;
		const bool bOnCD = ASC->GetCooldownRemainingForTag(Slots[i].CdTag, Rem, Total);

		DrawPanel(X, Y, CardW, CardH, FLinearColor(0.05f, 0.07f, 0.12f, 0.86f), bOnCD ? FLinearColor(0.4f, 0.4f, 0.45f, 0.9f) : Accent);

		if (bOnCD && Total > 0.f)
		{
			const float Frac = FMath::Clamp(Rem / Total, 0.f, 1.f);
			DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.65f), X + 2.f, Y + 2.f, CardW - 4.f, (CardH - 4.f) * Frac);
		}

		DrawText(Slots[i].Key, Accent, X + 8.f, Y + 6.f, GEngine->GetSmallFont(), 1.0f);
		if (CDO)
		{
			DrawText(CDO->AbilityDisplayName.ToString().Left(11), FLinearColor::White, X + 8.f, Y + 26.f, GEngine->GetSmallFont(), 0.92f);
		}
		if (bOnCD)
		{
			DrawText(FString::Printf(TEXT("%.1fs"), Rem), FLinearColor(1.f, 0.85f, 0.25f, 1.f), X + 8.f, Y + 44.f, GEngine->GetSmallFont(), 1.0f);
		}
		else
		{
			DrawText(TEXT("READY"), FLinearColor(0.32f, 1.f, 0.58f, 0.9f), X + 8.f, Y + 44.f, GEngine->GetSmallFont(), 0.88f);
		}
	}
}

void ADuckHUD::DrawBottomRightRelics()
{
	APlayerController* PC = GetOwningPlayerController();
	ADuckPlayerState* PS = PC ? PC->GetPlayerState<ADuckPlayerState>() : nullptr;
	const UDuckRelicComponent* RelicComp = PS ? PS->GetRelicComponent() : nullptr;
	if (!RelicComp) return;

	const float BoxSize = 48.f;
	const float Gap = 8.f;
	const int32 Count = RelicComp->Relics.Entries.Num();
	const float PanelW = FMath::Max(240.f, FMath::Min(Count, 6) * (BoxSize + Gap) + 20.f);
	const float PanelH = 88.f;
	const float X = Canvas->ClipX - PanelW - 20.f;
	const float Y = Canvas->ClipY - PanelH - 20.f;

	DrawPanel(X, Y, PanelW, PanelH, FLinearColor(0.04f, 0.06f, 0.10f, 0.82f), FLinearColor(0.35f, 0.45f, 0.65f, 0.85f));
	DrawText(FString::Printf(TEXT("ROGUELIKE RELICS (%d)"), RelicComp->GetTotalRelicCount()), FLinearColor(0.75f, 0.88f, 1.f, 1.f), X + 10.f, Y + 6.f, GEngine->GetSmallFont(), 0.95f);

	for (int32 i = 0; i < FMath::Min(Count, 6); ++i)
	{
		const FDuckRelicEntry& Entry = RelicComp->Relics.Entries[i];
		if (!Entry.Relic) continue;

		const float BX = X + 10.f + i * (BoxSize + Gap);
		const float BY = Y + 28.f;
		const FLinearColor RarityCol = DuckColors::GetRarityColor(Entry.Relic->Rarity);

		DrawPanel(BX, BY, BoxSize, BoxSize, FLinearColor(0.08f, 0.10f, 0.16f, 0.92f), RarityCol);
		DrawText(Entry.Relic->ShortGlyph, RarityCol, BX + 10.f, BY + 8.f, GEngine->GetMediumFont(), 0.95f);
		DrawText(FString::Printf(TEXT("x%d"), Entry.StackCount), FLinearColor::White, BX + 20.f, BY + 28.f, GEngine->GetSmallFont(), 0.95f);
	}
}

void ADuckHUD::DrawBossBarAndBanner()
{
	ADuckGameState* GS = GetWorld()->GetGameState<ADuckGameState>();
	if (!GS) return;

	if (GS->bBossActive)
	{
		const float W = 540.f;
		const float X = (Canvas->ClipX - W) * 0.5f;
		const float Y = 22.f;

		const FLinearColor BarCol = GS->bBossBarrierActive
			? FLinearColor(0.22f, 0.92f, 1.0f, 1.f)
			: FLinearColor(0.92f, 0.18f, 0.35f, 1.f);

		DrawPanel(X - 10.f, Y - 6.f, W + 20.f, 68.f, FLinearColor(0.05f, 0.03f, 0.10f, 0.86f), BarCol);
		DrawText(GS->BossTitle, FLinearColor::White, X, Y, GEngine->GetMediumFont(), 1.05f);
		DrawProgressBar(X, Y + 24.f, W, 18.f, GS->BossHealthPercent, BarCol, FLinearColor(0.14f, 0.06f, 0.12f, 0.95f), TEXT(""));
		DrawText(GS->BossGimmickPrompt, GS->bBossBarrierActive ? FLinearColor(0.35f, 1.0f, 1.0f, 1.f) : FLinearColor(1.0f, 0.85f, 0.3f, 1.f), X, Y + 44.f, GEngine->GetSmallFont(), 1.0f);
	}

	// Stage / Event Banner
	if (GS->GetServerWorldTimeSeconds() < GS->BannerExpireServerTime && !GS->BannerTitle.IsEmpty())
	{
		const float W = 560.f;
		const float X = (Canvas->ClipX - W) * 0.5f;
		const float Y = GS->bBossActive ? 105.f : 36.f;
		DrawPanel(X, Y, W, 56.f, FLinearColor(0.04f, 0.05f, 0.10f, 0.82f), GS->ActiveThemeColor);
		DrawText(GS->BannerTitle, GS->ActiveThemeColor, X + 16.f, Y + 8.f, GEngine->GetMediumFont(), 1.1f);
		DrawText(GS->BannerSubtitle, FLinearColor(0.92f, 0.94f, 0.98f, 1.f), X + 16.f, Y + 32.f, GEngine->GetSmallFont(), 0.98f);
	}
}

void ADuckHUD::DrawInteractPrompt()
{
	APlayerController* PC = GetOwningPlayerController();
	ADuckPlayerCharacter* Char = PC ? Cast<ADuckPlayerCharacter>(PC->GetPawn()) : nullptr;
	if (!Char || Char->IsDead()) return;

	FText Prompt;
	int32 Cost = 0;
	if (Char->FindFocusedInteractable(Prompt, Cost) && !Prompt.IsEmpty())
	{
		const FString TextStr = Prompt.ToString();
		const float W = FMath::Clamp(TextStr.Len() * 8.5f + 36.f, 260.f, 640.f);
		const float X = (Canvas->ClipX - W) * 0.5f;
		const float Y = Canvas->ClipY * 0.64f;
		DrawPanel(X, Y, W, 34.f, FLinearColor(0.04f, 0.07f, 0.12f, 0.88f), FLinearColor(1.0f, 0.84f, 0.24f, 1.f));
		DrawText(TextStr, FLinearColor(1.0f, 0.94f, 0.72f, 1.f), X + 16.f, Y + 8.f, GEngine->GetSmallFont(), 1.05f);
	}
}

void ADuckHUD::DrawWorldSpaceHealthBars()
{
	APlayerController* PC = GetOwningPlayerController();
	if (!PC) return;

	// Draw Enemy Health Bars & Elite Affix Labels
	for (TActorIterator<ADuckEnemyCharacter> It(GetWorld()); It; ++It)
	{
		ADuckEnemyCharacter* Enemy = *It;
		if (!Enemy || Enemy->IsDead() || Enemy->IsBoss()) continue;

		const FVector WorldPos = Enemy->GetActorLocation() + FVector(0.f, 0.f, 145.f * Enemy->GetActorScale3D().Z);
		const FVector Proj = Project(WorldPos);
		if (Proj.Z <= 0.f) continue;

		const float W = (Enemy->EliteAffix != EDuckEliteAffix::None) ? 104.f : 74.f;
		const float X = Proj.X - W * 0.5f;
		const float Y = Proj.Y;
		const FLinearColor BarCol = (Enemy->EliteAffix != EDuckEliteAffix::None)
			? DuckColors::GetEliteColor(Enemy->EliteAffix)
			: FLinearColor(0.95f, 0.24f, 0.24f, 1.f);

		DrawProgressBar(X, Y, W, 9.f, Enemy->GetHealthPercent(), BarCol, FLinearColor(0.08f, 0.04f, 0.06f, 0.85f), TEXT(""));
		if (Enemy->EliteAffix != EDuckEliteAffix::None)
		{
			DrawText(Enemy->DisplayTitle, BarCol, X, Y - 16.f, GEngine->GetSmallFont(), 0.9f);
		}
	}

	// Draw Active Boss Pylon Bars & Waypoint Tag
	for (TActorIterator<ADuckBossPylon> It(GetWorld()); It; ++It)
	{
		ADuckBossPylon* Pylon = *It;
		if (!Pylon || !Pylon->IsPylonActive()) continue;

		const FVector Proj = Project(Pylon->GetActorLocation() + FVector(0.f, 0.f, 340.f));
		if (Proj.Z <= 0.f) continue;

		DrawText(TEXT("RESONANCE PYLON"), FLinearColor(0.25f, 1.f, 1.f, 1.f), Proj.X - 58.f, Proj.Y - 18.f, GEngine->GetSmallFont(), 0.98f);
		DrawProgressBar(Proj.X - 55.f, Proj.Y, 110.f, 11.f, Pylon->GetHealthPercent(), FLinearColor(0.22f, 0.95f, 1.f, 1.f), FLinearColor(0.05f, 0.12f, 0.18f, 0.9f), TEXT(""));
	}

	// Draw Active Boss Portal Waypoint marker so players always know where the Rift Portal is
	for (TActorIterator<ADuckBossPortal> It(GetWorld()); It; ++It)
	{
		ADuckBossPortal* Portal = *It;
		if (!Portal || !Portal->bPortalActive) continue;

		const FVector Proj = Project(Portal->GetActorLocation() + FVector(0.f, 0.f, 390.f));
		if (Proj.Z <= 0.f) continue;

		const FString Tag = (Portal->PortalMode == EDuckPortalMode::EnterBossArena) ? TEXT("BOSS PORTAL") : TEXT("NEXT STAGE RIFT");
		const FLinearColor Col = (Portal->PortalMode == EDuckPortalMode::EnterBossArena)
			? FLinearColor(0.85f, 0.35f, 1.f, 1.f)
			: FLinearColor(0.22f, 1.f, 0.65f, 1.f);
		DrawText(Tag, Col, Proj.X - 45.f, Proj.Y, GEngine->GetSmallFont(), 1.0f);
	}
}

void ADuckHUD::DrawFloatingDamageNumbers(float DeltaTime)
{
	for (int32 i = ActiveDamageNumbers.Num() - 1; i >= 0; --i)
	{
		FDuckActiveDamageNumber& Num = ActiveDamageNumbers[i];
		Num.RemainingTime -= DeltaTime;
		Num.Data.WorldLocation += Num.Velocity * DeltaTime;
		Num.Velocity.Z -= 140.f * DeltaTime;

		if (Num.RemainingTime <= 0.f)
		{
			ActiveDamageNumbers.RemoveAtSwap(i);
			continue;
		}

		const FVector Proj = Project(Num.Data.WorldLocation);
		if (Proj.Z <= 0.f) continue;

		const FString Txt = Num.Data.bIsHeal
			? FString::Printf(TEXT("+%.0f"), Num.Data.Amount)
			: (Num.Data.bIsCritical ? FString::Printf(TEXT("%.0f!"), Num.Data.Amount) : FString::Printf(TEXT("%.0f"), Num.Data.Amount));

		DrawText(Txt, Num.Data.Color, Proj.X, Proj.Y,
			Num.Data.bIsCritical ? GEngine->GetMediumFont() : GEngine->GetSmallFont(),
			Num.Data.bIsCritical ? 1.25f : 1.0f);
	}
}

void ADuckHUD::DrawOverlays()
{
	ADuckPlayerController* PC = Cast<ADuckPlayerController>(GetOwningPlayerController());
	ADuckPlayerState* PS = PC ? PC->GetPlayerState<ADuckPlayerState>() : nullptr;
	if (!PC || !PS) return;

	if (PC->bShowClassSelectOverlay)
	{
		const float W = 480.f;
		const float H = 220.f;
		const float X = (Canvas->ClipX - W) * 0.5f;
		const float Y = (Canvas->ClipY - H) * 0.5f;

		DrawPanel(X, Y, W, H, FLinearColor(0.03f, 0.05f, 0.10f, 0.94f), FLinearColor(0.35f, 0.85f, 1.f, 1.f));
		DrawText(TEXT("SELECT GUARDIAN CLASS (Press [1] or [2])"), FLinearColor(0.35f, 0.95f, 1.f, 1.f), X + 18.f, Y + 14.f, GEngine->GetMediumFont(), 1.0f);

		if (UDuckContentRegistry* Reg = UDuckContentRegistry::Get(GetWorld()))
		{
			const auto& AllClasses = Reg->GetAllClasses();
			for (int32 i = 0; i < AllClasses.Num(); ++i)
			{
				UDuckCharacterClassData* C = AllClasses[i];
				if (!C) continue;
				const float RowY = Y + 52.f + i * 76.f;
				DrawPanel(X + 16.f, RowY, W - 32.f, 66.f, FLinearColor(0.07f, 0.09f, 0.16f, 0.95f), C->PrimaryColor);
				DrawText(FString::Printf(TEXT("[%d] %s — %s"), i + 1, *C->DisplayName.ToString(), *C->RoleTitle.ToString()), C->AccentColor, X + 28.f, RowY + 8.f, GEngine->GetMediumFont(), 0.95f);
				DrawText(C->Description.ToString().Left(66), FLinearColor::White, X + 28.f, RowY + 34.f, GEngine->GetSmallFont(), 0.9f);
			}
		}
	}
	else if (PC->bShowInventoryOverlay)
	{
		const float W = 540.f;
		const float H = 340.f;
		const float X = (Canvas->ClipX - W) * 0.5f;
		const float Y = (Canvas->ClipY - H) * 0.5f;

		DrawPanel(X, Y, W, H, FLinearColor(0.03f, 0.05f, 0.10f, 0.94f), FLinearColor(1.0f, 0.82f, 0.24f, 1.f));
		DrawText(TEXT("LOADOUT, NORMAL ITEMS & RELICS  ([1]/[2] Use Bag Slot)"), FLinearColor(1.0f, 0.86f, 0.30f, 1.f), X + 16.f, Y + 14.f, GEngine->GetMediumFont(), 0.95f);

		if (const UDuckAttributeSet* AS = PS->GetDuckAttributeSet())
		{
			DrawText(
				FString::Printf(TEXT("ATK: %.0f  |  ASPD: %.2fx  |  CRIT: %.0f%% (%.2fx)  |  ARMOR: %.0f  |  SPD: %.0f  |  CDR: %.0f%%"),
					AS->GetAttackPower(), AS->GetAttackSpeed(), AS->GetCritChance() * 100.f, AS->GetCritMultiplier(),
					AS->GetArmor(), AS->GetMoveSpeed(), AS->GetCooldownReduction() * 100.f),
				FLinearColor(0.80f, 0.92f, 1.f, 1.f), X + 16.f, Y + 42.f, GEngine->GetSmallFont(), 0.92f);
		}

		float RowY = Y + 72.f;
		if (const UDuckInventoryComponent* Inv = PS->GetInventoryComponent())
		{
			DrawText(TEXT("BAG ITEMS:"), FLinearColor(0.95f, 0.82f, 0.45f, 1.f), X + 16.f, RowY, GEngine->GetSmallFont(), 0.98f);
			RowY += 20.f;
			for (int32 i = 0; i < FMath::Min(Inv->BagItems.Items.Num(), 4); ++i)
			{
				const FDuckInventorySlot& Slot = Inv->BagItems.Items[i];
				if (!Slot.Item) continue;
				DrawText(
					FString::Printf(TEXT("[%d] %s x%d — %s"), i + 1, *Slot.Item->DisplayName.ToString(), Slot.Quantity, *Slot.Item->Description.ToString().Left(48)),
					DuckColors::GetRarityColor(Slot.Item->Rarity), X + 24.f, RowY, GEngine->GetSmallFont(), 0.92f);
				RowY += 20.f;
			}
		}

		RowY += 12.f;
		if (const UDuckRelicComponent* Rel = PS->GetRelicComponent())
		{
			DrawText(TEXT("ACTIVE ROGUELIKE RELICS:"), FLinearColor(0.45f, 0.95f, 1.f, 1.f), X + 16.f, RowY, GEngine->GetSmallFont(), 0.98f);
			RowY += 20.f;
			for (int32 i = 0; i < FMath::Min(Rel->Relics.Entries.Num(), 6); ++i)
			{
				const FDuckRelicEntry& E = Rel->Relics.Entries[i];
				if (!E.Relic) continue;
				DrawText(
					FString::Printf(TEXT("x%d  %s — %s"), E.StackCount, *E.Relic->DisplayName.ToString(), *E.Relic->Description.ToString().Left(52)),
					DuckColors::GetRarityColor(E.Relic->Rarity), X + 24.f, RowY, GEngine->GetSmallFont(), 0.90f);
				RowY += 20.f;
			}
		}
	}
}
