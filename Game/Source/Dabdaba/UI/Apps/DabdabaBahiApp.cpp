// See DabdabaBahiApp.h.

#include "UI/Apps/DabdabaBahiApp.h"

#include "Backend/DabdabaBackendJson.h"
#include "Character/DabdabaAppearance.h"
#include "Character/DabdabaCharacter.h"
#include "Core/DabdabaContentSubsystem.h"
#include "Dom/JsonObject.h"
#include "Engine/Font.h"
#include "Law/DabdabaGameplayHelpers.h"
#include "Materials/MaterialInterface.h"
#include "Misc/PackageName.h"
#include "Net/DabdabaPlayerController.h"
#include "Rules/DialogueRules.h"
#include "Story/DabdabaAncestorLibrary.h"
#include "Story/DabdabaStoryComponent.h"
#include "Story/DabdabaStoryDirector.h"
#include "Story/DabdabaStoryTypes.h"
#include "UI/Apps/DabdabaHistoryApp.h"
#include "UI/DabdabaUIManager.h"

namespace DabdabaBahiPrivate
{
	constexpr float PageUnits = 30.f;
	/** Ink on old paper: the palette's Ink is made for night, so this is warmer. */
	const FLinearColor InkOnPaper(0.035f, 0.02f, 0.01f);

	template <typename T>
	T* LoadIfCooked(const FString& Path)
	{
		return !Path.IsEmpty() && FPackageName::DoesPackageExist(FPackageName::ObjectPathToPackageName(Path)) ? LoadObject<T>(nullptr, *Path) : nullptr;
	}
}

namespace BahiPrivate = DabdabaBahiPrivate;

FSlateFontInfo UDabdabaBahiApp::ScriptFont(const UObject* Context, FName Script, float Units)
{
	const FSlateFontInfo Plain = UDabdabaUIStyle::Body(Units, false);
	const UDabdabaContentSubsystem* Content = DabdabaGameplay::GetContent(Context);
	const FDabdabaBahiScriptRow* Row = Content ? Content->FindRow<FDabdabaBahiScriptRow>(DabdabaStoryTables::BahiScripts, Script) : nullptr;
	UFont* Font = Row ? BahiPrivate::LoadIfCooked<UFont>(Row->Asset) : nullptr;
	return Font ? FSlateFontInfo(Font, Plain.Size) : Plain;
}

TArray<UDabdabaBahiApp::FEntry> UDabdabaBahiApp::ParseEntries(const FJsonObject& Reply)
{
	TArray<FEntry> Out;
	const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
	if (Reply.TryGetArrayField(TEXT("entries"), List))
	{
		for (const TSharedPtr<FJsonValue>& Value : *List)
		{
			const TSharedPtr<FJsonObject>* Item = nullptr;
			if (Value.IsValid() && Value->TryGetObject(Item) && Item->IsValid())
			{
				const FString Id = DabdabaBackendJson::GetString(**Item, TEXT("entry_id"));
				if (!Id.IsEmpty())
				{
					Out.Add({ FName(*Id), FDateTime::FromUnixTimestamp(DabdabaBackendJson::GetInt64(**Item, TEXT("created_ms")) / 1000) });
				}
			}
		}
	}
	return Out;
}

void UDabdabaBahiApp::OnShown()
{
	if (UDabdabaStoryComponent* Story = UDabdabaStoryComponent::Get(GetOwningPlayer()))
	{
		Story->OnStoryChanged.AddUniqueDynamic(this, &UDabdabaBahiApp::HandleStory);
	}
	bOwnPage = !Argument.IsEmpty();
	LoadOwnPage();
}

void UDabdabaBahiApp::HandleStory()
{
	Redraw();
}

void UDabdabaBahiApp::LoadOwnPage()
{
	const TSharedRef<FJsonObject> Payload = MakeShared<FJsonObject>();
	if (!Argument.IsEmpty())
	{
		Payload->SetStringField(TEXT("user_id"), Argument);
	}
	CallRpc(TEXT("bahi_page"), Payload, [this](const FJsonObject& Reply)
	{
		HeroName = DabdabaBackendJson::GetString(Reply, TEXT("hero_name"));
		Entries = ParseEntries(Reply);
		bOwnLoaded = true;
		Redraw();
	});
}

FText UDabdabaBahiApp::Words(const FString& Key) const
{
	const ADabdabaCharacter* Body = GetDabdabaCharacter();
	const UDabdabaAppearanceComponent* Look = Body ? Body->GetAppearance() : nullptr;
	const dabdaba::rules::story::EGrammar Grammar = UDabdabaAncestorLibrary::GrammarOfVoice(this, Look ? Look->GetAppearance().Voice : FName());
	return DabdabaText::Get(FString(UTF8_TO_TCHAR(dabdaba::rules::story::VariantKey(TCHAR_TO_UTF8(*Key), Grammar).c_str())));
}

