// Copyright CloudFort Tech.

#pragma once

#include "CoreMinimal.h"
#include "Logging/LogMacros.h"
#include "Modules/ModuleManager.h"

/** Log category for the Top leaderboard, rating and matchmaking plugin. */
TOPCLIENT_API DECLARE_LOG_CATEGORY_EXTERN(LogTopClient, Log, All);

/**
 * Module: loads nothing eagerly. HTTP requests go through the engine's own HttpManager, and the
 * token format lives in the engine-free TopWire translation unit, so there is no native library to
 * resolve and nothing to do at startup.
 */
class FTopClientModule : public FDefaultModuleImpl
{
public:
	virtual void StartupModule() override;
	virtual void ShutdownModule() override;
};
