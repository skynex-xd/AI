#include "aiLibrary.h"
#include <flecs.h>
#include "ecsTypes.h"
#include "raylib.h"
#include <cfloat>
#include <cmath>

class AttackEnemyState : public State
{
public:
  void enter() const override {}
  void exit() const override {}
  void act(float/* dt*/, flecs::world &/*ecs*/, flecs::entity /*entity*/) const override {}
};

template<typename T>
T sqr(T a){ return a*a; }

template<typename T, typename U>
static float dist_sq(const T &lhs, const U &rhs) { return float(sqr(lhs.x - rhs.x) + sqr(lhs.y - rhs.y)); }

template<typename T, typename U>
static float dist(const T &lhs, const U &rhs) { return sqrtf(dist_sq(lhs, rhs)); }

template<typename T, typename U>
static int move_towards(const T &from, const U &to)
{
  int deltaX = to.x - from.x;
  int deltaY = to.y - from.y;
  if (abs(deltaX) > abs(deltaY))
    return deltaX > 0 ? EA_MOVE_RIGHT : EA_MOVE_LEFT;
  return deltaY < 0 ? EA_MOVE_UP : EA_MOVE_DOWN;
}

static int inverse_move(int move)
{
  return move == EA_MOVE_LEFT ? EA_MOVE_RIGHT :
         move == EA_MOVE_RIGHT ? EA_MOVE_LEFT :
         move == EA_MOVE_UP ? EA_MOVE_DOWN :
         move == EA_MOVE_DOWN ? EA_MOVE_UP : move;
}


template<typename Callable>
static void on_closest_enemy_pos(flecs::world &ecs, flecs::entity entity, Callable c)
{
  auto enemiesQuery = ecs.query<const Position, const Team>();
  entity.insert([&](const Position &pos, const Team &t, Action &a)
  {
    flecs::entity closestEnemy;
    float closestDist = FLT_MAX;
    Position closestPos;
    enemiesQuery.each([&](flecs::entity enemy, const Position &epos, const Team &et)
    {
      if (t.team == et.team)
        return;
      float curDist = dist(epos, pos);
      if (curDist < closestDist)
      {
        closestDist = curDist;
        closestPos = epos;
        closestEnemy = enemy;
      }
    });
    if (ecs.is_valid(closestEnemy))
      c(a, pos, closestPos);
  });
}

class MoveToEnemyState : public State
{
public:
  void enter() const override {}
  void exit() const override {}
  void act(float/* dt*/, flecs::world &ecs, flecs::entity entity) const override
  {
    on_closest_enemy_pos(ecs, entity, [&](Action &a, const Position &pos, const Position &enemy_pos)
    {
      a.action = move_towards(pos, enemy_pos);
    });
  }
};

class FleeFromEnemyState : public State
{
public:
  FleeFromEnemyState() {}
  void enter() const override {}
  void exit() const override {}
  void act(float/* dt*/, flecs::world &ecs, flecs::entity entity) const override
  {
    on_closest_enemy_pos(ecs, entity, [&](Action &a, const Position &pos, const Position &enemy_pos)
    {
      a.action = inverse_move(move_towards(pos, enemy_pos));
    });
  }
};

class PatrolState : public State
{
  float patrolDist;
public:
  PatrolState(float dist) : patrolDist(dist) {}
  void enter() const override {}
  void exit() const override {}
  void act(float/* dt*/, flecs::world &ecs, flecs::entity entity) const override
  {
    entity.insert([&](const Position &pos, const PatrolPos &ppos, Action &a)
    {
      if (dist(pos, ppos) > patrolDist)
        a.action = move_towards(pos, ppos); // do a recovery walk
      else
      {
        // do a random walk
        a.action = GetRandomValue(EA_MOVE_START, EA_MOVE_END - 1);
      }
    });
  }
};

class NopState : public State
{
public:
  void enter() const override {}
  void exit() const override {}
  void act(float/* dt*/, flecs::world &ecs, flecs::entity entity) const override {}
};

