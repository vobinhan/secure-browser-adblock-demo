#include "secure_browser/secure_browser.h"
#include "sdk_core/sdk_instance.h"

#include <memory>

sb_status_t sb_sdk_create(const sb_sdk_config_t*, sb_sdk_t** sdk) {
    if (!sdk) {
        return SB_ERROR_ARGUMENT;
    }
    *sdk = nullptr;
    try {
        auto instance = std::make_unique<sb_sdk>();
        *sdk = instance.release();
        return SB_OK;
    } catch (...) {
        return SB_ERROR_INTERNAL;
    }
}

void sb_sdk_destroy(sb_sdk_t* sdk) {
#ifdef SB_WITH_CEF
    if (sdk && sdk->m_runtime.isInitialized()) return;
    if (sdk) sdk->m_security->stopVerification();
#endif
    delete sdk;
}
const char* sb_sdk_version(void) { return SB_SDK_VERSION; }
