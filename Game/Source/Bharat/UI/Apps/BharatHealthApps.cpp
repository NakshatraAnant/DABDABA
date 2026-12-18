// See BharatHealthApps.h.

#include "UI/Apps/BharatHealthApps.h"

#include "Character/BharatAppearance.h"
#include "Character/BharatCharacter.h"
#include "Character/BharatInjuryComponent.h"
#include "Character/BharatNeedsComponent.h"
#include "Core/BharatContentSubsystem.h"
#include "Economy/BharatEconomyTypes.h"
#include "Engine/World.h"
#include "LiveOps/BharatStoreSubsystem.h"
#include "Net/BharatPlayerController.h"
#include "Net/BharatPlayerState.h"
#include "UI/BharatHud.h"
#include "UI/BharatMapSubsystem.h"
#include "UI/BharatUIManager.h"

namespace
{
	const TCHAR* NeedId(EBharatNeed Need)
	{
		switch (Need)
		{
		case EBharatNeed::Hunger: return TEXT("hunger");
		case EBharatNeed::Thirst: return TEXT("thirst");
		case EBharatNeed::Energy: return TEXT("energy");
		default: return TEXT("hygiene");
		}
	}

	const TArray<EBharatNeed>& ShownNeedsList()
	{
		static const TArray<EBharatNeed> Needs = { EBharatNeed::Hunger, EBharatNeed::Thirst, EBharatNeed::Energy, EBharatNeed::Hygiene };
		return Needs;
	}

	const TArray<EBharatClothingSlot>& WardrobeSlots()
	{
		static const TArray<EBharatClothingSlot> Slots = { EBharatClothingSlot::Top, EBharatClothingSlot::Bottom, EBharatClothingSlot::Outerwear, EBharatClothingSlot::Footwear,
			EBharatClothingSlot::Head, EBharatClothingSlot::Face, EBharatClothingSlot::Wrist, EBharatClothingSlot::Bag };
		return Slots;
	}
}

void UBharatHealthApp::OnShown()
{
	const ABharatCharacter* Character = GetBharatCharacter();
	if (Character && Character->GetInjuries())
	{
		Character->GetInjuries()->OnInjuriesChanged.AddUniqueDynamic(this, &UBharatHealthApp::HandleChanged);
	}
}

void UBharatHealthApp::HandleChanged()
{
	Redraw();
}