class RangedAttackState : public State
{
public:
  void enter() const override {}
  void exit() const override {}
  void act(float/* dt*/, flecs::world &ecs, flecs::entity entity) const override
  {
    on_closest_enemy_pos(ecs, entity, [&](Action &a, const Position &pos, const Position &enemy_pos)
    {
      a.action = EA_RANGED_ATTACK;
    });
  }
};

class SpawnOffspringState : public State
{
public:
  void enter() const override {}
  void exit() const override {}
  void act(float/* dt*/, flecs::world &ecs, flecs::entity entity) const override
  {
    entity.insert([&](const Hitpoints &hp, LastSpawnHP &spawn, Action &a)
    {
      // Check if HP crossed 50% threshold since last spawn
      if (hp.hitpoints < spawn.lastSpawnThreshold && spawn.lastSpawnThreshold > 0.f)
      {
        a.action = EA_SPAWN_OFFSPRING;
        spawn.lastSpawnThreshold = hp.hitpoints * 0.5f; // Next spawn at half of current HP
      }
    });
  }
};

class FollowPlayerState : public State
{
public:
  void enter() const override {}
  void exit() const override {}
  void act(float/* dt*/, flecs::world &ecs, flecs::entity entity) const override
  {
    auto playerQuery = ecs.query<const Position, const Team, const IsPlayer>();
    entity.insert([&](const Position &pos, Action &a)
    {
      playerQuery.each([&](const Position &ppos, const Team &, const IsPlayer &)
      {
        if (dist(pos, ppos) > 1.5f) // Stay close but not on top
          a.action = move_towards(pos, ppos);
        else
          a.action = EA_NOP;
      });
    });
  }
};

class HealPlayerState : public State
{
public:
  void enter() const override {}
  void exit() const override {}
  void act(float/* dt*/, flecs::world &ecs, flecs::entity entity) const override
  {
    entity.insert([&](Action &a, HealCooldown &cooldown)
    {
      a.action = EA_HEAL_ALLY;
      cooldown.turnsSinceLastHeal = 0; // Reset cooldown
    });
  }
};

class DefendPlayerState : public State
{
public:
  void enter() const override {}
  void exit() const override {}
  void act(float/* dt*/, flecs::world &ecs, flecs::entity entity) const override
  {
    // Attack the closest enemy near the player
    on_closest_enemy_pos(ecs, entity, [&](Action &a, const Position &pos, const Position &enemy_pos)
    {
      a.action = move_towards(pos, enemy_pos);
    });
  }
};

class EnemyAvailableTransition : public StateTransition
{
  float triggerDist;
public:
  EnemyAvailableTransition(float in_dist) : triggerDist(in_dist) {}
  bool isAvailable(flecs::world &ecs, flecs::entity entity) const override
  {
    auto enemiesQuery = ecs.query<const Position, const Team>();
    bool enemiesFound = false;
    entity.get([&](const Position &pos, const Team &t)
    {
      enemiesQuery.each([&](flecs::entity enemy, const Position &epos, const Team &et)
      {
        if (t.team == et.team)
          return;
        float curDist = dist(epos, pos);
        enemiesFound |= curDist <= triggerDist;
      });
    });
    return enemiesFound;
  }
};

class HitpointsLessThanTransition : public StateTransition
{
  float threshold;
public:
  HitpointsLessThanTransition(float in_thres) : threshold(in_thres) {}
  bool isAvailable(flecs::world &ecs, flecs::entity entity) const override
  {
    bool hitpointsThresholdReached = false;
    entity.get([&](const Hitpoints &hp)
    {
      hitpointsThresholdReached |= hp.hitpoints < threshold;
    });
    return hitpointsThresholdReached;
  }
};

class EnemyReachableTransition : public StateTransition
{
public:
  bool isAvailable(flecs::world &ecs, flecs::entity entity) const override
  {
    return false;
  }
};

class NegateTransition : public StateTransition
{
  const StateTransition *transition; // we own it
public:
  NegateTransition(const StateTransition *in_trans) : transition(in_trans) {}
  ~NegateTransition() override { delete transition; }

