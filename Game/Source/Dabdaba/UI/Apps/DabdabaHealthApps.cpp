// See DabdabaHealthApps.h.

#include "UI/Apps/DabdabaHealthApps.h"

#include "Character/DabdabaAppearance.h"
#include "Character/DabdabaCharacter.h"
#include "Character/DabdabaInjuryComponent.h"
#include "Character/DabdabaNeedsComponent.h"
#include "Core/DabdabaContentSubsystem.h"
#include "Economy/DabdabaEconomyTypes.h"
#include "Engine/World.h"
#include "LiveOps/DabdabaStoreSubsystem.h"
#include "Net/DabdabaPlayerController.h"
#include "Net/DabdabaPlayerState.h"
#include "UI/DabdabaHud.h"
#include "UI/DabdabaMapSubsystem.h"
#include "UI/DabdabaUIManager.h"

namespace
{
	const TCHAR* NeedId(EDabdabaNeed Need)
	{
		switch (Need)
		{
		case EDabdabaNeed::Hunger: return TEXT("hunger");
		case EDabdabaNeed::Thirst: return TEXT("thirst");
		case EDabdabaNeed::Energy: return TEXT("energy");
		default: return TEXT("hygiene");
		}
	}

	const TArray<EDabdabaNeed>& ShownNeedsList()
	{
		static const TArray<EDabdabaNeed> Needs = { EDabdabaNeed::Hunger, EDabdabaNeed::Thirst, EDabdabaNeed::Energy, EDabdabaNeed::Hygiene };
		return Needs;
	}

	const TArray<EDabdabaClothingSlot>& WardrobeSlots()
	{
		static const TArray<EDabdabaClothingSlot> Slots = { EDabdabaClothingSlot::Top, EDabdabaClothingSlot::Bottom, EDabdabaClothingSlot::Outerwear, EDabdabaClothingSlot::Footwear,
			EDabdabaClothingSlot::Head, EDabdabaClothingSlot::Face, EDabdabaClothingSlot::Wrist, EDabdabaClothingSlot::Bag };
		return Slots;
	}
}

void UDabdabaHealthApp::OnShown()
{
	const ADabdabaCharacter* Character = GetDabdabaCharacter();
	if (Character && Character->GetInjuries())
	{
		Character->GetInjuries()->OnInjuriesChanged.AddUniqueDynamic(this, &UDabdabaHealthApp::HandleChanged);
	}
}

void UDabdabaHealthApp::HandleChanged()
{
	Redraw();
}

