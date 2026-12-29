#pragma once

#include "island/components/component.hpp"

#include <cstdint>
#include <string>

namespace island::components {

/// System monitor: CPU, RAM, GPU, network and disk use. Samples once per second.
class SysmonComponent final : public Component {
public:
    ~SysmonComponent() override;
    std::string_view id() const override {
        return "sysmon";
    }
    void start(ComponentServices services) override;
    void stop() override;
    Snapshot snapshot() const override;
    int next_tick_ms() const override;
    void tick() override;
    void render(ui::Renderer& renderer, const ui::RectF& rect, const ViewStyle& style) override;

private:
    void sample();
    void* query_ = nullptr;
    void* gpu_counter_ = nullptr;
    void* disk_counter_ = nullptr;
    bool gpu_ok_ = false;
    bool disk_ok_ = false;
    bool initialized_ = false;
    uint64_t last_idle_ = 0;
    uint64_t last_kernel_ = 0;
    uint64_t last_user_ = 0;
    uint64_t last_in_ = 0;
    uint64_t last_out_ = 0;
    uint64_t last_tick_ = 0;
    double cpu_percent_ = 0.0;
    double ram_percent_ = 0.0;
    double gpu_percent_ = 0.0;
    double disk_percent_ = 0.0;
    double net_down_kbps_ = 0.0;
    double net_up_kbps_ = 0.0;
};

} // namespace island::components