UWidget* UDabdabaBahiApp::BuildApp(const FDabdabaUI& UI)
{
	if (bOwnPage)
	{
		return BuildOwnPage(UI);
	}
	const UDabdabaContentSubsystem* Content = DabdabaGameplay::GetContent(this);
	const FDabdabaBahiPageRow* Page = Content && !OpenPage.IsNone() ? Content->FindRow<FDabdabaBahiPageRow>(DabdabaStoryTables::BahiPages, OpenPage) : nullptr;
	return Page ? BuildPage(UI, *Page) : BuildList(UI);
}

UWidget* UDabdabaBahiApp::BuildList(const FDabdabaUI& UI)
{
	const UDabdabaContentSubsystem* Content = DabdabaGameplay::GetContent(this);
	const UDabdabaStoryComponent* Story = UDabdabaStoryComponent::Get(GetOwningPlayer());
	const UDabdabaStoryDirector* Director = UDabdabaStoryDirector::Get(this);
	const FDabdabaStoryView View = Story ? Story->GetView() : FDabdabaStoryView();
	TArray<FDabdabaItem> Rows = { UI.Para(DabdabaText::Get(TEXT("Story.Vow")), EDabdabaUIColour::Gold, 18.f) };

	const UDabdabaStoryMissionDefinition* Chapter = Director ? Director->GetMission(View.OpenChapter) : nullptr;
	if (Chapter)
	{
		const FString HistoryMission = Chapter->HistoryMission.ToString();
		Rows.Add(UI.Marked(UI.Row({
			FDabdabaItem(UI.Column({ UI.Text(DabdabaText::Get(Chapter->TitleKey()), 16.f, EDabdabaUIColour::Paper, true), UI.Small(DabdabaText::Get(TEXT("BahiApp.PageWaiting"))) }, 2.f), 1.f),
			FDabdabaItem(UI.Button(DabdabaText::Get(TEXT("BahiApp.Enter")), [this, HistoryMission]()
			{
				if (UDabdabaUIManager* Manager = GetManager())
				{
					Manager->OpenScreen(UDabdabaHistoryOfferScreen::StaticClass(), HistoryMission);
				}
			}, EDabdabaButtonStyle::Primary), 0.f, HAlign_Right, VAlign_Center) }), EDabdabaUIColour::Saffron));
	}
	Rows.Add(UI.Button(DabdabaText::Get(TEXT("BahiApp.OwnPage")), [this]() { bOwnPage = true; Redraw(); }));

	if (Content)
	{
		for (const FDabdabaBahiPageRow* Page : Content->GetAllRows<FDabdabaBahiPageRow>(DabdabaStoryTables::BahiPages))
		{
			const FName Id(*Page->Id);
			const bool bRead = View.Pages.Contains(Id);
			if (!bRead)
			{
				// A sealed page keeps its secret, but its year shows how long the family has been writing.
				Rows.Add(UI.Box(UI.Row({ FDabdabaItem(UI.Small(FText::FromString(Page->YearLabel)), 1.f), FDabdabaItem(UI.Small(DabdabaText::Get(TEXT("BahiApp.Sealed"))), 0.f, HAlign_Right) })));
				continue;
			}
			Rows.Add(UI.Tappable(UI.Row({
				FDabdabaItem(UI.Icon(EDabdabaShape::Diamond, EDabdabaUIColour::Gold, 16.f), 0.f, HAlign_Center, VAlign_Center),
				FDabdabaItem(UI.Column({ UI.Text(DabdabaText::Get(TEXT("Ancestor.") + Page->Ancestor), 16.f, EDabdabaUIColour::Paper, true), UI.Small(FText::FromString(Page->YearLabel)) }, 1.f), 1.f) }),
				[this, Id]() { OpenPage = Id; Redraw(); }));
		}
	}
	return MainScroll(UI, UI.Column(Rows));
}

