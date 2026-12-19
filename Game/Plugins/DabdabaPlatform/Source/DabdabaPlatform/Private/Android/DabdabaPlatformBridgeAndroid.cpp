// Copyright DABDABA. All rights reserved.

#include "Android/DabdabaPlatformBridgeAndroid.h"

#if DABDABA_PLATFORM_ANDROID

#include "Android/AndroidApplication.h"
#include "Android/AndroidJNI.h"
#include "Android/AndroidJava.h"
#include "Async/Async.h"
#include "DabdabaPlatformModule.h"
#include "Misc/ScopeLock.h"

namespace
{
	FDabdabaPlatformBridgeAndroid* GBridge = nullptr;

	jmethodID FindGameActivityMethod(JNIEnv* Env, const char* Name, const char* Signature)
	{
		jmethodID Method = FJavaWrapper::FindMethod(Env, FJavaWrapper::GameActivityClassID, Name, Signature, /*bIsOptional*/ false);
		if (!Method)
		{
			UE_LOG(LogDabdabaPlatformBridge, Error, TEXT("GameActivity is missing %s (DabdabaPlatform_UPL.xml not applied?)"), ANSI_TO_TCHAR(Name));
		}
		return Method;
	}

	/** Builds a java.lang.String[]; the caller deletes the local reference. */
	jobjectArray MakeStringArray(JNIEnv* Env, const TArray<FString>& Strings)
	{
		jobjectArray Array = Env->NewObjectArray(Strings.Num(), FJavaWrapper::JavaStringClass, nullptr);
		for (int32 Index = 0; Index < Strings.Num(); ++Index)
		{
			auto JString = FJavaHelper::ToJavaString(Env, Strings[Index]);
			Env->SetObjectArrayElement(Array, Index, *JString);
		}
		return Array;
	}

	TArray<FString> ReadStringArray(JNIEnv* Env, jobjectArray Array)
	{
		TArray<FString> Out;
		if (!Array)
		{
			return Out;
		}
		const jsize Count = Env->GetArrayLength(Array);
		Out.Reserve(Count);
		for (jsize Index = 0; Index < Count; ++Index)
		{
			jstring Element = static_cast<jstring>(Env->GetObjectArrayElement(Array, Index));
			Out.Add(FJavaHelper::FStringFromLocalRef(Env, Element));
		}
		return Out;
	}

	void CallVoid(const char* Name, const char* Signature, TFunctionRef<void(JNIEnv*, jmethodID)> Call)
	{
		if (JNIEnv* Env = FAndroidApplication::GetJavaEnv())
		{
			if (jmethodID Method = FindGameActivityMethod(Env, Name, Signature))
			{
				Call(Env, Method);
			}
		}
	}
}

FDabdabaPlatformBridgeAndroid::FDabdabaPlatformBridgeAndroid()
{
	GBridge = this;
}

FDabdabaPlatformBridgeAndroid::~FDabdabaPlatformBridgeAndroid()
{
	if (GBridge == this)
	{
		GBridge = nullptr;
	}
}

FDabdabaPlatformBridgeAndroid* FDabdabaPlatformBridgeAndroid::Get()
{
	return GBridge;
}

int32 FDabdabaPlatformBridgeAndroid::NextRequestId()
{
	FScopeLock ScopeLock(&Lock);
	return ++RequestCounter;
}

void FDabdabaPlatformBridgeAndroid::SetAnalyticsCollectionEnabled(bool bEnabled)
{
	CallVoid("AndroidThunkJava_DabdabaSetAnalyticsEnabled", "(Z)V", [bEnabled](JNIEnv* Env, jmethodID Method)
	{
		FJavaWrapper::CallVoidMethod(Env, FJavaWrapper::GameActivityThis, Method, static_cast<jboolean>(bEnabled));
	});
}

void FDabdabaPlatformBridgeAndroid::SetConsentMode(bool bAnalyticsStorage, bool bAdPersonalisation)
{
	CallVoid("AndroidThunkJava_DabdabaSetConsentMode", "(ZZ)V", [=](JNIEnv* Env, jmethodID Method)
	{
		FJavaWrapper::CallVoidMethod(Env, FJavaWrapper::GameActivityThis, Method, static_cast<jboolean>(bAnalyticsStorage), static_cast<jboolean>(bAdPersonalisation));
	});
}