UWidget* UBharatHealthApp::BuildApp(const FBharatUI& UI)
{
	const ABharatCharacter* Character = GetBharatCharacter();
	if (!Character || !Character->GetInjuries() || !Character->GetNeeds())
	{
		return UI.Para(BharatText::Get(TEXT("Common.NoCharacter")));
	}
	const UBharatContentSubsystem* Content = Sub<UBharatContentSubsystem>();
	const UBharatInjuryComponent* Injuries = Character->GetInjuries();
	auto TreatmentPrice = [Content](const TCHAR* Item) -> int64
	{
		const FBharatPriceRow* Row = Content ? Content->FindRow<FBharatPriceRow>(BharatEconomyTables::Prices, Item) : nullptr;
		return Row ? static_cast<int64>(Row->Price) : 0;
	};
	UBharatCanvas* Figure = UI.Canvas(FVector2D(120.0, 234.0), [this](FBharatPainter& P)
	{
		const ABharatCharacter* Each = GetBharatCharacter();
		if (Each && Each->GetInjuries())
		{
			UBharatHud::DrawBody(P, Each->GetInjuries()->GetBodyParts(), EBharatUIColour::Teal);
		}
	});
	UWidget* Left = UI.Sized(UI.Column({
		FBharatItem(UI.Sized(Figure, 120.f, 234.f), 0.f, HAlign_Center),
		UI.Row({ FBharatItem(UI.Icon(EBharatShape::Square, EBharatUIColour::Siren, 12.f), 0.f, HAlign_Center, VAlign_Center), UI.Small(BharatText::Get(TEXT("Body.Bleeding"))),
			FBharatItem(UI.Icon(EBharatShape::Square, EBharatUIColour::Saffron, 12.f), 0.f, HAlign_Center, VAlign_Center), UI.Small(BharatText::Get(TEXT("Body.Fracture"))) }, 6.f) }, 8.f), 190.f);

	TArray<FBharatItem> Right;
	auto Card = [&UI, &Right](const FText& Title, const FText& Effect, EBharatUIColour Mark, UWidget* Action)
	{
		Right.Add(UI.Marked(UI.Row({ FBharatItem(UI.Column({ UI.Text(Title, 15.f, EBharatUIColour::Paper, true), UI.Small(Effect) }, 2.f), 1.f), FBharatItem(Action, 0.f, HAlign_Right, VAlign_Center) }), Mark));
	};
	auto Hospital = [this, &UI, TreatmentPrice](const TCHAR* Item)
	{
		return UI.Button(BharatText::Format(TEXT("Health.Hospital"), BharatText::Rupees(TreatmentPrice(Item))), [this]()
		{
			UBharatMapSubsystem* Map = GetWorld() ? GetWorld()->GetSubsystem<UBharatMapSubsystem>() : nullptr;
			const ABharatCharacter* Me = GetBharatCharacter();
			if (Map && Me)
			{
				const TArray<FBharatMapPlace> Found = Map->Search(BharatText::Get(TEXT("Map.Safe.Hospital")).ToString(), Me->GetActorLocation(), 1);
				if (Found.Num() > 0)
				{
					Map->SetDestination(Found[0].Name, Found[0].Location);
					SetStatus(BharatText::Format(TEXT("Map.GpsSet"), Found[0].Name), false);
					return;
				}
			}
			SetStatus(BharatText::Get(TEXT("Health.NoHospitalSeen")), true);
		});
	};
	for (const FBharatBodyPartState& Part : Injuries->GetBodyParts())
	{
		const FText Name = UBharatHud::PartName(Part.Part);
		if (Part.Bleeding != EBharatBleedSeverity::None)
		{
			const bool bSevere = Part.Bleeding == EBharatBleedSeverity::Severe;
			Card(BharatText::Format(TEXT("Body.PartState"), Name, BharatText::Get(bSevere ? TEXT("Body.SevereBleeding") : TEXT("Body.Bleeding"))), BharatText::Get(TEXT("Health.BleedingEffect")), EBharatUIColour::Siren,
				UI.Button(BharatText::Get(TEXT("Health.Bandage")), [this]()
				{
					const ABharatCharacter* Each = GetBharatCharacter();
					if (Each && Each->GetInjuries())
					{
						Each->GetInjuries()->ServerUseFirstAidKit(nullptr);
						SetStatus(BharatText::Get(TEXT("Health.Bandaging")), false);
					}
				}, EBharatButtonStyle::Primary));
		}
		if (Part.bFractured)
		{
			Card(BharatText::Format(TEXT("Body.PartState"), Name, BharatText::Get(TEXT("Body.Fracture"))), BharatText::Get(TEXT("Health.FractureEffect")), EBharatUIColour::Saffron, Hospital(TEXT("hosp_fracture")));
		}
		if (Part.bHeadInjury)
		{
			Card(BharatText::Format(TEXT("Body.PartState"), Name, BharatText::Get(TEXT("Body.HeadInjury"))), BharatText::Get(TEXT("Health.HeadEffect")), EBharatUIColour::Saffron, Hospital(TEXT("hosp_head_injury")));
		}
	}
	if (Right.Num() == 0)
	{
		Right.Add(UI.Para(BharatText::Get(TEXT("Health.Fine")), EBharatUIColour::Teal, 16.f));
	}
	Right.Insert(UI.Section(BharatText::Get(TEXT("Health.Injuries"))), 0);
	Right.Add(UI.Section(BharatText::Get(TEXT("Health.Needs"))));
	TArray<FBharatItem> Tiles;
	ShownNeeds = 0;
	for (const EBharatNeed Need : ShownNeedsList())
	{
		const float Value = Character->GetNeeds()->GetNeed(Need);
		const FString Id = NeedId(Need);
		const FBharatNeedRow* Row = Content ? Content->FindRow<FBharatNeedRow>(BharatCharacterTables::Needs, FName(*Id)) : nullptr;
		const bool bLow = Row && Value < Row->LowThreshold;
		const int32 Percent = FMath::RoundToInt(Value);
		ShownNeeds = ShownNeeds * 101 + Percent;
		const FText Amount = bLow ? BharatText::Format(TEXT("Health.Low"), Percent, BharatText::Get(TEXT("Health.Advice.") + Id)) : BharatText::Format(TEXT("Health.Percent"), Percent);
		Tiles.Add(FBharatItem(UI.Box(UI.Column({ UI.Small(BharatText::Get(TEXT("Need.") + Id), EBharatUIColour::Paper, true),
			UI.Bar(Value / 100.f, bLow ? EBharatUIColour::Saffron : EBharatUIColour::Teal), UI.Small(Amount, bLow ? EBharatUIColour::Saffron : EBharatUIColour::Muted) }, 5.f), EBharatUIColour::Card, 10.f, FMargin(8.f)), 1.f));
	}
	Right.Add(UI.Row(Tiles));
	return UI.Row({ Left, FBharatItem(MainScroll(UI, UI.Column(Right)), 1.f) }, 18.f);
}

void UBharatHealthApp::Poll()
{
	const ABharatCharacter* Character = GetBharatCharacter();
	if (!Character || !Character->GetNeeds())
	{
		return;
	}
	int32 Now = 0;
	for (const EBharatNeed Need : ShownNeedsList())
	{
		Now = Now * 101 + FMath::RoundToInt(Character->GetNeeds()->GetNeed(Need));
	}
	if (Now != ShownNeeds)
	{
		Redraw();
	}
}