  bool isAvailable(flecs::world &ecs, flecs::entity entity) const override
  {
    return !transition->isAvailable(ecs, entity);
  }
};

class AndTransition : public StateTransition
{
  const StateTransition *lhs; // we own it
  const StateTransition *rhs; // we own it
public:
  AndTransition(const StateTransition *in_lhs, const StateTransition *in_rhs) : lhs(in_lhs), rhs(in_rhs) {}
  ~AndTransition() override
  {
    delete lhs;
    delete rhs;
  }

  bool isAvailable(flecs::world &ecs, flecs::entity entity) const override
  {
    return lhs->isAvailable(ecs, entity) && rhs->isAvailable(ecs, entity);
  }
};

class EnemyWithinRangeTransition : public StateTransition
{
  float minDist;
  float maxDist;
public:
  EnemyWithinRangeTransition(float min_d, float max_d) : minDist(min_d), maxDist(max_d) {}
  bool isAvailable(flecs::world &ecs, flecs::entity entity) const override
  {
    auto enemiesQuery = ecs.query<const Position, const Team>();
    bool inRange = false;
    entity.get([&](const Position &pos, const Team &t)
    {
      enemiesQuery.each([&](flecs::entity enemy, const Position &epos, const Team &et)
      {
        if (t.team == et.team)
          return;
        float d = dist(epos, pos);
        if (d >= minDist && d <= maxDist)
          inRange = true;
      });
    });
    return inRange;
  }
};

class PlayerLowHPTransition : public StateTransition
{
  float hpThreshold;
public:
  PlayerLowHPTransition(float threshold) : hpThreshold(threshold) {}
  bool isAvailable(flecs::world &ecs, flecs::entity entity) const override
  {
    auto playerQuery = ecs.query<const Hitpoints, const IsPlayer>();
    bool lowHP = false;
    playerQuery.each([&](const Hitpoints &hp, const IsPlayer &)
    {
      lowHP = hp.hitpoints < hpThreshold;
    });
    return lowHP;
  }
};

class HealCooldownReadyTransition : public StateTransition
{
public:
  bool isAvailable(flecs::world &ecs, flecs::entity entity) const override
  {
    bool ready = false;
    entity.insert([&](const HealCooldown &cooldown)
    {
      ready = cooldown.turnsSinceLastHeal >= cooldown.cooldownTurns;
    });
    return ready;
  }
};

class EnemyNearPlayerTransition : public StateTransition
{
  float triggerDist;
public:
  EnemyNearPlayerTransition(float dist) : triggerDist(dist) {}
  bool isAvailable(flecs::world &ecs, flecs::entity entity) const override
  {
    auto playerQuery = ecs.query<const Position, const IsPlayer>();
    auto enemiesQuery = ecs.query<const Position, const Team>();
    bool enemyNear = false;
    
    playerQuery.each([&](const Position &ppos, const IsPlayer &)
    {
      enemiesQuery.each([&](flecs::entity enemy, const Position &epos, const Team &et)
      {
        if (et.team == 0) // Skip allies
          return;
        if (dist(epos, ppos) <= triggerDist)
          enemyNear = true;
      });
    });
    return enemyNear;
  }
};

class SpawnThresholdCrossedTransition : public StateTransition
{
public:
  bool isAvailable(flecs::world &ecs, flecs::entity entity) const override
  {
    bool crossed = false;
    entity.insert([&](const Hitpoints &hp, const LastSpawnHP &spawn)
    {
      crossed = hp.hitpoints < spawn.lastSpawnThreshold && spawn.lastSpawnThreshold > 0.f;
    });
    return crossed;
  }
};

// ============================================
// CRAFTER STATES
// ============================================

