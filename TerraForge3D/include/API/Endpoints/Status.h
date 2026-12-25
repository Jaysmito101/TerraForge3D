#pragma once

#include "API/Api.h"
#include "Data/VersionInfo.h"

#include <string>
#include <vector>

namespace tf3d::api
{

    struct ApiStatus {
        bool applicationAttached = true;
        std::string version      = TERR3D_VERSION_STRING;
        std::string apiVersion   = "v1";
        std::string transport    = "http";
    };

    Result<ApiStatus> GetApiStatus(const App &app, const NoInput &);

    std::vector<Endpoint> GetStatusEndpoints();

} // namespace tf3d::api