const TCHAR* UBharatWardrobeApp::SlotId(EBharatClothingSlot InSlot)
{
	switch (InSlot)
	{
	case EBharatClothingSlot::Top: return TEXT("top");
	case EBharatClothingSlot::Bottom: return TEXT("bottom");
	case EBharatClothingSlot::Footwear: return TEXT("footwear");
	case EBharatClothingSlot::Outerwear: return TEXT("outerwear");
	case EBharatClothingSlot::Head: return TEXT("head");
	case EBharatClothingSlot::Face: return TEXT("face");
	case EBharatClothingSlot::Wrist: return TEXT("wrist");
	default: return TEXT("bag");
	}
}

bool UBharatWardrobeApp::SlotFromId(const FString& SlotIdText, EBharatClothingSlot& OutSlot)
{
	for (const EBharatClothingSlot Each : WardrobeSlots())
	{
		if (SlotIdText.Equals(SlotId(Each), ESearchCase::IgnoreCase))
		{
			OutSlot = Each;
			return true;
		}
	}
	return false;
}

void UBharatWardrobeApp::OnShown()
{
	const ABharatCharacter* Character = GetBharatCharacter();
	if (Character && Character->GetAppearance())
	{
		Character->GetAppearance()->OnAppearanceChanged.AddUniqueDynamic(this, &UBharatWardrobeApp::HandleChanged);
	}
	if (UBharatStoreSubsystem* Store = Sub<UBharatStoreSubsystem>())
	{
		Store->OnStoreChanged.AddUniqueDynamic(this, &UBharatWardrobeApp::HandleChanged);
		Store->RefreshCatalog();
	}
}

void UBharatWardrobeApp::HandleChanged()
{
	Redraw();
}

UWidget* UBharatWardrobeApp::BuildApp(const FBharatUI& UI)
{
	const ABharatCharacter* Character = GetBharatCharacter();
	const ABharatPlayerState* State = GetBharatPlayerState();
	if (!Character || !Character->GetAppearance() || !State)
	{
		return UI.Para(BharatText::Get(TEXT("Common.NoCharacter")));
	}
	const UBharatStoreSubsystem* Store = Sub<UBharatStoreSubsystem>();
	const FName WornItem = Character->GetAppearance()->GetAppearance().GetClothing(Worn);
	TArray<UWidget*> Tabs;
	for (const EBharatClothingSlot Each : WardrobeSlots())
	{
		Tabs.Add(UI.Button(BharatText::Get(FString(TEXT("Wardrobe.Worn.")) + SlotId(Each)), [this, Each]() { Worn = Each; Redraw(); }, Each == Worn ? EBharatButtonStyle::Selected : EBharatButtonStyle::Outline));
	}
	TArray<UWidget*> Items;
	for (const FBharatAppearanceRow& Row : UBharatAppearanceLibrary::GetOptions(this, TEXT("clothing")))
	{
		EBharatClothingSlot RowSlot;
		const FName Id(*Row.Id);
		const bool bOwned = Row.bStarter || State->OwnsClothing(Id) || (Store && Store->GetOwnedCosmetics().Contains(Row.Id));
		if (!SlotFromId(Row.Slot, RowSlot) || RowSlot != Worn || !bOwned || (bPeriodOnly && !IsPeriodItem(Row.Id)))
		{
			continue;
		}
		const bool bWorn = Id == WornItem;
		Items.Add(UI.Sized(UI.Tappable(UI.Column({
			IsPeriodItem(Row.Id) ? static_cast<UWidget*>(UI.Section(BharatText::Get(TEXT("Wardrobe.Period")))) : UI.Space(1.f, 1.f),
			UI.Para(FText::FromString(Row.DisplayName), EBharatUIColour::Paper),
			UI.Small(bWorn ? BharatText::Get(TEXT("Wardrobe.Wearing")) : FText::GetEmpty(), EBharatUIColour::Teal, true) }, 2.f), [this, Id]()
		{
			const ABharatCharacter* Each = GetBharatCharacter();
			if (Each && Each->GetAppearance())
			{
				// The server checks ownership with Nakama before anyone sees it.
				Each->GetAppearance()->ServerEquipClothing(Worn, Id);
			}
		}, bWorn ? EBharatButtonStyle::Selected : EBharatButtonStyle::Row), 178.f));
	}
	const bool bEmpty = Items.Num() == 0;
	return UI.Column({
		UI.Wrap(Tabs, 6.f),
		UI.Toggle(BharatText::Get(TEXT("Wardrobe.PeriodOnly")), bPeriodOnly, [this](bool bOn) { bPeriodOnly = bOn; Redraw(); }),
		FBharatItem(MainScroll(UI, bEmpty ? static_cast<UWidget*>(UI.Para(BharatText::Get(TEXT("Wardrobe.Empty")))) : UI.Wrap(Items)), 1.f) });
}
