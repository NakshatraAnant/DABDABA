// Copyright DABDABA. All rights reserved.

#pragma once

#include "Character/DabdabaAppearance.h"
#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "Rules/DialogueRules.h"

#include "DabdabaAncestorLibrary.generated.h"

struct FDabdabaAncestorRow;

/** The family in the Bahi: every ancestor's face comes from the player's own hero (docs/06_Story_campaign.md). */
UCLASS()
class DABDABA_API UDabdabaAncestorLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** The share of the hero in an ancestor's face. Equal to rules.hero_face_share in campaign.json (a test compares them). */
	static constexpr double HeroShare = 0.7;

	/** The ancestor as this hero's family would look. The same hero always gives the same face. False for an unknown id. */
	UFUNCTION(BlueprintCallable, Category = "Dabdaba|Story", meta = (WorldContext = "WorldContext"))
	static bool MakeAncestor(const UObject* WorldContext, const FDabdabaAppearance& Hero, FName AncestorId, FDabdabaAppearance& OutLook);

	static const FDabdabaAncestorRow* FindAncestor(const UObject* WorldContext, FName AncestorId);

	/** The grammar of a voice set ("feminine" or "masculine" in the appearance table). */
	static dabdaba::rules::story::EGrammar GrammarOfVoice(const UObject* WorldContext, FName VoiceId);

	/** Which of a line's two Hindi versions fits when this ancestor, or with None the hero, is the one played. */
	static dabdaba::rules::story::EGrammar GrammarOf(const UObject* WorldContext, FName VoiceId, FName AncestorId);
};
