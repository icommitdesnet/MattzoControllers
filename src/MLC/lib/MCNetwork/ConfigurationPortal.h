#pragma once

#include "MCNetworkConfiguration.h"

bool startConfigurationPortal(const MCNetworkConfiguration *config, int controllerId, bool keepStationConnection = false);
void handleConfigurationPortal();
