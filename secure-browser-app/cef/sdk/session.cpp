#include "session.h"
#include "secure_browser/secure_browser.h"

namespace sdk {
namespace {

sb_sdk_t* createHandle() {
    sb_sdk_t* handle = nullptr;
    return sb_sdk_create(nullptr, &handle) == SB_OK ? handle : nullptr;
}

}

Session::Session() : m_handle(createHandle()), m_adBlock(m_handle.get()) {}

bool Session::isValid() const {
    return m_handle != nullptr;
}

const AdBlock& Session::getAdBlock() const {
    return m_adBlock;
}

void Session::HandleDeleter::operator()(sb_sdk_t* handle) const {
    sb_sdk_destroy(handle);
}

}
