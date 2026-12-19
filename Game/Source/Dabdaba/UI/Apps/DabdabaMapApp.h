// The full map: pan, zoom, legend, search and GPS. OpenStreetMap credit always in view; never a national boundary.

#pragma once

#include "CoreMinimal.h"
#include "UI/DabdabaScreen.h"
#include "DabdabaMapApp.generated.h"

UCLASS()
class DABDABA_API UDabdabaMapApp : public UDabdabaScreen
{
	GENERATED_BODY()

public:
	virtual bool IsPhoneScreen() const override { return true; }
	virtual void OnShown() override;
	static constexpr float MinCmPerUnit = 60.f;
	static constexpr float MaxCmPerUnit = 1500.f;

protected:
	virtual UWidget* Build(const FDabdabaUI& UI) override;
	virtual void Poll() override;
	virtual EDabdabaUIColour GetBackground() const override { return EDabdabaUIColour::Panel; }

private:
	void Zoom(float Factor);

	FString Query;
	FVector2D CentreCm = FVector2D::ZeroVector;
	float CmPerUnit = 250.f;
	bool bCentred = false;
	FVector2f DragFrom = FVector2f::ZeroVector;
	FVector2f DragLast = FVector2f::ZeroVector;
	FVector2f ViewSize = FVector2f(600.f, 360.f);
	FText Picked;
	FVector PickedAt = FVector::ZeroVector;
	bool bPicked = false;
	UPROPERTY() TObjectPtr<UDabdabaCanvas> Canvas;
};
