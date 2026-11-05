#pragma once

#include "../performance/navigation_trace_session.h"

#include <QString>

#include <cstddef>
#include <deque>
#include <optional>
#include <utility>

namespace ketupaview::ui {

// Admission control for one kind of collection listing (archive or folder).
// Listings come from independent owners (page sequence, candidate probing,
// folder open), so the queue never silently drops an owner's callback:
//  - up to maxActive listings run at once;
//  - a request identical to a queued one shares that run (its callback is
//    appended and its trace operation completes as "coalesced");
//  - at most MaxQueued requests wait; the oldest is evicted beyond that and
//    its owners are told through onDropped so they can reset their state.
// Request must provide `std::vector<Callback> callbacks` and `operationId`.
template <typename Request>
class ListingRequestQueue final {
public:
    static constexpr std::size_t MaxQueued = 8;

    explicit ListingRequestQueue(int maxActive)
        : maxActive_(maxActive)
    {
    }

    // Returns the request when it may start now (counted as active);
    // otherwise it was merged or queued and nullopt is returned.
    template <typename SameListing, typename Dropped>
    [[nodiscard]] std::optional<Request> submit(Request request, SameListing sameListing,
                                                Dropped onDropped)
    {
        if (active_ < maxActive_) {
            ++active_;
            return request;
        }
        for (Request &queued : queued_) {
            if (sameListing(queued, request)) {
                for (auto &callback : request.callbacks) {
                    queued.callbacks.push_back(std::move(callback));
                }
                NavigationTraceSession::completeOperation(request.operationId,
                                                          TraceOutcome::Coalesced);
                return std::nullopt;
            }
        }
        queued_.push_back(std::move(request));
        if (queued_.size() > MaxQueued) {
            Request evicted = std::move(queued_.front());
            queued_.pop_front();
            NavigationTraceSession::completeOperation(evicted.operationId,
                                                      TraceOutcome::CancelledStale);
            onDropped(evicted);
        }
        return std::nullopt;
    }

    // Marks one active listing finished and returns the next queued request
    // to start (counted as active), if there is capacity.
    [[nodiscard]] std::optional<Request> finishOne()
    {
        --active_;
        if (queued_.empty() || active_ >= maxActive_) {
            return std::nullopt;
        }
        Request next = std::move(queued_.front());
        queued_.pop_front();
        ++active_;
        return next;
    }

    // Discards every queued (not yet running) request. Used when a new source
    // is selected: all owners reset their own listing state at that point.
    void cancelQueued() noexcept
    {
        for (const Request &queued : queued_) {
            NavigationTraceSession::completeOperation(queued.operationId,
                                                      TraceOutcome::CancelledStale);
        }
        queued_.clear();
    }

    // Delivers one listing result to every owner that shared the run.
    template <typename Callbacks, typename Result>
    static void deliver(Callbacks &callbacks, Result result)
    {
        for (std::size_t index = 0; index < callbacks.size(); ++index) {
            if (index + 1 == callbacks.size()) {
                callbacks[index](std::move(result));
            } else {
                callbacks[index](result);
            }
        }
    }

private:
    int maxActive_ = 0;
    int active_ = 0;
    std::deque<Request> queued_;
};

} // namespace ketupaview::ui
