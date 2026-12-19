// Copyright DABDABA. All rights reserved.

#pragma once

#include "Logging/LogMacros.h"

/** Catch-all category; every system also declares its own LogDabdaba<System> category in its folder. */
DABDABA_API DECLARE_LOG_CATEGORY_EXTERN(LogDabdaba, Log, All);
DABDABA_API DECLARE_LOG_CATEGORY_EXTERN(LogDabdabaCore, Log, All);
