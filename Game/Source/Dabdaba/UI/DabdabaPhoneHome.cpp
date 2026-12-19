// See DabdabaPhoneHome.h.

#include "UI/DabdabaPhoneHome.h"

#include "Components/Image.h"
#include "Core/DabdabaTimeSubsystem.h"
#include "Economy/DabdabaEconomySubsystem.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Misc/PackageName.h"
#include "Net/DabdabaPlayerController.h"
#include "Phone/DabdabaPhoneComponent.h"
#include "Story/DabdabaStoryComponent.h"
#include "UI/DabdabaUIManager.h"

const TArray<UDabdabaPhoneHome::FTile>& UDabdabaPhoneHome::Tiles()
{
	using C = EDabdabaUIColour;
	static const TArray<FTile> All = {
		{ DabdabaPhoneApps::Map, C::Teal, C::Ink }, { DabdabaPhoneApps::Jobs, C::Saffron, C::Ink }, { DabdabaPhoneApps::Bank, C::Paper, C::Ink },
		{ DabdabaPhoneApps::Messages, C::PoliceBlue, C::Paper }, { DabdabaPhoneApps::Contacts, C::Line, C::Paper }, { DabdabaPhoneApps::Chirp, C::Siren, C::Ink },
		{ DabdabaPhoneApps::Taxi, C::Saffron, C::Ink }, { DabdabaPhoneApps::Food, C::Teal, C::Ink }, { DabdabaPhoneApps::Health, C::Siren, C::Ink },
		{ DabdabaPhoneApps::Kaagaz, C::Saffron, C::Ink }, { DabdabaPhoneApps::Faction, C::Line, C::Paper }, { DabdabaPhoneApps::History, C::Gold, C::Ink },
		{ DabdabaPhoneApps::Wardrobe, C::Violet, C::Paper }, { DabdabaPhoneApps::Store, C::Gold, C::Ink }, { DabdabaPhoneApps::Camera, C::Line, C::Paper },
		{ DabdabaPhoneApps::Settings, C::Line, C::Paper }, { DabdabaPhoneApps::Bahi, C::Paper, C::Ink } };
	return All;
}

void UDabdabaPhoneHome::OnShown()
{
	if (UDabdabaEconomySubsystem* Economy = Sub<UDabdabaEconomySubsystem>())
	{
		Economy->RefreshWallet();
	}
}

UTexture2D* UDabdabaPhoneHome::LoadWallpaper() const
{
	const UDabdabaPhoneComponent* Phone = UDabdabaPhoneComponent::Get(GetOwningPlayer());
	const FName Id = Phone ? Phone->GetWallpaper() : NAME_None;
	const FString Package = TEXT("/Game/UI/Wallpapers/T_") + Id.ToString();
	return !Id.IsNone() && FPackageName::DoesPackageExist(Package) ? LoadObject<UTexture2D>(nullptr, *(Package + TEXT(".T_") + Id.ToString())) : nullptr;
}