class GoToEatState : public State
{
public:
  void enter() const override
  {
    printf("[CRAFTER] Entering GoToEat state\n");
  }
  void exit() const override
  {
    printf("[CRAFTER] Exiting GoToEat state\n");
  }
  void act(float, flecs::world &, flecs::entity entity) const override
  {
    entity.insert([&](const Position &pos, const CrafterLocations &locs, Action &a)
    {
      printf("[CRAFTER] GoToEat: pos(%d,%d) -> target(%d,%d)\n",
        pos.x, pos.y, locs.eatPos.x, locs.eatPos.y);
      if (pos == locs.eatPos)
        a.action = EA_NOP;
      else
        a.action = move_towards(pos, locs.eatPos);
      printf("[CRAFTER] Action set to: %d\n", a.action);
    });
  }
};

class EatState : public State
{
public:
  void enter() const override
  {
    printf("[CRAFTER] Entering Eat state\n");
  }
  void exit() const override
  {
    printf("[CRAFTER] Exiting Eat state\n");
  }
  void act(float, flecs::world &, flecs::entity entity) const override
  {
    entity.insert([&](CrafterStats &stats, Action &a)
    {
      printf("[CRAFTER] Eating: hunger %.1f->%.1f, money %.1f\n",
        stats.hunger, stats.hunger + 50.f, stats.money - 5.f);
      a.action = EA_EAT;
      stats.hunger += 40.f;
      if (stats.hunger > 100.f) stats.hunger = 100.f;
      stats.energy += 10.f;
      if (stats.energy > 100.f) stats.energy = 100.f;
    });
  }
};

class GoToBuyState : public State
{
public:
  void enter() const override {}
  void exit() const override {}
  void act(float, flecs::world &, flecs::entity entity) const override
  {
    entity.insert([&](const Position &pos, const CrafterLocations &locs, Action &a)
    {
      if (pos == locs.buyPos)
        a.action = EA_NOP;
      else
        a.action = move_towards(pos, locs.buyPos);
    });
  }
};

class BuyState : public State
{
public:
  void enter() const override {}
  void exit() const override {}
  void act(float, flecs::world &, flecs::entity entity) const override
  {
    entity.insert([&](CrafterStats &stats, Action &a)
    {
      a.action = EA_BUY;
      if (stats.money >= 10.f)
      {
        stats.money -= 10.f;
        stats.resources += 1;
      }
    });
  }
};

class GoToCraftState : public State
{
public:
  void enter() const override {}
  void exit() const override {}
  void act(float, flecs::world &, flecs::entity entity) const override
  {
    entity.insert([&](const Position &pos, const CrafterLocations &locs, Action &a)
    {
      if (pos == locs.craftPos)
        a.action = EA_NOP;
      else
        a.action = move_towards(pos, locs.craftPos);
    });
  }
};

class CraftState : public State
{
public:
  void enter() const override {}
  void exit() const override {}
  void act(float, flecs::world &, flecs::entity entity) const override
  {
    entity.insert([&](CrafterStats &stats, Action &a)
    {
      a.action = EA_CRAFT;
      if (stats.resources > 0)
      {
        stats.resources--;
        stats.craftedGoods++;
        stats.energy -= 5.f;
      }
    });
  }
};

class GoToSellState : public State
{
public:
  void enter() const override {}
  void exit() const override {}
  void act(float, flecs::world &, flecs::entity entity) const override
  {
    entity.insert([&](const Position &pos, const CrafterLocations &locs, Action &a)
    {
      if (pos == locs.sellPos)
        a.action = EA_NOP;
      else
        a.action = move_towards(pos, locs.sellPos);
    });
  }
};

class SellState : public State
{
public:
  void enter() const override {}
  void exit() const override {}
  void act(float, flecs::world &, flecs::entity entity) const override
  {
    entity.insert([&](CrafterStats &stats, Action &a)
    {
      a.action = EA_SELL;
      if (stats.craftedGoods > 0)
      {
        stats.craftedGoods--;
        stats.money += 20.f;
      }
    });
  }
};

class GoToSleepState : public State
{
public:
  void enter() const override {}
  void exit() const override {}
  void act(float, flecs::world &, flecs::entity entity) const override
  {
    entity.insert([&](const Position &pos, const CrafterLocations &locs, Action &a)
    {
      if (pos == locs.sleepPos)
        a.action = EA_NOP;
      else
        a.action = move_towards(pos, locs.sleepPos);
    });
  }
};

