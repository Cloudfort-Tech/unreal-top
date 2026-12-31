// Copyright CloudFort Tech.

#include "TopClient.h"

DEFINE_LOG_CATEGORY(LogTopClient);

void FTopClientModule::StartupModule()
{
	// The plugin holds no state: a UTopClient component is configured per game and per credential.
	FDefaultModuleImpl::StartupModule();
}

void FTopClientModule::ShutdownModule()
{
	FDefaultModuleImpl::ShutdownModule();
}

IMPLEMENT_MODULE(FTopClientModule, TopClient)