UWidget* UDabdabaBahiApp::BuildPage(const FDabdabaUI& UI, const FDabdabaBahiPageRow& Page)
{
	const UDabdabaContentSubsystem* Content = DabdabaGameplay::GetContent(this);
	UTextBlock* Original = UI.Para(FText::FromString(Page.Original), EDabdabaUIColour::Ink, BahiPrivate::PageUnits);
	Original->SetFont(ScriptFont(this, FName(*Page.Script), BahiPrivate::PageUnits));
	Original->SetColorAndOpacity(FSlateColor(BahiPrivate::InkOnPaper));
	// Slate turns Persian and Urdu round by itself; only the edge they start from has to be said.
	Original->SetJustification(Page.Direction == TEXT("rtl") ? ETextJustify::Right : ETextJustify::Left);
	UBorder* Leaf = UI.Box(Original, EDabdabaUIColour::Paper, 4.f, FMargin(28.f, 36.f));
	const FDabdabaBahiMaterialRow* Paper = Content ? Content->FindRow<FDabdabaBahiMaterialRow>(DabdabaStoryTables::BahiMaterials, FName(*Page.Material)) : nullptr;
	if (UMaterialInterface* Material = Paper ? BahiPrivate::LoadIfCooked<UMaterialInterface>(Paper->Asset) : nullptr)
	{
		Leaf->SetBrushFromMaterial(Material);
		Leaf->SetBrushColor(FLinearColor::White);
	}
	UWidget* Translation = UI.Column({
		UI.Heading(DabdabaText::Get(TEXT("Ancestor.") + Page.Ancestor), 24.f),
		UI.Small(DabdabaText::Format(TEXT("BahiApp.Facts"), FText::FromString(Page.YearLabel), FText::FromString(Page.Language)), EDabdabaUIColour::Muted),
		UI.Para(Words(TEXT("Bahi.") + Page.Id), EDabdabaUIColour::Paper, 17.f) });
	return MainScroll(UI, UI.Column({
		FDabdabaItem(UI.Button(DabdabaText::Get(TEXT("Common.Back")), [this]() { OpenPage = NAME_None; Redraw(); }), 0.f, HAlign_Left),
		UI.Row({ FDabdabaItem(Leaf, 1.f), FDabdabaItem(Translation, 1.f) }, 20.f) }, 12.f));
}

UWidget* UDabdabaBahiApp::BuildOwnPage(const FDabdabaUI& UI)
{
	TArray<FDabdabaItem> Rows;
	if (Argument.IsEmpty())
	{
		Rows.Add(FDabdabaItem(UI.Button(DabdabaText::Get(TEXT("Common.Back")), [this]() { bOwnPage = false; Redraw(); }), 0.f, HAlign_Left));
	}
	if (!bOwnLoaded)
	{
		// When the call failed the status line above says why.
		Rows.Add(UI.Para(DabdabaText::Get(Pending > 0 ? TEXT("Common.Loading") : TEXT("BahiApp.NotRead"))));
		return UI.Column(Rows);
	}
	Rows.Add(UI.Heading(FText::FromString(HeroName), 26.f));
	Rows.Add(UI.Small(DabdabaText::Get(TEXT("BahiApp.OwnPageHelp"))));
	for (const FEntry& Entry : Entries)
	{
		Rows.Add(UI.Marked(UI.Column({ UI.Small(FText::AsDate(Entry.When)), UI.Para(Words(TEXT("OwnPage.") + Entry.Id.ToString()), EDabdabaUIColour::Paper, 16.f) }, 2.f), EDabdabaUIColour::Gold));
	}
	if (Entries.Num() == 0)
	{
		Rows.Add(UI.Para(DabdabaText::Get(TEXT("BahiApp.OwnPageEmpty"))));
	}
	return MainScroll(UI, UI.Column(Rows));
}

UWidget* UDabdabaStoryChoiceScreen::BuildApp(const FDabdabaUI& UI)
{
	const UDabdabaContentSubsystem* Content = DabdabaGameplay::GetContent(this);
	const FDabdabaStoryChoiceRow* Row = Content && !Argument.IsEmpty() ? Content->FindRow<FDabdabaStoryChoiceRow>(DabdabaStoryTables::Choices, FName(*Argument)) : nullptr;
	if (!Row)
	{
		return UI.Para(DabdabaText::Reason(TEXT("choice_not_found")));
	}
	const FString Key = TEXT("Choice.") + Row->Id;
	TArray<FDabdabaItem> Rows = { UI.Heading(DabdabaText::Get(Key), 26.f) };
	if (Row->bPermanent)
	{
		Rows.Add(UI.Para(DabdabaText::Get(TEXT("Story.Permanent")), EDabdabaUIColour::Siren));
	}
	const bool bPermanent = Row->bPermanent;
	for (const FName Option : Row->GetOptions())
	{
		const FText Label = DabdabaText::Get(Key + TEXT(".") + Option.ToString());
		Rows.Add(UI.Button(Label, [this, Option, Label, bPermanent]()
		{
			if (!bPermanent)
			{
				Choose(Option);
				return;
			}
			Confirm(Label, DabdabaText::Get(TEXT("Story.Permanent")), DabdabaText::Get(TEXT("Story.Decide")), [this, Option]() { Choose(Option); });
		}, EDabdabaButtonStyle::Outline, 52.f));
	}
	return MainScroll(UI, UI.Column(Rows, 12.f));
}

void UDabdabaStoryChoiceScreen::Choose(FName Option)
{
	if (UDabdabaStoryComponent* Story = UDabdabaStoryComponent::Get(GetOwningPlayer()))
	{
		Story->ServerChoose(Option);
	}
	Close();
}
