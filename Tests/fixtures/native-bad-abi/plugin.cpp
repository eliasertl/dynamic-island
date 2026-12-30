// Test-only native plugin whose C ABI table reports version 2. The host must refuse it.
#include "../../../Sdk/cpp/island_extension.h"

namespace {

void noop_view(island_widget_view* out) {
    if (out != nullptr) {
        out->error[0] = '\0';
    }
}

const island_extension_v1 g_extension = {
    sizeof(island_extension_v1),
    2u, // wrong ABI on purpose
    nullptr,
    nullptr,
    nullptr,
    nullptr,
    nullptr,
    nullptr,
    noop_view,
};

} // namespace

extern "C" __declspec(dllexport) const island_extension_v1* island_extension_query(void) {
    return &g_extension;
}