void FDabdabaPlatformBridgeAndroid::LogEvent(const FString& Name, const TMap<FString, FString>& Params)
{
	TArray<FString> Keys;
	TArray<FString> Values;
	for (const TPair<FString, FString>& Pair : Params)
	{
		Keys.Add(Pair.Key);
		Values.Add(Pair.Value);
	}
	CallVoid("AndroidThunkJava_DabdabaLogEvent", "(Ljava/lang/String;[Ljava/lang/String;[Ljava/lang/String;)V", [&](JNIEnv* Env, jmethodID Method)
	{
		auto JName = FJavaHelper::ToJavaString(Env, Name);
		jobjectArray JKeys = MakeStringArray(Env, Keys);
		jobjectArray JValues = MakeStringArray(Env, Values);
		FJavaWrapper::CallVoidMethod(Env, FJavaWrapper::GameActivityThis, Method, *JName, JKeys, JValues);
		Env->DeleteLocalRef(JKeys);
		Env->DeleteLocalRef(JValues);
	});
}

void FDabdabaPlatformBridgeAndroid::SetUserProperty(const FString& Name, const FString& Value)
{
	CallVoid("AndroidThunkJava_DabdabaSetUserProperty", "(Ljava/lang/String;Ljava/lang/String;)V", [&](JNIEnv* Env, jmethodID Method)
	{
		auto JName = FJavaHelper::ToJavaString(Env, Name);
		auto JValue = FJavaHelper::ToJavaString(Env, Value);
		FJavaWrapper::CallVoidMethod(Env, FJavaWrapper::GameActivityThis, Method, *JName, *JValue);
	});
}

void FDabdabaPlatformBridgeAndroid::SetUserId(const FString& UserId)
{
	CallVoid("AndroidThunkJava_DabdabaSetUserId", "(Ljava/lang/String;)V", [&](JNIEnv* Env, jmethodID Method)
	{
		auto JId = FJavaHelper::ToJavaString(Env, UserId);
		FJavaWrapper::CallVoidMethod(Env, FJavaWrapper::GameActivityThis, Method, *JId);
	});
}

void FDabdabaPlatformBridgeAndroid::SetCrashCollectionEnabled(bool bEnabled)
{
	CallVoid("AndroidThunkJava_DabdabaSetCrashEnabled", "(Z)V", [bEnabled](JNIEnv* Env, jmethodID Method)
	{
		FJavaWrapper::CallVoidMethod(Env, FJavaWrapper::GameActivityThis, Method, static_cast<jboolean>(bEnabled));
	});
}

void FDabdabaPlatformBridgeAndroid::CrashLog(const FString& Message)
{
	CallVoid("AndroidThunkJava_DabdabaCrashLog", "(Ljava/lang/String;)V", [&](JNIEnv* Env, jmethodID Method)
	{
		auto JMessage = FJavaHelper::ToJavaString(Env, Message);
		FJavaWrapper::CallVoidMethod(Env, FJavaWrapper::GameActivityThis, Method, *JMessage);
	});
}

void FDabdabaPlatformBridgeAndroid::SetCrashKey(const FString& Key, const FString& Value)
{
	CallVoid("AndroidThunkJava_DabdabaSetCrashKey", "(Ljava/lang/String;Ljava/lang/String;)V", [&](JNIEnv* Env, jmethodID Method)
	{
		auto JKey = FJavaHelper::ToJavaString(Env, Key);
		auto JValue = FJavaHelper::ToJavaString(Env, Value);
		FJavaWrapper::CallVoidMethod(Env, FJavaWrapper::GameActivityThis, Method, *JKey, *JValue);
	});
}

