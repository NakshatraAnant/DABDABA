// Copyright [Working title]. All rights reserved.

#include "Android/BharatPlatformBridgeAndroid.h"

#if BHARAT_PLATFORM_ANDROID

#include "Android/AndroidApplication.h"
#include "Android/AndroidJNI.h"
#include "Android/AndroidJava.h"
#include "Async/Async.h"
#include "BharatPlatformModule.h"
#include "Misc/ScopeLock.h"

namespace
{
	FBharatPlatformBridgeAndroid* GBridge = nullptr;

	jmethodID FindGameActivityMethod(JNIEnv* Env, const char* Name, const char* Signature)
	{
		jmethodID Method = FJavaWrapper::FindMethod(Env, FJavaWrapper::GameActivityClassID, Name, Signature, /*bIsOptional*/ false);
		if (!Method)
		{
			UE_LOG(LogBharatPlatformBridge, Error, TEXT("GameActivity is missing %s (BharatPlatform_UPL.xml not applied?)"), ANSI_TO_TCHAR(Name));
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

FBharatPlatformBridgeAndroid::FBharatPlatformBridgeAndroid()
{
	GBridge = this;
}

FBharatPlatformBridgeAndroid::~FBharatPlatformBridgeAndroid()
{
	if (GBridge == this)
	{
		GBridge = nullptr;
	}
}

FBharatPlatformBridgeAndroid* FBharatPlatformBridgeAndroid::Get()
{
	return GBridge;
}

int32 FBharatPlatformBridgeAndroid::NextRequestId()
{
	FScopeLock ScopeLock(&Lock);
	return ++RequestCounter;
}

void FBharatPlatformBridgeAndroid::SetAnalyticsCollectionEnabled(bool bEnabled)
{
	CallVoid("AndroidThunkJava_BharatSetAnalyticsEnabled", "(Z)V", [bEnabled](JNIEnv* Env, jmethodID Method)
	{
		FJavaWrapper::CallVoidMethod(Env, FJavaWrapper::GameActivityThis, Method, static_cast<jboolean>(bEnabled));
	});
}

void FBharatPlatformBridgeAndroid::SetConsentMode(bool bAnalyticsStorage, bool bAdPersonalisation)
{
	CallVoid("AndroidThunkJava_BharatSetConsentMode", "(ZZ)V", [=](JNIEnv* Env, jmethodID Method)
	{
		FJavaWrapper::CallVoidMethod(Env, FJavaWrapper::GameActivityThis, Method, static_cast<jboolean>(bAnalyticsStorage), static_cast<jboolean>(bAdPersonalisation));
	});
}

void FBharatPlatformBridgeAndroid::LogEvent(const FString& Name, const TMap<FString, FString>& Params)
{
	TArray<FString> Keys;
	TArray<FString> Values;
	for (const TPair<FString, FString>& Pair : Params)
	{
		Keys.Add(Pair.Key);
		Values.Add(Pair.Value);
	}
	CallVoid("AndroidThunkJava_BharatLogEvent", "(Ljava/lang/String;[Ljava/lang/String;[Ljava/lang/String;)V", [&](JNIEnv* Env, jmethodID Method)
	{
		auto JName = FJavaHelper::ToJavaString(Env, Name);
		jobjectArray JKeys = MakeStringArray(Env, Keys);
		jobjectArray JValues = MakeStringArray(Env, Values);
		FJavaWrapper::CallVoidMethod(Env, FJavaWrapper::GameActivityThis, Method, *JName, JKeys, JValues);
		Env->DeleteLocalRef(JKeys);
		Env->DeleteLocalRef(JValues);
	});
}

void FBharatPlatformBridgeAndroid::SetUserProperty(const FString& Name, const FString& Value)
{
	CallVoid("AndroidThunkJava_BharatSetUserProperty", "(Ljava/lang/String;Ljava/lang/String;)V", [&](JNIEnv* Env, jmethodID Method)
	{
		auto JName = FJavaHelper::ToJavaString(Env, Name);
		auto JValue = FJavaHelper::ToJavaString(Env, Value);
		FJavaWrapper::CallVoidMethod(Env, FJavaWrapper::GameActivityThis, Method, *JName, *JValue);
	});
}

void FBharatPlatformBridgeAndroid::SetUserId(const FString& UserId)
{
	CallVoid("AndroidThunkJava_BharatSetUserId", "(Ljava/lang/String;)V", [&](JNIEnv* Env, jmethodID Method)
	{
		auto JId = FJavaHelper::ToJavaString(Env, UserId);
		FJavaWrapper::CallVoidMethod(Env, FJavaWrapper::GameActivityThis, Method, *JId);
	});
}

void FBharatPlatformBridgeAndroid::SetCrashCollectionEnabled(bool bEnabled)
{
	CallVoid("AndroidThunkJava_BharatSetCrashEnabled", "(Z)V", [bEnabled](JNIEnv* Env, jmethodID Method)
	{
		FJavaWrapper::CallVoidMethod(Env, FJavaWrapper::GameActivityThis, Method, static_cast<jboolean>(bEnabled));
	});
}

void FBharatPlatformBridgeAndroid::CrashLog(const FString& Message)
{
	CallVoid("AndroidThunkJava_BharatCrashLog", "(Ljava/lang/String;)V", [&](JNIEnv* Env, jmethodID Method)
	{
		auto JMessage = FJavaHelper::ToJavaString(Env, Message);
		FJavaWrapper::CallVoidMethod(Env, FJavaWrapper::GameActivityThis, Method, *JMessage);
	});
}

void FBharatPlatformBridgeAndroid::SetCrashKey(const FString& Key, const FString& Value)
{
	CallVoid("AndroidThunkJava_BharatSetCrashKey", "(Ljava/lang/String;Ljava/lang/String;)V", [&](JNIEnv* Env, jmethodID Method)
	{
		auto JKey = FJavaHelper::ToJavaString(Env, Key);
		auto JValue = FJavaHelper::ToJavaString(Env, Value);
		FJavaWrapper::CallVoidMethod(Env, FJavaWrapper::GameActivityThis, Method, *JKey, *JValue);
	});
}

void FBharatPlatformBridgeAndroid::RecordNonFatal(const FString& Domain, const FString& Message)
{
	CallVoid("AndroidThunkJava_BharatRecordNonFatal", "(Ljava/lang/String;Ljava/lang/String;)V", [&](JNIEnv* Env, jmethodID Method)
	{
		auto JDomain = FJavaHelper::ToJavaString(Env, Domain);
		auto JMessage = FJavaHelper::ToJavaString(Env, Message);
		FJavaWrapper::CallVoidMethod(Env, FJavaWrapper::GameActivityThis, Method, *JDomain, *JMessage);
	});
}

void FBharatPlatformBridgeAndroid::FetchRemoteConfig(int32 MinimumFetchIntervalSeconds, FBharatRemoteConfigFetched OnFetched)
{
	const int32 RequestId = NextRequestId();
	{
		FScopeLock ScopeLock(&Lock);
		PendingRemoteConfig.Add(RequestId, OnFetched);
	}
	CallVoid("AndroidThunkJava_BharatFetchRemoteConfig", "(II)V", [=](JNIEnv* Env, jmethodID Method)
	{
		FJavaWrapper::CallVoidMethod(Env, FJavaWrapper::GameActivityThis, Method, static_cast<jint>(RequestId), static_cast<jint>(MinimumFetchIntervalSeconds));
	});
}

void FBharatPlatformBridgeAndroid::RequestIntegrityToken(const FString& Nonce, int64 CloudProjectNumber, FBharatIntegrityTokenResult OnResult)
{
	const int32 RequestId = NextRequestId();
	{
		FScopeLock ScopeLock(&Lock);
		PendingIntegrity.Add(RequestId, OnResult);
	}
	CallVoid("AndroidThunkJava_BharatRequestIntegrity", "(ILjava/lang/String;J)V", [&](JNIEnv* Env, jmethodID Method)
	{
		auto JNonce = FJavaHelper::ToJavaString(Env, Nonce);
		FJavaWrapper::CallVoidMethod(Env, FJavaWrapper::GameActivityThis, Method, static_cast<jint>(RequestId), *JNonce, static_cast<jlong>(CloudProjectNumber));
	});
}

void FBharatPlatformBridgeAndroid::RequestAgeSignals(FBharatAgeSignalsResult OnResult)
{
	const int32 RequestId = NextRequestId();
	{
		FScopeLock ScopeLock(&Lock);
		PendingAgeSignals.Add(RequestId, OnResult);
	}
	CallVoid("AndroidThunkJava_BharatRequestAgeSignals", "(I)V", [=](JNIEnv* Env, jmethodID Method)
	{
		FJavaWrapper::CallVoidMethod(Env, FJavaWrapper::GameActivityThis, Method, static_cast<jint>(RequestId));
	});
}

void FBharatPlatformBridgeAndroid::InitialiseAds(bool bPersonalisedAds, const FString& MaxContentRating)
{
	CallVoid("AndroidThunkJava_BharatInitAds", "(ZLjava/lang/String;)V", [&](JNIEnv* Env, jmethodID Method)
	{
		auto JRating = FJavaHelper::ToJavaString(Env, MaxContentRating);
		FJavaWrapper::CallVoidMethod(Env, FJavaWrapper::GameActivityThis, Method, static_cast<jboolean>(bPersonalisedAds), *JRating);
	});
}

void FBharatPlatformBridgeAndroid::LoadRewardedAd(const FString& AdUnitId, FBharatAdLoaded OnLoaded)
{
	const int32 RequestId = NextRequestId();
	{
		FScopeLock ScopeLock(&Lock);
		PendingAdLoads.Add(RequestId, OnLoaded);
	}
	CallVoid("AndroidThunkJava_BharatLoadRewarded", "(ILjava/lang/String;)V", [&](JNIEnv* Env, jmethodID Method)
	{
		auto JUnit = FJavaHelper::ToJavaString(Env, AdUnitId);
		FJavaWrapper::CallVoidMethod(Env, FJavaWrapper::GameActivityThis, Method, static_cast<jint>(RequestId), *JUnit);
	});
}

bool FBharatPlatformBridgeAndroid::IsRewardedAdReady(const FString& AdUnitId) const
{
	bool bReady = false;
	if (JNIEnv* Env = FAndroidApplication::GetJavaEnv())
	{
		if (jmethodID Method = FindGameActivityMethod(Env, "AndroidThunkJava_BharatIsRewardedReady", "(Ljava/lang/String;)Z"))
		{
			auto JUnit = FJavaHelper::ToJavaString(Env, AdUnitId);
			bReady = FJavaWrapper::CallBooleanMethod(Env, FJavaWrapper::GameActivityThis, Method, *JUnit);
		}
	}
	return bReady;
}

void FBharatPlatformBridgeAndroid::ShowRewardedAd(const FString& AdUnitId, FBharatAdFinished OnFinished)
{
	const int32 RequestId = NextRequestId();
	{
		FScopeLock ScopeLock(&Lock);
		PendingAdShows.Add(RequestId, OnFinished);
	}
	CallVoid("AndroidThunkJava_BharatShowRewarded", "(ILjava/lang/String;)V", [&](JNIEnv* Env, jmethodID Method)
	{
		auto JUnit = FJavaHelper::ToJavaString(Env, AdUnitId);
		FJavaWrapper::CallVoidMethod(Env, FJavaWrapper::GameActivityThis, Method, static_cast<jint>(RequestId), *JUnit);
	});
}

void FBharatPlatformBridgeAndroid::SetPushEnabled(bool bEnabled, const TArray<FString>& Topics)
{
	CallVoid("AndroidThunkJava_BharatSetPush", "(Z[Ljava/lang/String;)V", [&](JNIEnv* Env, jmethodID Method)
	{
		jobjectArray JTopics = MakeStringArray(Env, Topics);
		FJavaWrapper::CallVoidMethod(Env, FJavaWrapper::GameActivityThis, Method, static_cast<jboolean>(bEnabled), JTopics);
		Env->DeleteLocalRef(JTopics);
	});
}

void FBharatPlatformBridgeAndroid::HandleRemoteConfig(int32 RequestId, bool bOk, TMap<FString, FString>&& Values)
{
	FBharatRemoteConfigFetched Callback;
	{
		FScopeLock ScopeLock(&Lock);
		PendingRemoteConfig.RemoveAndCopyValue(RequestId, Callback);
	}
	AsyncTask(ENamedThreads::GameThread, [Callback, bOk, Values = MoveTemp(Values)]() { Callback.ExecuteIfBound(bOk, Values); });
}

void FBharatPlatformBridgeAndroid::HandleIntegrity(int32 RequestId, bool bOk, FString&& Token, FString&& Error)
{
	FBharatIntegrityTokenResult Callback;
	{
		FScopeLock ScopeLock(&Lock);
		PendingIntegrity.RemoveAndCopyValue(RequestId, Callback);
	}
	AsyncTask(ENamedThreads::GameThread, [Callback, bOk, Token = MoveTemp(Token), Error = MoveTemp(Error)]() { Callback.ExecuteIfBound(bOk, Token, Error); });
}

void FBharatPlatformBridgeAndroid::HandleAgeSignals(int32 RequestId, int32 Status, int32 AgeLower, int32 AgeUpper)
{
	FBharatAgeSignalsResult Callback;
	{
		FScopeLock ScopeLock(&Lock);
		PendingAgeSignals.RemoveAndCopyValue(RequestId, Callback);
	}
	// Status codes from the Java side: 0 unknown, 1 verified, 2 supervised, 3 error.
	const EBharatPlatformAgeStatus Mapped = Status == 1 ? EBharatPlatformAgeStatus::Verified
		: Status == 2 ? EBharatPlatformAgeStatus::Supervised
		: Status == 3 ? EBharatPlatformAgeStatus::Error
		: EBharatPlatformAgeStatus::Unknown;
	AsyncTask(ENamedThreads::GameThread, [Callback, Mapped, AgeLower, AgeUpper]() { Callback.ExecuteIfBound(Mapped, AgeLower, AgeUpper); });
}

void FBharatPlatformBridgeAndroid::HandleAdLoaded(int32 RequestId, bool bOk, FString&& Error)
{
	FBharatAdLoaded Callback;
	{
		FScopeLock ScopeLock(&Lock);
		PendingAdLoads.RemoveAndCopyValue(RequestId, Callback);
	}
	AsyncTask(ENamedThreads::GameThread, [Callback, bOk, Error = MoveTemp(Error)]() { Callback.ExecuteIfBound(bOk, Error); });
}

void FBharatPlatformBridgeAndroid::HandleAdFinished(int32 RequestId, bool bRewarded, FString&& ImpressionId, FString&& Error)
{
	FBharatAdFinished Callback;
	{
		FScopeLock ScopeLock(&Lock);
		PendingAdShows.RemoveAndCopyValue(RequestId, Callback);
	}
	AsyncTask(ENamedThreads::GameThread, [Callback, bRewarded, ImpressionId = MoveTemp(ImpressionId), Error = MoveTemp(Error)]()
	{
		Callback.ExecuteIfBound(bRewarded, ImpressionId, Error);
	});
}

// JNI natives declared in GameActivity by BharatPlatform_UPL.xml.

JNI_METHOD void Java_com_epicgames_unreal_GameActivity_nativeBharatOnRemoteConfig(JNIEnv* Env, jobject, jint RequestId, jboolean bOk, jobjectArray Keys, jobjectArray Values)
{
	if (FBharatPlatformBridgeAndroid* Bridge = FBharatPlatformBridgeAndroid::Get())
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

JNI_METHOD void Java_com_epicgames_unreal_GameActivity_nativeBharatOnIntegrity(JNIEnv* Env, jobject, jint RequestId, jboolean bOk, jstring Token, jstring Error)
{
	if (FBharatPlatformBridgeAndroid* Bridge = FBharatPlatformBridgeAndroid::Get())
	{
		Bridge->HandleIntegrity(RequestId, bOk == JNI_TRUE, FJavaHelper::FStringFromParam(Env, Token), FJavaHelper::FStringFromParam(Env, Error));
	}
}

JNI_METHOD void Java_com_epicgames_unreal_GameActivity_nativeBharatOnAgeSignals(JNIEnv*, jobject, jint RequestId, jint Status, jint AgeLower, jint AgeUpper)
{
	if (FBharatPlatformBridgeAndroid* Bridge = FBharatPlatformBridgeAndroid::Get())
	{
		Bridge->HandleAgeSignals(RequestId, Status, AgeLower, AgeUpper);
	}
}

JNI_METHOD void Java_com_epicgames_unreal_GameActivity_nativeBharatOnAdLoaded(JNIEnv* Env, jobject, jint RequestId, jboolean bOk, jstring Error)
{
	if (FBharatPlatformBridgeAndroid* Bridge = FBharatPlatformBridgeAndroid::Get())
	{
		Bridge->HandleAdLoaded(RequestId, bOk == JNI_TRUE, FJavaHelper::FStringFromParam(Env, Error));
	}
}

JNI_METHOD void Java_com_epicgames_unreal_GameActivity_nativeBharatOnAdFinished(JNIEnv* Env, jobject, jint RequestId, jboolean bRewarded, jstring ImpressionId, jstring Error)
{
	if (FBharatPlatformBridgeAndroid* Bridge = FBharatPlatformBridgeAndroid::Get())
	{
		Bridge->HandleAdFinished(RequestId, bRewarded == JNI_TRUE, FJavaHelper::FStringFromParam(Env, ImpressionId), FJavaHelper::FStringFromParam(Env, Error));
	}
}

#endif // BHARAT_PLATFORM_ANDROID
