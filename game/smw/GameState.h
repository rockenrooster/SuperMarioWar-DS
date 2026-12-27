#pragma once

#include <cassert>
#include <cstring>
#include <new>


/// Replaces the only instance of a game state by a new one, in the same place.
template <class State> void renewState(State& state)
{
    state.~State();
    std::memset(static_cast<void*>(&state), 0, sizeof(State));  // as static memory starts
    new (&state) State();
}


class GameState {
public:
    virtual ~GameState() = default;

    virtual bool init() { return true; }
    virtual void update() = 0;
    virtual void cleanup() {}

protected:
    virtual void onEnterState() {}
    virtual void onLeaveState() {}

friend class GameStateManager;
};


class GameStateManager {
public:
    GameState* currentState = nullptr;

    void changeStateTo(GameState* newState) {
        assert(newState);
        currentState->onLeaveState();
        currentState = newState;
        currentState->onEnterState();
    }

    static GameStateManager& instance() {
        static GameStateManager gsm;
        return gsm;
    }
};