UWidget* UDabdabaHealthApp::BuildApp(const FDabdabaUI& UI)
{
	const ADabdabaCharacter* Character = GetDabdabaCharacter();
	if (!Character || !Character->GetInjuries() || !Character->GetNeeds())
	{
		return UI.Para(DabdabaText::Get(TEXT("Common.NoCharacter")));
	}
	const UDabdabaContentSubsystem* Content = Sub<UDabdabaContentSubsystem>();
	const UDabdabaInjuryComponent* Injuries = Character->GetInjuries();
	auto TreatmentPrice = [Content](const TCHAR* Item) -> int64
	{
		const FDabdabaPriceRow* Row = Content ? Content->FindRow<FDabdabaPriceRow>(DabdabaEconomyTables::Prices, Item) : nullptr;
		return Row ? static_cast<int64>(Row->Price) : 0;
	};
	UDabdabaCanvas* Figure = UI.Canvas(FVector2D(120.0, 234.0), [this](FDabdabaPainter& P)
	{
		const ADabdabaCharacter* Each = GetDabdabaCharacter();
		if (Each && Each->GetInjuries())
		{
			UDabdabaHud::DrawBody(P, Each->GetInjuries()->GetBodyParts(), EDabdabaUIColour::Teal);
		}
	});
	UWidget* Left = UI.Sized(UI.Column({
		FDabdabaItem(UI.Sized(Figure, 120.f, 234.f), 0.f, HAlign_Center),
		UI.Row({ FDabdabaItem(UI.Icon(EDabdabaShape::Square, EDabdabaUIColour::Siren, 12.f), 0.f, HAlign_Center, VAlign_Center), UI.Small(DabdabaText::Get(TEXT("Body.Bleeding"))),
			FDabdabaItem(UI.Icon(EDabdabaShape::Square, EDabdabaUIColour::Saffron, 12.f), 0.f, HAlign_Center, VAlign_Center), UI.Small(DabdabaText::Get(TEXT("Body.Fracture"))) }, 6.f) }, 8.f), 190.f);

	TArray<FDabdabaItem> Right;
	auto Card = [&UI, &Right](const FText& Title, const FText& Effect, EDabdabaUIColour Mark, UWidget* Action)
	{
		Right.Add(UI.Marked(UI.Row({ FDabdabaItem(UI.Column({ UI.Text(Title, 15.f, EDabdabaUIColour::Paper, true), UI.Small(Effect) }, 2.f), 1.f), FDabdabaItem(Action, 0.f, HAlign_Right, VAlign_Center) }), Mark));
	};
	auto Hospital = [this, &UI, TreatmentPrice](const TCHAR* Item)
	{
		return UI.Button(DabdabaText::Format(TEXT("Health.Hospital"), DabdabaText::Rupees(TreatmentPrice(Item))), [this]()
		{
			UDabdabaMapSubsystem* Map = GetWorld() ? GetWorld()->GetSubsystem<UDabdabaMapSubsystem>() : nullptr;
			const ADabdabaCharacter* Me = GetDabdabaCharacter();
			if (Map && Me)
			{
				const TArray<FDabdabaMapPlace> Found = Map->Search(DabdabaText::Get(TEXT("Map.Safe.Hospital")).ToString(), Me->GetActorLocation(), 1);
				if (Found.Num() > 0)
				{
					Map->SetDestination(Found[0].Name, Found[0].Location);
					SetStatus(DabdabaText::Format(TEXT("Map.GpsSet"), Found[0].Name), false);
					return;
				}
			}
			SetStatus(DabdabaText::Get(TEXT("Health.NoHospitalSeen")), true);
		});
	};
	for (const FDabdabaBodyPartState& Part : Injuries->GetBodyParts())
	{
		const FText Name = UDabdabaHud::PartName(Part.Part);
		if (Part.Bleeding != EDabdabaBleedSeverity::None)
		{
			const bool bSevere = Part.Bleeding == EDabdabaBleedSeverity::Severe;
			Card(DabdabaText::Format(TEXT("Body.PartState"), Name, DabdabaText::Get(bSevere ? TEXT("Body.SevereBleeding") : TEXT("Body.Bleeding"))), DabdabaText::Get(TEXT("Health.BleedingEffect")), EDabdabaUIColour::Siren,
				UI.Button(DabdabaText::Get(TEXT("Health.Bandage")), [this]()
				{
					const ADabdabaCharacter* Each = GetDabdabaCharacter();
					if (Each && Each->GetInjuries())
					{
						Each->GetInjuries()->ServerUseFirstAidKit(nullptr);
						SetStatus(DabdabaText::Get(TEXT("Health.Bandaging")), false);
					}
				}, EDabdabaButtonStyle::Primary));
		}
		if (Part.bFractured)
		{
			Card(DabdabaText::Format(TEXT("Body.PartState"), Name, DabdabaText::Get(TEXT("Body.Fracture"))), DabdabaText::Get(TEXT("Health.FractureEffect")), EDabdabaUIColour::Saffron, Hospital(TEXT("hosp_fracture")));
		}
		if (Part.bHeadInjury)
		{
			Card(DabdabaText::Format(TEXT("Body.PartState"), Name, DabdabaText::Get(TEXT("Body.HeadInjury"))), DabdabaText::Get(TEXT("Health.HeadEffect")), EDabdabaUIColour::Saffron, Hospital(TEXT("hosp_head_injury")));
		}
	}
	if (Right.Num() == 0)
	{
		Right.Add(UI.Para(DabdabaText::Get(TEXT("Health.Fine")), EDabdabaUIColour::Teal, 16.f));
	}
	Right.Insert(UI.Section(DabdabaText::Get(TEXT("Health.Injuries"))), 0);
	Right.Add(UI.Section(DabdabaText::Get(TEXT("Health.Needs"))));
	TArray<FDabdabaItem> Tiles;
	ShownNeeds = 0;
	for (const EDabdabaNeed Need : ShownNeedsList())
	{
		const float Value = Character->GetNeeds()->GetNeed(Need);
		const FString Id = NeedId(Need);
		const FDabdabaNeedRow* Row = Content ? Content->FindRow<FDabdabaNeedRow>(DabdabaCharacterTables::Needs, FName(*Id)) : nullptr;
		const bool bLow = Row && Value < Row->LowThreshold;
		const int32 Percent = FMath::RoundToInt(Value);
		ShownNeeds = ShownNeeds * 101 + Percent;
		const FText Amount = bLow ? DabdabaText::Format(TEXT("Health.Low"), Percent, DabdabaText::Get(TEXT("Health.Advice.") + Id)) : DabdabaText::Format(TEXT("Health.Percent"), Percent);
		Tiles.Add(FDabdabaItem(UI.Box(UI.Column({ UI.Small(DabdabaText::Get(TEXT("Need.") + Id), EDabdabaUIColour::Paper, true),
			UI.Bar(Value / 100.f, bLow ? EDabdabaUIColour::Saffron : EDabdabaUIColour::Teal), UI.Small(Amount, bLow ? EDabdabaUIColour::Saffron : EDabdabaUIColour::Muted) }, 5.f), EDabdabaUIColour::Card, 10.f, FMargin(8.f)), 1.f));
	}
	Right.Add(UI.Row(Tiles));
	return UI.Row({ Left, FDabdabaItem(MainScroll(UI, UI.Column(Right)), 1.f) }, 18.f);
}

