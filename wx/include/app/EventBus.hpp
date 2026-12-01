#pragma once

#include <functional>
#include <typeindex>
#include <unordered_map>
#include <vector>

namespace treemk::app {

// Minimal type-safe publish/subscribe hub. Widgets and services communicate
// through events (plain structs) instead of reaching each other directly
// (plan D3). Owned by AppContext; not thread-safe (UI-thread only).
class EventBus {
public:
    template <typename Event>
    void subscribe(std::function<void(const Event&)> handler) {
        m_handlers[std::type_index(typeid(Event))].push_back(
            [h = std::move(handler)](const void* e) {
                h(*static_cast<const Event*>(e));
            });
    }

    template <typename Event>
    void publish(const Event& event) {
        auto it = m_handlers.find(std::type_index(typeid(Event)));
        if (it == m_handlers.end()) {
            return;
        }
        for (const auto& h : it->second) {
            h(&event);
        }
    }

private:
    using Erased = std::function<void(const void*)>;
    std::unordered_map<std::type_index, std::vector<Erased>> m_handlers;
};

}  // namespace treemk::app
