// Copyright DABDABA. All rights reserved.
// Story dialogue and inherited ancestor faces.

#include "DabdabaTest.h"
#include "Rules/AncestorRules.h"
#include "Rules/DialogueRules.h"

using namespace dabdaba::rules;
using namespace dabdaba::rules::story;

namespace
{
	const std::vector<double> PresetWeights = {0.0, 0.5, 1.0, 0.4, 0.9, 0.3, 0.8, 0.2};

	FAppearance StoryHero()
	{
		FAppearance Look;
		Look.FacePreset = 4;
		Look.SkinTone = 9;
		Look.HeightCm = 180.0;
		Look.WeightKg = 80.0;
		Look.Tattoos = {"tattoo_bike_calf"};
		Look.MarkShape = "mark_leaf";
		Look.MarkSite = "mark_site_wrist";
		Look.Voice = "voice_f2";
		Look.FaceSliders = {0.3, -0.2};
		Look.Clothing[0] = "cloth_tshirt";
		return Look;
	}

	FAncestorPreset EraPreset()
	{
		FAncestorPreset P;
		P.Id = "bhanu";
		P.Gender = "masculine";
		P.EraMorphs = {0.5, 0.5, 0.5, 0.5, 0.5, 0.5, 0.5, 0.5};
		P.EraSkinTone = 5;
		P.HeightCm = 170.0;
		P.WeightKg = 60.0;
		P.Hair = "hair_shoulder_open";
		P.FacialHair = "moustache_handlebar";
		P.AgeLines = 0.1;
		P.Outfit = "cos_period_chahamana_angarkha";
		return P;
	}

	const std::vector<FMarkSite> Sites = {{"mark_site_cheek", "face", 0.62, 0.52, 0.024}, {"mark_site_wrist", "body", 0.81, 0.46, 0.02}};
}

DABDABA_TEST(Dialogue, HindiFollowsTheChosenVoice)
{
	DABDABA_CHECK_EQ(VariantKey("Line.p4_ward_03", EGrammar::Feminine), std::string("Line.p4_ward_03.F"));
	DABDABA_CHECK_EQ(VariantKey("Line.p4_ward_03", EGrammar::Masculine), std::string("Line.p4_ward_03.M"));
	DABDABA_CHECK_EQ(VoicePath("p1_call_01", "hero", "voice_f2", EGrammar::Feminine), std::string("/Game/Audio/Story/Voice/voice_f2/VO_p1_call_01_F.VO_p1_call_01_F"));
	DABDABA_CHECK_EQ(VoicePath("p1_call_02", "shanta_tai", "voice_f2", EGrammar::Feminine), std::string("/Game/Audio/Story/Voice/shanta_tai/VO_p1_call_02_F.VO_p1_call_02_F"));
}

DABDABA_TEST(Dialogue, NamesFillInSafely)
{
	DABDABA_CHECK_EQ(FillLine("{name}. {full_name}.", "Meera Devi Rao"), std::string("Meera. Meera Devi Rao."));
	DABDABA_CHECK_EQ(FillLine("I am {name}{other}", "Ravi"), std::string("I am Ravi{other}"));
	DABDABA_CHECK_EQ(FillLine("{full_name}", "{name} {name}"), std::string("{name} {name}"));
	DABDABA_CHECK_EQ(SplitName("Ravi").Family, std::string());
	DABDABA_CHECK_EQ(SplitName("Meera Devi Rao").Family, std::string("Devi Rao"));
}

DABDABA_TEST(Dialogue, SubtitlesStayLongEnoughToRead)
{
	DABDABA_CHECK_EQ(CountCharacters("\xE0\xA4\xA6\xE0\xA4\xBE"), 2);
	DABDABA_CHECK_NEAR(ReadingSeconds("No."), 1.6, 1e-9);
	DABDABA_CHECK_NEAR(ReadingSeconds(std::string(60, 'a')), 4.0, 1e-9);
	DABDABA_CHECK_NEAR(ReadingSeconds(std::string(500, 'a')), 9.0, 1e-9);
}

DABDABA_TEST(Dialogue, ASceneRunsLineByLineAndCanBeSkipped)
{
	FScenePlayer Scene;
	DABDABA_CHECK(!Scene.IsPlaying() && !Scene.IsFinished());
	Scene.Start({{"a", 2.0}, {"b", 1.0}, {"c", 3.0}});
	DABDABA_CHECK(!Scene.Advance(1.9));
	DABDABA_CHECK_EQ(Scene.Current()->LineId, std::string("a"));
	DABDABA_CHECK(Scene.Advance(0.2));
	DABDABA_CHECK_EQ(Scene.Current()->LineId, std::string("b"));
	DABDABA_CHECK(Scene.Skip());
	DABDABA_CHECK_EQ(Scene.Current()->LineId, std::string("c"));
	// A long hitch finishes the scene instead of leaving it stuck.
	DABDABA_CHECK(Scene.Advance(60.0));
	DABDABA_CHECK(Scene.IsFinished() && Scene.Current() == nullptr && !Scene.Skip());
}

DABDABA_TEST(Dialogue, ALongRecordingKeepsItsLine)
{
	FScenePlayer Scene;
	Scene.HoldCurrent(9.0); // nothing is playing yet
	Scene.Start({{"a", 2.0}, {"b", 1.0}});
	Scene.HoldCurrent(5.0);
	DABDABA_CHECK(!Scene.Advance(4.9));
	DABDABA_CHECK(Scene.Advance(0.2));
	// No recording, or one shorter than the reading time, changes nothing.
	Scene.HoldCurrent(0.0);
	DABDABA_CHECK_NEAR(Scene.Current()->Seconds, 1.0, 1e-9);
}