UWidget* UDabdabaPhoneHome::BuildPhone(const FDabdabaUI& UI)
{
	const UDabdabaEconomySubsystem* Economy = Sub<UDabdabaEconomySubsystem>();
	const UDabdabaPhoneComponent* Phone = UDabdabaPhoneComponent::Get(GetOwningPlayer());
	auto Open = [this](FName App)
	{
		return [this, App]()
		{
			if (UDabdabaUIManager* Manager = GetManager())
			{
				Manager->OpenApp(App, FString());
			}
		};
	};
	Clock = UI.Small(FText::GetEmpty(), EDabdabaUIColour::Paper, true);
	TArray<FDabdabaItem> Rows = { UI.Row({ FDabdabaItem(Clock.Get(), 1.f), FDabdabaItem(UI.Icon(EDabdabaShape::Phone, EDabdabaUIColour::Muted, 12.f), 0.f, HAlign_Right, VAlign_Center) }) };
	ShownBank = Economy ? Economy->GetWallet().Bank : 0;
	Rows.Add(UI.Tappable(UI.Column({
		UI.Heading(DabdabaText::Rupees(ShownBank), 22.f),
		UI.Small(DabdabaText::Format(TEXT("Phone.Balance"), DabdabaText::Gold(Economy ? Economy->GetWallet().Gold : 0)), EDabdabaUIColour::Paper) }, 0.f), Open(DabdabaPhoneApps::Bank), EDabdabaButtonStyle::Selected, FMargin(10.f, 6.f), 12.f));

	TArray<FDabdabaItem> Grid;
	// The Bahi is not an app anyone installs: it is there once the trunk has been opened.
	const UDabdabaStoryComponent* Story = UDabdabaStoryComponent::Get(GetOwningPlayer());
	const bool bBahi = Story && Story->GetView().bBahiApp;
	const TArray<FTile> All = Tiles().FilterByPredicate([bBahi](const FTile& Tile) { return bBahi || Tile.App != DabdabaPhoneApps::Bahi; });
	for (int32 First = 0; First < All.Num(); First += 3)
	{
		TArray<FDabdabaItem> Line;
		for (int32 Index = First; Index < First + 3; ++Index)
		{
			if (!All.IsValidIndex(Index))
			{
				Line.Add(FDabdabaItem(UI.Space(1.f), 1.f));
				continue;
			}
			const FTile& Tile = All[Index];
			const int32 Unread = Phone ? Phone->GetUnreadCount(Tile.App) : 0;
			const FString Key = TEXT("Phone.App.") + Tile.App.ToString();
			UWidget* Letter = UI.Box(UI.Stack({ FDabdabaItem(UI.Text(DabdabaText::Get(Key + TEXT(".Short")), 15.f, Tile.Ink, true), 0.f, HAlign_Center, VAlign_Center) }), Tile.Fill, 10.f, FMargin(0.f));
			TArray<FDabdabaItem> Stack = { FDabdabaItem(UI.Sized(Letter, 36.f, 36.f), 0.f, HAlign_Center, VAlign_Center) };
			if (Unread > 0)
			{
				Stack.Add(FDabdabaItem(UI.Box(UI.Small(FText::AsNumber(FMath::Min(Unread, 99)), EDabdabaUIColour::Ink, true), EDabdabaUIColour::Saffron, 8.f, FMargin(5.f, 0.f)), 0.f, HAlign_Right, VAlign_Top));
			}
			// The name is under every tile, so nobody has to learn the letters.
			Line.Add(FDabdabaItem(UI.Tappable(UI.Column({ UI.Stack(Stack), FDabdabaItem(UI.Small(DabdabaText::Get(Key), EDabdabaUIColour::Paper), 0.f, HAlign_Center) }, 2.f), Open(Tile.App), EDabdabaButtonStyle::Bare, FMargin(0.f, 3.f)), 1.f));
		}
		Grid.Add(UI.Row(Line, 2.f));
	}
	Rows.Add(FDabdabaItem(MainScroll(UI, UI.Column(Grid, 4.f)), 1.f));

	const TArray<FDabdabaPhoneNotificationEntry> History = Phone ? Phone->GetHistory() : TArray<FDabdabaPhoneNotificationEntry>();
	ShownUnread = Phone ? Phone->GetUnreadCount(NAME_None) : 0;
	if (History.Num() > 0)
	{
		const FDabdabaPhoneNotificationEntry* Newest = &History[0];
		for (const FDabdabaPhoneNotificationEntry& Entry : History)
		{
			Newest = Entry.Id > Newest->Id ? &Entry : Newest;
		}
		const int32 Id = Newest->Id;
		Rows.Add(UI.Tappable(UI.Column({ UI.Section(Newest->Notification.Title, EDabdabaUIColour::Teal), UI.Small(Newest->Notification.Body, EDabdabaUIColour::Paper) }, 1.f), [this, Id]()
		{
			if (UDabdabaPhoneComponent* Each = UDabdabaPhoneComponent::Get(GetOwningPlayer()))
			{
				Each->OpenNotification(Id);
			}
		}, EDabdabaButtonStyle::Row, FMargin(10.f, 6.f), 10.f));
	}
	UWidget* Content = UI.Column(Rows, 6.f);
	if (UTexture2D* Wallpaper = LoadWallpaper())
	{
		UImage* Picture = UI.Make<UImage>();
		Picture->SetBrushFromTexture(Wallpaper);
		// Dimmed, so the names of the apps stay readable on any picture.
		Picture->SetColorAndOpacity(FLinearColor(1.f, 1.f, 1.f, 0.35f));
		Content = UI.Stack({ Picture, Content });
	}
	return UI.Box(Content, EDabdabaUIColour::PhoneBody, 28.f, FMargin(12.f, 12.f), EDabdabaUIColour::Line, 3.f);
}

UWidget* UDabdabaPhoneHome::Build(const FDabdabaUI& UI)
{
	UCanvasPanel* Panel = UI.Panel();
	// Tapping anywhere outside the phone puts it away.
	UDabdabaButton* Outside = UI.Tappable(UI.Box(nullptr, EDabdabaUIColour::HudShade, 0.f), [this]() { Close(); }, EDabdabaButtonStyle::Bare, FMargin(0.f), 0.f);
	FDabdabaUI::PlaceFull(Panel, Outside, 0);
	UWidget* Words = UI.Sized(UI.Column({
		UI.Section(DabdabaText::Get(TEXT("Phone.Kicker"))),
		UI.Heading(DabdabaText::Get(TEXT("Phone.Headline")), 40.f),
		UI.Para(DabdabaText::Get(TEXT("Phone.Help"))) }, 8.f), 260.f);
	Words->SetVisibility(ESlateVisibility::HitTestInvisible);
	FDabdabaUI::Place(Panel, Words, FVector2D(0, 0.5), FVector2D(0, 0.5), FVector2D(60, 0), FVector2D::ZeroVector, 1);
	FDabdabaUI::Place(Panel, BuildPhone(UI), FVector2D(1, 0.5), FVector2D(1, 0.5), FVector2D(-70, 0), FVector2D(232, 366), 2);
	Poll();
	return Panel;
}

void UDabdabaPhoneHome::Poll()
{
	const UWorld* World = GetWorld();
	const UDabdabaTimeSubsystem* Time = World && World->IsGameWorld() ? World->GetSubsystem<UDabdabaTimeSubsystem>() : nullptr;
	if (Clock && Time)
	{
		const FDabdabaGameTime Now = Time->GetGameTime();
		Clock->SetText(FText::FromString(FString::Printf(TEXT("%02d:%02d"), Now.Hour, Now.Minute)));
	}
	const UDabdabaEconomySubsystem* Economy = Sub<UDabdabaEconomySubsystem>();
	const UDabdabaPhoneComponent* Phone = UDabdabaPhoneComponent::Get(GetOwningPlayer());
	if ((Economy && Economy->GetWallet().Bank != ShownBank) || (Phone && Phone->GetUnreadCount(NAME_None) != ShownUnread))
	{
		Redraw();
	}
}
