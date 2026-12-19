// The Bahi: the family's record, page by page, and the page the player's own life writes (docs/06_Story_campaign.md).

#pragma once

#include "CoreMinimal.h"
#include "UI/DabdabaScreen.h"
#include "DabdabaBahiApp.generated.h"

struct FDabdabaBahiPageRow;

/** Argument: empty for the player's own Bahi, or a friend's user id to read the page of their life. */
UCLASS()
class DABDABA_API UDabdabaBahiApp : public UDabdabaAppScreen
{
	GENERATED_BODY()

public:
	virtual void OnShown() override;

	/** The period letters of a page, at a size that suits the script. Falls back to the game's own font. */
	static FSlateFontInfo ScriptFont(const UObject* Context, FName Script, float Units);

	/** One entry of an own page, as bahi_page returns it. */
	struct FEntry
	{
		FName Id;
		FDateTime When;
	};
	static TArray<FEntry> ParseEntries(const FJsonObject& Reply);

protected:
	virtual UWidget* BuildApp(const FDabdabaUI& UI) override;
	virtual FName GetAppName() const override { return TEXT("Bahi"); }

private:
	UFUNCTION() void HandleStory();

	void LoadOwnPage();
	UWidget* BuildList(const FDabdabaUI& UI);
	UWidget* BuildPage(const FDabdabaUI& UI, const FDabdabaBahiPageRow& Page);
	UWidget* BuildOwnPage(const FDabdabaUI& UI);
	/** The words for this player: Hindi verbs follow the voice they chose. */
	FText Words(const FString& Key) const;

	FName OpenPage;
	bool bOwnPage = false;
	bool bOwnLoaded = false;
	FString HeroName;
	TArray<FEntry> Entries;
};

/** A choice the story offers. The argument is the choice id. The server decides whether it may still be made. */
UCLASS()
class DABDABA_API UDabdabaStoryChoiceScreen : public UDabdabaAppScreen
{
	GENERATED_BODY()

protected:
	virtual UWidget* BuildApp(const FDabdabaUI& UI) override;
	virtual FName GetAppName() const override { return TEXT("StoryChoice"); }
	virtual bool GoesBackToPhone() const override { return false; }

private:
	void Choose(FName Option);
};