DABDABA_TEST(Ancestor, TheFaceIsSeventyPercentTheHero)
{
	DABDABA_CHECK_NEAR(BlendMorph(1.0, 0.0, 0.7), 0.7, 1e-9);
	DABDABA_CHECK_NEAR(BlendMorph(0.2, 0.6, 0.7), 0.32, 1e-9);
	DABDABA_CHECK_NEAR(BlendMorph(5.0, -5.0, 0.7), 0.7, 1e-9);
	const FAppearance Look = MakeAncestor(StoryHero(), EGrammar::Feminine, PresetWeights, EraPreset(), 0.7);
	const std::vector<double> HeroFace = FaceWeights(PresetWeights, StoryHero().FaceSliders);
	const std::vector<double> Face = FaceWeights(PresetWeights, Look.FaceSliders);
	for (std::size_t Index = 0; Index < Face.size(); ++Index)
	{
		DABDABA_CHECK_NEAR(Face[Index], HeroFace[Index] * 0.7 + 0.5 * 0.3, 1e-9);
		DABDABA_CHECK(Look.FaceSliders[Index] >= -1.0 && Look.FaceSliders[Index] <= 1.0);
	}
	// Closer to the hero than to the era.
	DABDABA_CHECK(FaceLikeness(Face, HeroFace) > FaceLikeness(Face, EraPreset().EraMorphs));
	DABDABA_CHECK_EQ(Look.SkinTone, 8);
	DABDABA_CHECK_NEAR(Look.HeightCm, 177.0, 1e-9);
}

DABDABA_TEST(Ancestor, TheSameHeroAlwaysGetsTheSameAncestor)
{
	const FAppearance A = MakeAncestor(StoryHero(), EGrammar::Feminine, PresetWeights, EraPreset(), 0.7);
	const FAppearance B = MakeAncestor(StoryHero(), EGrammar::Feminine, PresetWeights, EraPreset(), 0.7);
	DABDABA_CHECK(A.FaceSliders == B.FaceSliders && A.SkinTone == B.SkinTone && A.Clothing == B.Clothing && A.HeightCm == B.HeightCm);
	FAppearance Other = StoryHero();
	Other.FaceSliders = {0.1, 0.2};
	DABDABA_CHECK(MakeAncestor(Other, EGrammar::Feminine, PresetWeights, EraPreset(), 0.7).FaceSliders != A.FaceSliders);
}

DABDABA_TEST(Ancestor, TheFamilyMarkNeverMoves)
{
	FMarkSite HeroSite;
	FMarkSite Site;
	FMarkRect HeroRect;
	FMarkRect Rect;
	DABDABA_CHECK(PlaceMark(Sites, StoryHero(), HeroSite, HeroRect));
	DABDABA_CHECK_NEAR(HeroRect.MinU, 0.80, 1e-9);
	DABDABA_CHECK_NEAR(HeroRect.MaxV, 0.47, 1e-9);
	for (const bool bChild : {false, true})
	{
		FAncestorPreset Relative = EraPreset();
		Relative.bChild = bChild;
		const FAppearance Look = MakeAncestor(StoryHero(), EGrammar::Feminine, PresetWeights, Relative, 0.7);
		DABDABA_CHECK_EQ(Look.MarkShape, std::string("mark_leaf"));
		DABDABA_CHECK(PlaceMark(Sites, Look, Site, Rect));
		DABDABA_CHECK(Site.Id == HeroSite.Id && Rect.MinU == HeroRect.MinU && Rect.MinV == HeroRect.MinV && Rect.MaxU == HeroRect.MaxU && Rect.MaxV == HeroRect.MaxV);
	}
	FAppearance NoMark = StoryHero();
	NoMark.MarkSite.clear();
	DABDABA_CHECK(!PlaceMark(Sites, NoMark, Site, Rect));
}

DABDABA_TEST(Ancestor, TheRestBelongsToTheirOwnTime)
{
	FAncestorPreset Vasu = EraPreset();
	Vasu.Gender = "hero";
	const FAppearance Man = MakeAncestor(StoryHero(), EGrammar::Feminine, PresetWeights, EraPreset(), 0.7);
	DABDABA_CHECK_EQ(Man.FacialHair, std::string("moustache_handlebar"));
	DABDABA_CHECK_EQ(Man.Hair, std::string("hair_shoulder_open"));
	DABDABA_CHECK(Man.Tattoos.empty());
	DABDABA_CHECK_EQ(Man.Clothing[0], std::string("cos_period_chahamana_angarkha"));
	DABDABA_CHECK_EQ(MakeAncestor(StoryHero(), EGrammar::Feminine, PresetWeights, Vasu, 0.7).FacialHair, std::string());
	DABDABA_CHECK(GrammarFor(Vasu, EGrammar::Feminine) == EGrammar::Feminine);
	DABDABA_CHECK(GrammarFor(EraPreset(), EGrammar::Feminine) == EGrammar::Masculine);

	FAncestorPreset Kamla = EraPreset();
	Kamla.bChild = true;
	Kamla.HeightCm = 145.0;
	Kamla.WeightKg = 40.0;
	const FAppearance Child = MakeAncestor(StoryHero(), EGrammar::Masculine, PresetWeights, Kamla, 0.7);
	DABDABA_CHECK_NEAR(Child.HeightCm, 145.0, 1e-9);
	DABDABA_CHECK_EQ(Child.FacialHair, std::string());
}
