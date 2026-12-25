#include "API/Endpoints/Status.h"

namespace tf3d::api
{

    ENDPOINT(Status, {
        ABOUT("Return the TerraForge3D API server status and API version.",
              .readOnly = true);
        OUTPUT(ApiStatus);
        HANDLER(GetApiStatus);
    });

    std::vector<Endpoint> GetStatusEndpoints()
    {
        return Endpoints<Status>();
    }

    Result<ApiStatus> GetApiStatus(const App &, const NoInput &)
    {
        return ApiStatus{};
    }

} // namespace tf3d::api