void FDabdabaPlatformBridgeAndroid::RecordNonFatal(const FString& Domain, const FString& Message)
{
	CallVoid("AndroidThunkJava_DabdabaRecordNonFatal", "(Ljava/lang/String;Ljava/lang/String;)V", [&](JNIEnv* Env, jmethodID Method)
	{
		auto JDomain = FJavaHelper::ToJavaString(Env, Domain);
		auto JMessage = FJavaHelper::ToJavaString(Env, Message);
		FJavaWrapper::CallVoidMethod(Env, FJavaWrapper::GameActivityThis, Method, *JDomain, *JMessage);
	});
}

void FDabdabaPlatformBridgeAndroid::FetchRemoteConfig(int32 MinimumFetchIntervalSeconds, FDabdabaRemoteConfigFetched OnFetched)
{
	const int32 RequestId = NextRequestId();
	{
		FScopeLock ScopeLock(&Lock);
		PendingRemoteConfig.Add(RequestId, OnFetched);
	}
	CallVoid("AndroidThunkJava_DabdabaFetchRemoteConfig", "(II)V", [=](JNIEnv* Env, jmethodID Method)
	{
		FJavaWrapper::CallVoidMethod(Env, FJavaWrapper::GameActivityThis, Method, static_cast<jint>(RequestId), static_cast<jint>(MinimumFetchIntervalSeconds));
	});
}

void FDabdabaPlatformBridgeAndroid::RequestIntegrityToken(const FString& Nonce, int64 CloudProjectNumber, FDabdabaIntegrityTokenResult OnResult)
{
	const int32 RequestId = NextRequestId();
	{
		FScopeLock ScopeLock(&Lock);
		PendingIntegrity.Add(RequestId, OnResult);
	}
	CallVoid("AndroidThunkJava_DabdabaRequestIntegrity", "(ILjava/lang/String;J)V", [&](JNIEnv* Env, jmethodID Method)
	{
		auto JNonce = FJavaHelper::ToJavaString(Env, Nonce);
		FJavaWrapper::CallVoidMethod(Env, FJavaWrapper::GameActivityThis, Method, static_cast<jint>(RequestId), *JNonce, static_cast<jlong>(CloudProjectNumber));
	});
}

void FDabdabaPlatformBridgeAndroid::RequestAgeSignals(FDabdabaAgeSignalsResult OnResult)
{
	const int32 RequestId = NextRequestId();
	{
		FScopeLock ScopeLock(&Lock);
		PendingAgeSignals.Add(RequestId, OnResult);
	}
	CallVoid("AndroidThunkJava_DabdabaRequestAgeSignals", "(I)V", [=](JNIEnv* Env, jmethodID Method)
	{
		FJavaWrapper::CallVoidMethod(Env, FJavaWrapper::GameActivityThis, Method, static_cast<jint>(RequestId));
	});
}

void FDabdabaPlatformBridgeAndroid::InitialiseAds(bool bPersonalisedAds, const FString& MaxContentRating)
{
	CallVoid("AndroidThunkJava_DabdabaInitAds", "(ZLjava/lang/String;)V", [&](JNIEnv* Env, jmethodID Method)
	{
		auto JRating = FJavaHelper::ToJavaString(Env, MaxContentRating);
		FJavaWrapper::CallVoidMethod(Env, FJavaWrapper::GameActivityThis, Method, static_cast<jboolean>(bPersonalisedAds), *JRating);
	});
}

void FDabdabaPlatformBridgeAndroid::LoadRewardedAd(const FString& AdUnitId, FDabdabaAdLoaded OnLoaded)
{
	const int32 RequestId = NextRequestId();
	{
		FScopeLock ScopeLock(&Lock);
		PendingAdLoads.Add(RequestId, OnLoaded);
	}
	CallVoid("AndroidThunkJava_DabdabaLoadRewarded", "(ILjava/lang/String;)V", [&](JNIEnv* Env, jmethodID Method)
	{
		auto JUnit = FJavaHelper::ToJavaString(Env, AdUnitId);
		FJavaWrapper::CallVoidMethod(Env, FJavaWrapper::GameActivityThis, Method, static_cast<jint>(RequestId), *JUnit);
	});
}

