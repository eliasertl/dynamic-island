// Native C ABI sample extension for dynamic-island.
// Counts clicks and reports the count as the widget value.
#include "../island_extension.h"

#include <stdio.h>
#include <string.h>

namespace {

int g_count = 0;
const island_host_api* g_host = nullptr;

void copy_text(char* dest, size_t size, const char* text) {
    if (dest == nullptr || size == 0) {
        return;
    }
    if (text == nullptr) {
        dest[0] = '\0';
        return;
    }
    size_t length = strlen(text);
    if (length >= size) {
        length = size - 1;
    }
    memcpy(dest, text, length);
    dest[length] = '\0';
}

void sample_init(const island_host_api* host) {
    g_host = host;
    g_count = 0;
    if (host != nullptr && host->log != nullptr) {
        host->log(host->host, "native sample loaded");
    }
}

void sample_shutdown(void) {
    g_host = nullptr;
}

void sample_refresh(void) {
    // Nothing to fetch; the view is rebuilt on demand.
}

void sample_click(void) {
    ++g_count;
}

void sample_slider(double value) {
    (void)value;
}

int sample_action(const char* id) {
    if (id != nullptr && strcmp(id, "reset") == 0) {
        g_count = 0;
        return 0;
    }
    return -1;
}

void sample_view(island_widget_view* out) {
    if (out == nullptr) {
        return;
    }
    char number[32];
    snprintf(number, sizeof(number), "%d", g_count);
    copy_text(out->title, sizeof(out->title), "Native Sample");
    copy_text(out->value, sizeof(out->value), number);
    copy_text(out->detail, sizeof(out->detail), "C ABI v1");
    copy_text(out->symbol, sizeof(out->symbol), "settings");
    out->on = g_count % 2;
    out->slider = 0.0;
    out->has_slider = 0;
    copy_text(out->error, sizeof(out->error), "");
}

const island_extension_v1 g_extension = {
    sizeof(island_extension_v1),
    ISLAND_EXTENSION_ABI,
    sample_init,
    sample_shutdown,
    sample_refresh,
    sample_click,
    sample_slider,
    sample_action,
    sample_view,
};

} // namespace

extern "C" __declspec(dllexport) const island_extension_v1* island_extension_query(void) {
    return &g_extension;
}
