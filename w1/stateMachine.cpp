#include "stateMachine.h"
#include <cstdio>

StateMachine::~StateMachine()
{
  for (State* state : states)
    delete state;
  states.clear();
  for (auto &transList : transitions)
    for (auto &transition : transList)
      delete transition.first;
  transitions.clear();
}

void StateMachine::act(float dt, flecs::world &ecs, flecs::entity entity)
{
  if (curStateIdx < states.size())
  {
    // Check all transitions from current state
    bool transitioned = false;
    for (const std::pair<StateTransition*, int> &transition : transitions[curStateIdx])
    {
      if (transition.first->isAvailable(ecs, entity))
      {
        printf("[STATE MACHINE] Transitioning from state %d to state %d\\n", curStateIdx, transition.second);
        states[curStateIdx]->exit();
        curStateIdx = transition.second;
        states[curStateIdx]->enter();
        transitioned = true;
        break;
      }
    }

    if (!transitioned)
    {
      // No transition, execute current state
      states[curStateIdx]->act(dt, ecs, entity);
    }
  }
  else
  {
    printf("[STATE MACHINE WARNING] curStateIdx %d >= states.size() %zu, resetting to 0\\n",
      curStateIdx, states.size());
    curStateIdx = 0;
  }
}

int StateMachine::addState(State *st)
{
  int idx = states.size();
  states.push_back(st);
  transitions.push_back(std::vector<std::pair<StateTransition*, int>>());
  return idx;
}

void StateMachine::addTransition(StateTransition *trans, int from, int to)
{
  transitions[from].push_back(std::make_pair(trans, to));
}