bool FDabdabaPlatformBridgeAndroid::IsRewardedAdReady(const FString& AdUnitId) const
{
	bool bReady = false;
	if (JNIEnv* Env = FAndroidApplication::GetJavaEnv())
	{
		if (jmethodID Method = FindGameActivityMethod(Env, "AndroidThunkJava_DabdabaIsRewardedReady", "(Ljava/lang/String;)Z"))
		{
			auto JUnit = FJavaHelper::ToJavaString(Env, AdUnitId);
			bReady = FJavaWrapper::CallBooleanMethod(Env, FJavaWrapper::GameActivityThis, Method, *JUnit);
		}
	}
	return bReady;
}

void FDabdabaPlatformBridgeAndroid::ShowRewardedAd(const FString& AdUnitId, FDabdabaAdFinished OnFinished)
{
	const int32 RequestId = NextRequestId();
	{
		FScopeLock ScopeLock(&Lock);
		PendingAdShows.Add(RequestId, OnFinished);
	}
	CallVoid("AndroidThunkJava_DabdabaShowRewarded", "(ILjava/lang/String;)V", [&](JNIEnv* Env, jmethodID Method)
	{
		auto JUnit = FJavaHelper::ToJavaString(Env, AdUnitId);
		FJavaWrapper::CallVoidMethod(Env, FJavaWrapper::GameActivityThis, Method, static_cast<jint>(RequestId), *JUnit);
	});
}

void FDabdabaPlatformBridgeAndroid::SetPushEnabled(bool bEnabled, const TArray<FString>& Topics)
{
	CallVoid("AndroidThunkJava_DabdabaSetPush", "(Z[Ljava/lang/String;)V", [&](JNIEnv* Env, jmethodID Method)
	{
		jobjectArray JTopics = MakeStringArray(Env, Topics);
		FJavaWrapper::CallVoidMethod(Env, FJavaWrapper::GameActivityThis, Method, static_cast<jboolean>(bEnabled), JTopics);
		Env->DeleteLocalRef(JTopics);
	});
}

void FDabdabaPlatformBridgeAndroid::HandleRemoteConfig(int32 RequestId, bool bOk, TMap<FString, FString>&& Values)
{
	FDabdabaRemoteConfigFetched Callback;
	{
		FScopeLock ScopeLock(&Lock);
		PendingRemoteConfig.RemoveAndCopyValue(RequestId, Callback);
	}
	AsyncTask(ENamedThreads::GameThread, [Callback, bOk, Values = MoveTemp(Values)]() { Callback.ExecuteIfBound(bOk, Values); });
}

void FDabdabaPlatformBridgeAndroid::HandleIntegrity(int32 RequestId, bool bOk, FString&& Token, FString&& Error)
{
	FDabdabaIntegrityTokenResult Callback;
	{
		FScopeLock ScopeLock(&Lock);
		PendingIntegrity.RemoveAndCopyValue(RequestId, Callback);
	}
	AsyncTask(ENamedThreads::GameThread, [Callback, bOk, Token = MoveTemp(Token), Error = MoveTemp(Error)]() { Callback.ExecuteIfBound(bOk, Token, Error); });
}

void FDabdabaPlatformBridgeAndroid::HandleAgeSignals(int32 RequestId, int32 Status, int32 AgeLower, int32 AgeUpper)
{
	FDabdabaAgeSignalsResult Callback;
	{
		FScopeLock ScopeLock(&Lock);
		PendingAgeSignals.RemoveAndCopyValue(RequestId, Callback);
	}
	// Status codes from the Java side: 0 unknown, 1 verified, 2 supervised, 3 error.
	const EDabdabaPlatformAgeStatus Mapped = Status == 1 ? EDabdabaPlatformAgeStatus::Verified
		: Status == 2 ? EDabdabaPlatformAgeStatus::Supervised
		: Status == 3 ? EDabdabaPlatformAgeStatus::Error
		: EDabdabaPlatformAgeStatus::Unknown;
	AsyncTask(ENamedThreads::GameThread, [Callback, Mapped, AgeLower, AgeUpper]() { Callback.ExecuteIfBound(Mapped, AgeLower, AgeUpper); });
}

