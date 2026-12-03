#pragma once

#include "include/cef_resource_request_handler.h"
#include <string>

namespace sdk {
class AdBlock;
}

CefRefPtr<CefResourceRequestHandler> createRequestHandler(
    const sdk::AdBlock& adBlock, std::string initiator);