void UDabdabaHealthApp::Poll()
{
	const ADabdabaCharacter* Character = GetDabdabaCharacter();
	if (!Character || !Character->GetNeeds())
	{
		return;
	}
	int32 Now = 0;
	for (const EDabdabaNeed Need : ShownNeedsList())
	{
		Now = Now * 101 + FMath::RoundToInt(Character->GetNeeds()->GetNeed(Need));
	}
	if (Now != ShownNeeds)
	{
		Redraw();
	}
}

const TCHAR* UDabdabaWardrobeApp::SlotId(EDabdabaClothingSlot InSlot)
{
	switch (InSlot)
	{
	case EDabdabaClothingSlot::Top: return TEXT("top");
	case EDabdabaClothingSlot::Bottom: return TEXT("bottom");
	case EDabdabaClothingSlot::Footwear: return TEXT("footwear");
	case EDabdabaClothingSlot::Outerwear: return TEXT("outerwear");
	case EDabdabaClothingSlot::Head: return TEXT("head");
	case EDabdabaClothingSlot::Face: return TEXT("face");
	case EDabdabaClothingSlot::Wrist: return TEXT("wrist");
	default: return TEXT("bag");
	}
}

bool UDabdabaWardrobeApp::SlotFromId(const FString& SlotIdText, EDabdabaClothingSlot& OutSlot)
{
	for (const EDabdabaClothingSlot Each : WardrobeSlots())
	{
		if (SlotIdText.Equals(SlotId(Each), ESearchCase::IgnoreCase))
		{
			OutSlot = Each;
			return true;
		}
	}
	return false;
}