void FDabdabaPlatformBridgeAndroid::HandleAdLoaded(int32 RequestId, bool bOk, FString&& Error)
{
	FDabdabaAdLoaded Callback;
	{
		FScopeLock ScopeLock(&Lock);
		PendingAdLoads.RemoveAndCopyValue(RequestId, Callback);
	}
	AsyncTask(ENamedThreads::GameThread, [Callback, bOk, Error = MoveTemp(Error)]() { Callback.ExecuteIfBound(bOk, Error); });
}

void FDabdabaPlatformBridgeAndroid::HandleAdFinished(int32 RequestId, bool bRewarded, FString&& ImpressionId, FString&& Error)
{
	FDabdabaAdFinished Callback;
	{
		FScopeLock ScopeLock(&Lock);
		PendingAdShows.RemoveAndCopyValue(RequestId, Callback);
	}
	AsyncTask(ENamedThreads::GameThread, [Callback, bRewarded, ImpressionId = MoveTemp(ImpressionId), Error = MoveTemp(Error)]()
	{
		Callback.ExecuteIfBound(bRewarded, ImpressionId, Error);
	});
}

// JNI natives declared in GameActivity by DabdabaPlatform_UPL.xml.

JNI_METHOD void Java_com_epicgames_unreal_GameActivity_nativeDabdabaOnRemoteConfig(JNIEnv* Env, jobject, jint RequestId, jboolean bOk, jobjectArray Keys, jobjectArray Values)
{
	if (FDabdabaPlatformBridgeAndroid* Bridge = FDabdabaPlatformBridgeAndroid::Get())
	{
		const TArray<FString> KeyList = ReadStringArray(Env, Keys);
		const TArray<FString> ValueList = ReadStringArray(Env, Values);
		TMap<FString, FString> Map;
		for (int32 Index = 0; Index < KeyList.Num() && Index < ValueList.Num(); ++Index)
		{
			Map.Add(KeyList[Index], ValueList[Index]);
		}
		Bridge->HandleRemoteConfig(RequestId, bOk == JNI_TRUE, MoveTemp(Map));
	}
}

JNI_METHOD void Java_com_epicgames_unreal_GameActivity_nativeDabdabaOnIntegrity(JNIEnv* Env, jobject, jint RequestId, jboolean bOk, jstring Token, jstring Error)
{
	if (FDabdabaPlatformBridgeAndroid* Bridge = FDabdabaPlatformBridgeAndroid::Get())
	{
		Bridge->HandleIntegrity(RequestId, bOk == JNI_TRUE, FJavaHelper::FStringFromParam(Env, Token), FJavaHelper::FStringFromParam(Env, Error));
	}
}

JNI_METHOD void Java_com_epicgames_unreal_GameActivity_nativeDabdabaOnAgeSignals(JNIEnv*, jobject, jint RequestId, jint Status, jint AgeLower, jint AgeUpper)
{
	if (FDabdabaPlatformBridgeAndroid* Bridge = FDabdabaPlatformBridgeAndroid::Get())
	{
		Bridge->HandleAgeSignals(RequestId, Status, AgeLower, AgeUpper);
	}
}

JNI_METHOD void Java_com_epicgames_unreal_GameActivity_nativeDabdabaOnAdLoaded(JNIEnv* Env, jobject, jint RequestId, jboolean bOk, jstring Error)
{
	if (FDabdabaPlatformBridgeAndroid* Bridge = FDabdabaPlatformBridgeAndroid::Get())
	{
		Bridge->HandleAdLoaded(RequestId, bOk == JNI_TRUE, FJavaHelper::FStringFromParam(Env, Error));
	}
}

JNI_METHOD void Java_com_epicgames_unreal_GameActivity_nativeDabdabaOnAdFinished(JNIEnv* Env, jobject, jint RequestId, jboolean bRewarded, jstring ImpressionId, jstring Error)
{
	if (FDabdabaPlatformBridgeAndroid* Bridge = FDabdabaPlatformBridgeAndroid::Get())
	{
		Bridge->HandleAdFinished(RequestId, bRewarded == JNI_TRUE, FJavaHelper::FStringFromParam(Env, ImpressionId), FJavaHelper::FStringFromParam(Env, Error));
	}
}

#endif // DABDABA_PLATFORM_ANDROID
