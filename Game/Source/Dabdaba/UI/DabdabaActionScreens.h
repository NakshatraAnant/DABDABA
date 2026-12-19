// Screens for actions on people nearby: player menu, heist crews, custody, vendor carts and the licence quiz.

#pragma once

#include "CoreMinimal.h"
#include "Law/DabdabaCrimeComponent.h"
#include "UI/DabdabaScreen.h"
#include "DabdabaActionScreens.generated.h"

class ADabdabaVendorCart;

/** What one player may do to another, from facts both clients already have. The server checks every action again. */
struct DABDABA_API FDabdabaPersonFacts
{
	bool bOfficerOnDuty = false;
	bool bTargetWanted = false;
	bool bTargetCuffed = false;
	bool bTargetIsMechanic = false;
	bool bLeadsWaitingCrew = false;
	bool bContact = false;

	/** Action ids in the order they are shown. Report and block are always there and never hidden by anything else. */
	TArray<FName> Actions() const;
};

/** The menu for one player nearby. The argument is their user id. */
UCLASS()
class DABDABA_API UDabdabaPersonScreen : public UDabdabaAppScreen
{
	GENERATED_BODY()

protected:
	virtual UWidget* BuildApp(const FDabdabaUI& UI) override;
	virtual void Poll() override;
	virtual FName GetAppName() const override { return TEXT("Person"); }
	virtual bool GoesBackToPhone() const override { return false; }

private:
	ADabdabaCharacter* FindTarget() const;
	FDabdabaPersonFacts ReadFacts(const ADabdabaCharacter* Target) const;
	void Do(FName Action);

	TArray<FName> Shown;
};

/** Heist board: plan, invite, start and leave, plus the answer to an invite. Argument "heist|leader" is an open invite. */
UCLASS()
class DABDABA_API UDabdabaHeistScreen : public UDabdabaAppScreen
{
	GENERATED_BODY()

public:
	virtual void OnShown() override;
	static bool ParseInvite(const FString& Invite, FName& OutHeist, FString& OutLeader);

protected:
	virtual UWidget* BuildApp(const FDabdabaUI& UI) override;
	virtual FName GetAppName() const override { return TEXT("Heist"); }
	virtual bool GoesBackToPhone() const override { return false; }

private:
	UFUNCTION() void HandleView(const FDabdabaHeistView& View);
};

/** Shown while cuffed or jailed: time left, bail, and going quietly. The game stays visible behind it. */
UCLASS()
class DABDABA_API UDabdabaCustodyScreen : public UDabdabaScreen
{
	GENERATED_BODY()

public:
	virtual bool IsModal() const override { return false; }

protected:
	virtual UWidget* Build(const FDabdabaUI& UI) override;
	virtual void Poll() override;
	virtual EDabdabaUIColour GetBackground() const override { return EDabdabaUIColour::Clear; }

private:
	UPROPERTY() TObjectPtr<UTextBlock> TimeLeft;
};

/** A vendor's price board. Buying repeats the price that was on screen, so a change in between is refused. */
UCLASS()
class DABDABA_API UDabdabaCartScreen : public UDabdabaAppScreen
{
	GENERATED_BODY()

public:
	void ShowCart(ADabdabaVendorCart* InCart);

protected:
	virtual UWidget* BuildApp(const FDabdabaUI& UI) override;
	virtual void Poll() override;
	virtual FName GetAppName() const override { return TEXT("Cart"); }
	virtual bool GoesBackToPhone() const override { return false; }

private:
	TWeakObjectPtr<ADabdabaVendorCart> Cart;
	uint32 BoardHash = 0;
};

/** The written test at the licence office. */
UCLASS()
class DABDABA_API UDabdabaQuizScreen : public UDabdabaAppScreen
{
	GENERATED_BODY()

public:
	void Begin(const TArray<FName>& InQuestions, int32 InSeconds);

protected:
	virtual UWidget* BuildApp(const FDabdabaUI& UI) override;
	virtual void Poll() override;
	virtual FName GetAppName() const override { return TEXT("Quiz"); }
	virtual bool GoesBackToPhone() const override { return false; }

private:
	void Send();
	UFUNCTION() void HandleFinished(bool bPassed, int32 Correct, int32 Questions);

	TArray<FName> QuestionIds;
	TArray<int32> Answers;
	double EndsAt = 0.0;
	bool bSent = false;
	bool bResult = false;
	bool bPass = false;
	int32 Right = 0;
	UPROPERTY() TObjectPtr<UTextBlock> Clock;
};