void UDabdabaWardrobeApp::OnShown()
{
	const ADabdabaCharacter* Character = GetDabdabaCharacter();
	if (Character && Character->GetAppearance())
	{
		Character->GetAppearance()->OnAppearanceChanged.AddUniqueDynamic(this, &UDabdabaWardrobeApp::HandleChanged);
	}
	if (UDabdabaStoreSubsystem* Store = Sub<UDabdabaStoreSubsystem>())
	{
		Store->OnStoreChanged.AddUniqueDynamic(this, &UDabdabaWardrobeApp::HandleChanged);
		Store->RefreshCatalog();
	}
}

void UDabdabaWardrobeApp::HandleChanged()
{
	Redraw();
}

UWidget* UDabdabaWardrobeApp::BuildApp(const FDabdabaUI& UI)
{
	const ADabdabaCharacter* Character = GetDabdabaCharacter();
	const ADabdabaPlayerState* State = GetDabdabaPlayerState();
	if (!Character || !Character->GetAppearance() || !State)
	{
		return UI.Para(DabdabaText::Get(TEXT("Common.NoCharacter")));
	}
	const UDabdabaStoreSubsystem* Store = Sub<UDabdabaStoreSubsystem>();
	const FName WornItem = Character->GetAppearance()->GetAppearance().GetClothing(Worn);
	TArray<UWidget*> Tabs;
	for (const EDabdabaClothingSlot Each : WardrobeSlots())
	{
		Tabs.Add(UI.Button(DabdabaText::Get(FString(TEXT("Wardrobe.Worn.")) + SlotId(Each)), [this, Each]() { Worn = Each; Redraw(); }, Each == Worn ? EDabdabaButtonStyle::Selected : EDabdabaButtonStyle::Outline));
	}
	TArray<UWidget*> Items;
	for (const FDabdabaAppearanceRow& Row : UDabdabaAppearanceLibrary::GetOptions(this, TEXT("clothing")))
	{
		EDabdabaClothingSlot RowSlot;
		const FName Id(*Row.Id);
		const bool bOwned = Row.bStarter || State->OwnsClothing(Id) || (Store && Store->GetOwnedCosmetics().Contains(Row.Id));
		if (!SlotFromId(Row.Slot, RowSlot) || RowSlot != Worn || !bOwned || (bPeriodOnly && !IsPeriodItem(Row.Id)))
		{
			continue;
		}
		const bool bWorn = Id == WornItem;
		Items.Add(UI.Sized(UI.Tappable(UI.Column({
			IsPeriodItem(Row.Id) ? static_cast<UWidget*>(UI.Section(DabdabaText::Get(TEXT("Wardrobe.Period")))) : UI.Space(1.f, 1.f),
			UI.Para(FText::FromString(Row.DisplayName), EDabdabaUIColour::Paper),
			UI.Small(bWorn ? DabdabaText::Get(TEXT("Wardrobe.Wearing")) : FText::GetEmpty(), EDabdabaUIColour::Teal, true) }, 2.f), [this, Id]()
		{
			const ADabdabaCharacter* Each = GetDabdabaCharacter();
			if (Each && Each->GetAppearance())
			{
				// The server checks ownership with Nakama before anyone sees it.
				Each->GetAppearance()->ServerEquipClothing(Worn, Id);
			}
		}, bWorn ? EDabdabaButtonStyle::Selected : EDabdabaButtonStyle::Row), 178.f));
	}
	const bool bEmpty = Items.Num() == 0;
	return UI.Column({
		UI.Wrap(Tabs, 6.f),
		UI.Toggle(DabdabaText::Get(TEXT("Wardrobe.PeriodOnly")), bPeriodOnly, [this](bool bOn) { bPeriodOnly = bOn; Redraw(); }),
		FDabdabaItem(MainScroll(UI, bEmpty ? static_cast<UWidget*>(UI.Para(DabdabaText::Get(TEXT("Wardrobe.Empty")))) : UI.Wrap(Items)), 1.f) });
}
