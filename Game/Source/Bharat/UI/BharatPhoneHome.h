// The phone's home screen (design/mockups/Phone.dc.html). The game keeps running behind it.

#pragma once

#include "CoreMinimal.h"
#include "UI/BharatScreen.h"
#include "BharatPhoneHome.generated.h"

class UTexture2D;

UCLASS()
class BHARAT_API UBharatPhoneHome : public UBharatScreen
{
	GENERATED_BODY()

public:
	virtual bool IsPhoneScreen() const override { return true; }
	virtual void OnShown() override;

	struct FTile
	{
		FName App;
		EBharatUIColour Fill = EBharatUIColour::Line;
		EBharatUIColour Ink = EBharatUIColour::Paper;
	};
	/** Every app on the home screen, in order. */
	static const TArray<FTile>& Tiles();

protected:
	virtual UWidget* Build(const FBharatUI& UI) override;
	virtual void Poll() override;
	virtual EBharatUIColour GetBackground() const override { return EBharatUIColour::Clear; }

private:
	/** The chosen wallpaper, when the cosmetic's picture is in the build. */
	UTexture2D* LoadWallpaper() const;
	UWidget* BuildPhone(const FBharatUI& UI);

	UPROPERTY() TObjectPtr<UTextBlock> Clock;
	int32 ShownUnread = -1;
	int64 ShownBank = MIN_int64;
};
