#pragma once

#include <memory>

/**
 * Handle to a running read. Whoever starts a read keeps its Request.
 *
 * Destroying, cancelling or assigning over the handle stops the Git process and guarantees that none
 * of the read's callbacks run afterwards. A view that keeps its request in a member therefore
 * discards superseded results just by starting the next read:
 *
 *     m_history = repository->loadHistory(...);
 */
class [[nodiscard]] Request
{
public:
    class State;

    Request();
    explicit Request(std::shared_ptr<State> state);
    Request(Request &&other) noexcept;
    Request &operator=(Request &&other) noexcept;
    ~Request();

    void cancel();

private:
    std::shared_ptr<State> m_state;
};
