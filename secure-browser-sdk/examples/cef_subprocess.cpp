#include "include/base/cef_compiler_specific.h"
#include "include/cef_app.h"

NO_STACK_PROTECTOR int main(int argc, char** argv) {
    const int exitCode = CefExecuteProcess(CefMainArgs(argc, argv), nullptr, nullptr);
    return exitCode >= 0 ? exitCode : 1;
}
