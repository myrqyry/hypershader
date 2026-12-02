// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <array>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <list>
#include <memory>
#include <mutex>
#include <vector>

namespace hypershader {
using NoiseFieldKey = std::array<int, 6>;
using NoiseFieldPixels = std::vector<uint8_t>;
using NoiseFieldPtr = std::shared_ptr<const NoiseFieldPixels>;

// CPU worker lane only. Immutable pixel ownership stays independent of OBS
// graphics resources. Cache limits describe resident entries, not external
// references or transient generation allocations.
class NoiseFieldCache {
    struct Entry { NoiseFieldKey key; NoiseFieldPtr field; };
    struct Flight {
        NoiseFieldKey key;
        NoiseFieldPtr field;
        bool done = false;
        std::condition_variable cv;
    };
    const size_t maxBytes_, maxEntries_;
    size_t bytes_ = 0;
    std::mutex mutex_;
    std::list<Entry> entries_; // most recently used first
    std::list<std::shared_ptr<Flight>> flights_;
public:
    NoiseFieldCache(size_t maxBytes, size_t maxEntries)
        : maxBytes_(maxBytes), maxEntries_(maxEntries) {}

    template<class Generate>
    NoiseFieldPtr get(const NoiseFieldKey &key, Generate generate)
    {
        std::shared_ptr<Flight> flight;
        {
            std::unique_lock<std::mutex> lock(mutex_);
            for (auto it = entries_.begin(); it != entries_.end(); ++it) {
                if (it->key != key) continue;
                entries_.splice(entries_.begin(), entries_, it);
                return entries_.front().field;
            }
            for (const auto &pending : flights_) {
                if (pending->key != key) continue;
                flight = pending;
                flight->cv.wait(lock, [&] { return flight->done; });
                return flight->field;
            }
            flight = std::make_shared<Flight>();
            flight->key = key;
            flights_.push_back(flight);
        }
        NoiseFieldPtr field;
        try {
            auto pixels = generate();
            if (!pixels.empty())
                field = std::make_shared<const NoiseFieldPixels>(std::move(pixels));
        } catch (...) {
            // A failed generation must release all waiters and allow retry.
        }
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (field && maxEntries_ && field->size() <= maxBytes_) {
                // Cache allocation failure must not strand an in-flight key.
                try {
                    entries_.push_front({key, field});
                    while (entries_.size() > maxEntries_ ||
                           bytes_ > maxBytes_ - field->size()) {
                        bytes_ -= entries_.back().field->size();
                        entries_.pop_back();
                    }
                    bytes_ += field->size();
                } catch (...) {}
            }
            flight->field = field;
            flight->done = true;
            flights_.remove(flight);
        }
        flight->cv.notify_all();
        return field;
    }
};
} // namespace hypershader
