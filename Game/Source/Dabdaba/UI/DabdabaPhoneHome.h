// The phone's home screen (design/mockups/Phone.dc.html). The game keeps running behind it.

#pragma once

#include "CoreMinimal.h"
#include "UI/DabdabaScreen.h"
#include "DabdabaPhoneHome.generated.h"

class UTexture2D;

UCLASS()
class DABDABA_API UDabdabaPhoneHome : public UDabdabaScreen
{
	GENERATED_BODY()

public:
	virtual bool IsPhoneScreen() const override { return true; }
	virtual void OnShown() override;

	struct FTile
	{
		FName App;
		EDabdabaUIColour Fill = EDabdabaUIColour::Line;
		EDabdabaUIColour Ink = EDabdabaUIColour::Paper;
	};
	/** Every app on the home screen, in order. */
	static const TArray<FTile>& Tiles();

protected:
	virtual UWidget* Build(const FDabdabaUI& UI) override;
	virtual void Poll() override;
	virtual EDabdabaUIColour GetBackground() const override { return EDabdabaUIColour::Clear; }

private:
	/** The chosen wallpaper, when the cosmetic's picture is in the build. */
	UTexture2D* LoadWallpaper() const;
	UWidget* BuildPhone(const FDabdabaUI& UI);

	UPROPERTY() TObjectPtr<UTextBlock> Clock;
	int32 ShownUnread = -1;
	int64 ShownBank = MIN_int64;
};