class FindCrafterState : public State
{
public:
  void enter() const override {}
  void exit() const override {}
  void act(float, flecs::world &ecs, flecs::entity entity) const override
  {
    auto craftersQuery = ecs.query<const Position, const IsCrafter>();
    entity.insert([&](const Position &pos, Action &a)
    {
      Position closestPos = pos;
      float closestDist = FLT_MAX;
      craftersQuery.each([&](flecs::entity other, const Position &opos, const IsCrafter &)
      {
        if (other == entity) return;
        float d = dist(pos, opos);
        if (d < closestDist)
        {
          closestDist = d;
          closestPos = opos;
        }
      });
      if (closestDist < FLT_MAX && closestDist > 1.5f)
        a.action = move_towards(pos, closestPos);
      else
        a.action = EA_NOP;
    });
  }
};

class TalkState : public State
{
public:
  void enter() const override {}
  void exit() const override {}
  void act(float, flecs::world &, flecs::entity entity) const override
  {
    entity.insert([&](Action &a)
    {
      a.action = EA_TALK;
    });
  }
};

class WanderState : public State
{
public:
  void enter() const override {}
  void exit() const override {}
  void act(float, flecs::world &, flecs::entity entity) const override
  {
    entity.insert([&](Action &a)
    {
      a.action = GetRandomValue(EA_MOVE_START, EA_MOVE_END - 1);
    });
  }
};

// ============================================
// CRAFTER TRANSITIONS
// ============================================

class HungerLowTransition : public StateTransition
{
  float threshold;
public:
  HungerLowTransition(float t) : threshold(t) {}
  bool isAvailable(flecs::world &, flecs::entity entity) const override
  {
    bool low = false;
    entity.insert([&](const CrafterStats &stats)
    {
      low = stats.hunger < threshold;      if (low)
        printf("[CRAFTER TRANSITION] Hunger LOW: %.1f < %.1f\n", stats.hunger, threshold);    });
    return low;
  }
};

class EnergyLowTransition : public StateTransition
{
  float threshold;
public:
  EnergyLowTransition(float t) : threshold(t) {}
  bool isAvailable(flecs::world &, flecs::entity entity) const override
  {
    bool low = false;
    entity.insert([&](const CrafterStats &stats)
    {
      low = stats.energy < threshold;
    });
    return low;
  }
};

class HasMoneyTransition : public StateTransition
{
  float minMoney;
public:
  HasMoneyTransition(float m) : minMoney(m) {}
  bool isAvailable(flecs::world &, flecs::entity entity) const override
  {
    bool hasMoney = false;
    entity.insert([&](const CrafterStats &stats)
    {
      hasMoney = stats.money >= minMoney;
    });
    return hasMoney;
  }
};

class HasResourcesTransition : public StateTransition
{
public:
  bool isAvailable(flecs::world &, flecs::entity entity) const override
  {
    bool hasRes = false;
    entity.insert([&](const CrafterStats &stats)
    {
      hasRes = stats.resources > 0;
    });
    return hasRes;
  }
};

class HasGoodsTransition : public StateTransition
{
public:
  bool isAvailable(flecs::world &, flecs::entity entity) const override
  {
    bool hasGoods = false;
    entity.insert([&](const CrafterStats &stats)
    {
      hasGoods = stats.craftedGoods > 0;
    });
    return hasGoods;
  }
};

class AtLocationTransition : public StateTransition
{
  Position target;
public:
  AtLocationTransition(Position t) : target(t) {}
  bool isAvailable(flecs::world &, flecs::entity entity) const override
  {
    bool atLoc = false;
    entity.insert([&](const Position &pos)
    {
      atLoc = (pos == target);
    });
    return atLoc;
  }
};

class OtherCrafterNearbyTransition : public StateTransition
{
  float distance;
public:
  OtherCrafterNearbyTransition(float d) : distance(d) {}
  bool isAvailable(flecs::world &ecs, flecs::entity entity) const override
  {
    auto craftersQuery = ecs.query<const Position, const IsCrafter>();
    bool nearby = false;
    entity.insert([&](const Position &pos)
    {
      craftersQuery.each([&](flecs::entity other, const Position &opos, const IsCrafter &)
      {
        if (other == entity) return;
        if (dist(pos, opos) <= distance)
          nearby = true;
      });
    });
    return nearby;
  }
};


// states
State *create_attack_enemy_state()
{
  return new AttackEnemyState();
}
State *create_move_to_enemy_state()
{
  return new MoveToEnemyState();
}

State *create_flee_from_enemy_state()
{
  return new FleeFromEnemyState();
}


State *create_patrol_state(float patrol_dist)
{
  return new PatrolState(patrol_dist);
}

State *create_nop_state()
{
  return new NopState();
}

// transitions
StateTransition *create_enemy_available_transition(float dist)
{
  return new EnemyAvailableTransition(dist);
}

StateTransition *create_enemy_reachable_transition()
{
  return new EnemyReachableTransition();
}

StateTransition *create_hitpoints_less_than_transition(float thres)
{
  return new HitpointsLessThanTransition(thres);
}

StateTransition *create_negate_transition(StateTransition *in)
{
  return new NegateTransition(in);
}
StateTransition *create_and_transition(StateTransition *lhs, StateTransition *rhs)
{
  return new AndTransition(lhs, rhs);
}

State *create_ranged_attack_state()
{
  return new RangedAttackState();
}

State *create_spawn_offspring_state()
{
  return new SpawnOffspringState();
}

State *create_follow_player_state()
{
  return new FollowPlayerState();
}

State *create_heal_player_state()
{
  return new HealPlayerState();
}

State *create_defend_player_state()
{
  return new DefendPlayerState();
}

StateTransition *create_enemy_within_range_transition(float min_dist, float max_dist)
{
  return new EnemyWithinRangeTransition(min_dist, max_dist);
}

StateTransition *create_player_low_hp_transition(float hp_threshold)
{
  return new PlayerLowHPTransition(hp_threshold);
}

StateTransition *create_heal_cooldown_ready_transition()
{
  return new HealCooldownReadyTransition();
}

StateTransition *create_enemy_near_player_transition(float dist)
{
  return new EnemyNearPlayerTransition(dist);
}

StateTransition *create_spawn_threshold_crossed_transition()
{
  return new SpawnThresholdCrossedTransition();
}

// Crafter state factories
State *create_go_to_eat_state()
{
  return new GoToEatState();
}

State *create_eat_state()
{
  return new EatState();
}

State *create_go_to_buy_state()
{
  return new GoToBuyState();
}

State *create_buy_state()
{
  return new BuyState();
}

State *create_go_to_craft_state()
{
  return new GoToCraftState();
}

State *create_craft_state()
{
  return new CraftState();
}

State *create_go_to_sell_state()
{
  return new GoToSellState();
}

State *create_sell_state()
{
  return new SellState();
}

State *create_go_to_sleep_state()
{
  return new GoToSleepState();
}

State *create_find_crafter_state()
{
  return new FindCrafterState();
}

State *create_talk_state()
{
  return new TalkState();
}

State *create_wander_state()
{
  return new WanderState();
}

// Crafter transition factories
StateTransition *create_hunger_low_transition(float threshold)
{
  return new HungerLowTransition(threshold);
}

StateTransition *create_energy_low_transition(float threshold)
{
  return new EnergyLowTransition(threshold);
}

StateTransition *create_has_money_transition(float min_money)
{
  return new HasMoneyTransition(min_money);
}

StateTransition *create_has_resources_transition()
{
  return new HasResourcesTransition();
}

StateTransition *create_has_goods_transition()
{
  return new HasGoodsTransition();
}

StateTransition *create_at_location_transition(Position target)
{
  return new AtLocationTransition(target);
}

StateTransition *create_other_crafter_nearby_transition(float dist)
{
  return new OtherCrafterNearbyTransition(dist);
}

