#include "roguelike.h"
#include "ecsTypes.h"
#include "raylib.h"
#include "stateMachine.h"
#include "aiLibrary.h"
#include <cmath>

template<typename T>
static T sqr(T a){ return a*a; }

template<typename T, typename U>
static float dist(const T &lhs, const U &rhs) { return sqrtf(float(sqr(lhs.x - rhs.x) + sqr(lhs.y - rhs.y))); }

static void add_patrol_attack_flee_sm(flecs::entity entity)
{
  entity.get([](StateMachine &sm)
  {
    int patrol = sm.addState(create_patrol_state(3.f));
    int moveToEnemy = sm.addState(create_move_to_enemy_state());
    int fleeFromEnemy = sm.addState(create_flee_from_enemy_state());

    sm.addTransition(create_enemy_available_transition(3.f), patrol, moveToEnemy);
    sm.addTransition(create_negate_transition(create_enemy_available_transition(5.f)), moveToEnemy, patrol);

    sm.addTransition(create_and_transition(create_hitpoints_less_than_transition(60.f), create_enemy_available_transition(5.f)),
                     moveToEnemy, fleeFromEnemy);
    sm.addTransition(create_and_transition(create_hitpoints_less_than_transition(60.f), create_enemy_available_transition(3.f)),
                     patrol, fleeFromEnemy);

    sm.addTransition(create_negate_transition(create_enemy_available_transition(7.f)), fleeFromEnemy, patrol);
  });
}

static void add_patrol_flee_sm(flecs::entity entity)
{
  entity.get([](StateMachine &sm)
  {
    int patrol = sm.addState(create_patrol_state(3.f));
    int fleeFromEnemy = sm.addState(create_flee_from_enemy_state());

    sm.addTransition(create_enemy_available_transition(3.f), patrol, fleeFromEnemy);
    sm.addTransition(create_negate_transition(create_enemy_available_transition(5.f)), fleeFromEnemy, patrol);
  });
}

static void add_attack_sm(flecs::entity entity)
{
  entity.get([](StateMachine &sm)
  {
    sm.addState(create_move_to_enemy_state());
  });
}

// Slime: Spawns offspring when HP drops below 50%
static void add_slime_sm(flecs::entity entity)
{
  entity.get([](StateMachine &sm)
  {
    int patrol = sm.addState(create_patrol_state(3.f));
    int moveToEnemy = sm.addState(create_move_to_enemy_state());
    int spawnOffspring = sm.addState(create_spawn_offspring_state());

    sm.addTransition(create_enemy_available_transition(4.f), patrol, moveToEnemy);
    sm.addTransition(create_negate_transition(create_enemy_available_transition(6.f)), moveToEnemy, patrol);

    // Check for spawn condition from any state
    sm.addTransition(create_spawn_threshold_crossed_transition(), patrol, spawnOffspring);
    sm.addTransition(create_spawn_threshold_crossed_transition(), moveToEnemy, spawnOffspring);
    sm.addTransition(create_negate_transition(create_spawn_threshold_crossed_transition()), spawnOffspring, patrol);
  });
}

// Archer: Shoots from distance, flees when enemy gets close
static void add_archer_sm(flecs::entity entity)
{
  entity.get([](StateMachine &sm)
  {
    int patrol = sm.addState(create_patrol_state(4.f));
    int rangedAttack = sm.addState(create_ranged_attack_state());
    int flee = sm.addState(create_flee_from_enemy_state());

    // Patrol -> RangedAttack when enemy within 5 tiles
    sm.addTransition(create_enemy_within_range_transition(0.f, 5.f), patrol, rangedAttack);
    // RangedAttack -> Flee when enemy within 3 tiles
    sm.addTransition(create_enemy_available_transition(3.f), rangedAttack, flee);
    // Flee -> Patrol when enemy beyond 7 tiles
    sm.addTransition(create_negate_transition(create_enemy_available_transition(7.f)), flee, patrol);
    // RangedAttack -> Patrol when enemy beyond 5 tiles
    sm.addTransition(create_negate_transition(create_enemy_within_range_transition(0.f, 5.f)), rangedAttack, patrol);
  });
}

// Healer Swordsman: Follows player, heals when low HP, attacks enemies near player
static void add_healer_sm(flecs::entity entity)
{
  entity.get([](StateMachine &sm)
  {
    int follow = sm.addState(create_follow_player_state());
    int heal = sm.addState(create_heal_player_state());
    int defend = sm.addState(create_defend_player_state());

    // Follow -> Heal when player has low HP and cooldown is ready
    sm.addTransition(
      create_and_transition(
        create_player_low_hp_transition(50.f),
        create_heal_cooldown_ready_transition()
      ),
      follow, heal
    );
    // Heal -> Follow after healing
    sm.addTransition(
      create_negate_transition(
        create_and_transition(
          create_player_low_hp_transition(50.f),
          create_heal_cooldown_ready_transition()
        )
      ),
      heal, follow
    );
    // Follow -> Defend when enemy near player
    sm.addTransition(create_enemy_near_player_transition(3.f), follow, defend);
    // Defend -> Follow when no enemies near player
    sm.addTransition(create_negate_transition(create_enemy_near_player_transition(3.f)), defend, follow);
  });
}

// Crafter: Hierarchical FSM for economic agent
// States: eat → buy → craft → sell (cycle), sleep, social, wander
static void add_crafter_sm(flecs::entity entity)
{
  entity.get([&](StateMachine &sm, const CrafterLocations &locs)
  {
    // Define all states
    int goToEat = sm.addState(create_go_to_eat_state());
    int eat = sm.addState(create_eat_state());
    int goToBuy = sm.addState(create_go_to_buy_state());
    int buy = sm.addState(create_buy_state());
    int goToCraft = sm.addState(create_go_to_craft_state());
    int craft = sm.addState(create_craft_state());
    int goToSell = sm.addState(create_go_to_sell_state());
    int sell = sm.addState(create_sell_state());
    int goToSleep = sm.addState(create_go_to_sleep_state());
    int sleep = sm.addState(create_nop_state());
    int findCrafter = sm.addState(create_find_crafter_state());
    int talk = sm.addState(create_talk_state());
    int wander = sm.addState(create_wander_state());

    // Critical: Hunger/Energy management (highest priority interrupts)
    // From any economy state -> eat when hungry
    sm.addTransition(create_hunger_low_transition(30.f), goToBuy, goToEat);
    sm.addTransition(create_hunger_low_transition(30.f), buy, goToEat);
    sm.addTransition(create_hunger_low_transition(30.f), goToCraft, goToEat);
    sm.addTransition(create_hunger_low_transition(30.f), craft, goToEat);
    sm.addTransition(create_hunger_low_transition(30.f), goToSell, goToEat);
    sm.addTransition(create_hunger_low_transition(30.f), sell, goToEat);
    sm.addTransition(create_hunger_low_transition(30.f), wander, goToEat);

    // goToEat -> eat when at location
    sm.addTransition(create_at_location_transition(locs.eatPos), goToEat, eat);

    // eat -> buy (start economy cycle after eating)
    sm.addTransition(create_negate_transition(create_hunger_low_transition(30.f)), eat, goToBuy);

    // Economy cycle: buy -> craft -> sell -> buy
    sm.addTransition(
      create_and_transition(
        create_at_location_transition(locs.buyPos),
        create_has_money_transition(10.f)
      ),
      goToBuy, buy
    );
    sm.addTransition(create_has_resources_transition(), buy, goToCraft);
    sm.addTransition(create_at_location_transition(locs.craftPos), goToCraft, craft);
    sm.addTransition(create_has_goods_transition(), craft, goToSell);
    sm.addTransition(create_at_location_transition(locs.sellPos), goToSell, sell);
    sm.addTransition(create_negate_transition(create_has_goods_transition()), sell, goToBuy);

    // Low energy -> sleep
    sm.addTransition(create_energy_low_transition(20.f), goToBuy, goToSleep);
    sm.addTransition(create_energy_low_transition(20.f), wander, goToSleep);
    sm.addTransition(create_at_location_transition(locs.sleepPos), goToSleep, sleep);
    sm.addTransition(create_negate_transition(create_energy_low_transition(40.f)), sleep, goToBuy);

    // No money -> social or wander
    sm.addTransition(
      create_negate_transition(create_has_money_transition(10.f)),
      goToBuy, wander
    );

    // Social: find other crafters when idle
    sm.addTransition(create_other_crafter_nearby_transition(5.f), wander, findCrafter);
    sm.addTransition(create_other_crafter_nearby_transition(2.f), findCrafter, talk);
    sm.addTransition(create_negate_transition(create_other_crafter_nearby_transition(3.f)), talk, wander);

    // Fallback: wander if can't do economy
    sm.addTransition(
      create_and_transition(
        create_negate_transition(create_has_money_transition(10.f)),
        create_negate_transition(create_energy_low_transition(20.f))
      ),
      sleep, wander
    );
  });
}

static flecs::entity create_monster(flecs::world &ecs, int x, int y, Color color)
{
  return ecs.entity()
    .set(Position{x, y})
    .set(MovePos{x, y})
    .set(PatrolPos{x, y})
    .set(Hitpoints{100.f})
    .set(Action{EA_NOP})
    .set(Color{color})
    .set(StateMachine{})
    .set(Team{1})
    .set(NumActions{1, 0})
    .set(MeleeDamage{20.f});
}

static flecs::entity create_slime(flecs::world &ecs, int x, int y, float max_hp = 100.f)
{
  auto slime = ecs.entity()
    .set(Position{x, y})
    .set(MovePos{x, y})
    .set(PatrolPos{x, y})
    .set(Hitpoints{max_hp})
    .set(Action{EA_NOP})
    .set(GetColor(0x00ff00ff)) // Green
    .set(StateMachine{})
    .set(Team{1})
    .set(NumActions{1, 0})
    .set(MeleeDamage{15.f})
    .set(LastSpawnHP{max_hp * 0.5f});
  add_slime_sm(slime);
  return slime;
}

static flecs::entity create_archer(flecs::world &ecs, int x, int y)
{
  auto archer = ecs.entity()
    .set(Position{x, y})
    .set(MovePos{x, y})
    .set(PatrolPos{x, y})
    .set(Hitpoints{80.f})
    .set(Action{EA_NOP})
    .set(GetColor(0xffdd00ff)) // Yellow
    .set(StateMachine{})
    .set(Team{1})
    .set(NumActions{1, 0})
    .set(MeleeDamage{10.f})
    .set(RangedDamage{15.f, 5.f});
  add_archer_sm(archer);
  return archer;
}

static flecs::entity create_healer(flecs::world &ecs, int x, int y)
{
  auto healer = ecs.entity()
    .set(Position{x, y})
    .set(MovePos{x, y})
    .set(PatrolPos{x, y})
    .set(Hitpoints{120.f})
    .set(Action{EA_NOP})
    .set(GetColor(0x0088ffff)) // Blue
    .set(StateMachine{})
    .set(Team{0}) // Same team as player
    .set(NumActions{1, 0})
    .set(MeleeDamage{25.f})
    .set(HealCooldown{10, 10, 30.f}); // Start with cooldown ready
  add_healer_sm(healer);
  return healer;
}

static flecs::entity create_crafter(flecs::world &ecs, int x, int y,
                                      Position eatPos, Position buyPos,
                                      Position craftPos, Position sellPos,
                                      Position sleepPos)
{
  auto crafter = ecs.entity()
    .set(Position{x, y})
    .set(MovePos{x, y})
    .set(Action{EA_NOP})
    .set(GetColor(0xff8800ff)) // Orange
    .set(StateMachine{})
    .set(Team{2}) // Neutral team
    .set(NumActions{1, 0})
    .set(MeleeDamage{5.f}) // Need this for process_actions to work
    .set(CrafterStats{100.f, 100.f, 50.f, 0, 0})
    .set(CrafterLocations{eatPos, buyPos, craftPos, sellPos, sleepPos})
    .add<IsCrafter>();
  add_crafter_sm(crafter);
  return crafter;
}

static void create_player(flecs::world &ecs, int x, int y)
{
  ecs.entity("player")
    .set(Position{x, y})
    .set(MovePos{x, y})
    .set(Hitpoints{100.f})
    .set(GetColor(0xeeeeeeff))
    .set(Action{EA_NOP})
    .add<IsPlayer>()
    .set(Team{0})
    .set(PlayerInput{})
    .set(NumActions{2, 0})
    .set(MeleeDamage{50.f});
}

static void create_heal(flecs::world &ecs, int x, int y, float amount)
{
  ecs.entity()
    .set(Position{x, y})
    .set(HealAmount{amount})
    .set(GetColor(0x44ff44ff));
}

static void create_powerup(flecs::world &ecs, int x, int y, float amount)
{
  ecs.entity()
    .set(Position{x, y})
    .set(PowerupAmount{amount})
    .set(Color{255, 255, 0, 255});
}

static void register_roguelike_systems(flecs::world &ecs)
{
  ecs.system<PlayerInput, Action, const IsPlayer>()
    .each([&](PlayerInput &inp, Action &a, const IsPlayer)
    {
      bool left = IsKeyDown(KEY_LEFT);
      bool right = IsKeyDown(KEY_RIGHT);
      bool up = IsKeyDown(KEY_UP);
      bool down = IsKeyDown(KEY_DOWN);
      if (left && !inp.left)
        a.action = EA_MOVE_LEFT;
      if (right && !inp.right)
        a.action = EA_MOVE_RIGHT;
      if (up && !inp.up)
        a.action = EA_MOVE_UP;
      if (down && !inp.down)
        a.action = EA_MOVE_DOWN;
      inp.left = left;
      inp.right = right;
      inp.up = up;
      inp.down = down;
    });
  ecs.system<const Position, const Color>()
    .without<TextureSource>(flecs::Wildcard)
    .each([&](const Position &pos, const Color color)
    {
      const Rectangle rect = {float(pos.x), float(pos.y), 1, 1};
      DrawRectangleRec(rect, color);
    });
  ecs.system<const Position, const Color>()
    .with<TextureSource>(flecs::Wildcard)
    .each([&](flecs::entity e, const Position &pos, const Color color)
    {
      const auto textureSrc = e.target<TextureSource>();
      DrawTextureQuad(*textureSrc.get<Texture2D>(),
          Vector2{1, 1}, Vector2{0, 0},
          Rectangle{float(pos.x), float(pos.y), 1, 1}, color);
    });
}


void init_roguelike(flecs::world &ecs)
{
  register_roguelike_systems(ecs);

  add_patrol_attack_flee_sm(create_monster(ecs, 5, 5, GetColor(0xee00eeff)));
  add_patrol_attack_flee_sm(create_monster(ecs, 10, -5, GetColor(0xee00eeff)));
  add_patrol_flee_sm(create_monster(ecs, -5, -5, GetColor(0x111111ff)));
  add_attack_sm(create_monster(ecs, -5, 5, GetColor(0x880000ff)));

  // New mob types
  create_slime(ecs, 8, 2);
  create_slime(ecs, -8, -2);
  create_archer(ecs, 12, 8);
  create_archer(ecs, -10, 10);
  create_healer(ecs, 2, 2); // Allied healer

  // Crafters with economy cycle locations
  create_crafter(ecs, -15, 0,
    Position{-15, 5},   // eat
    Position{-20, 0},   // buy
    Position{-15, -5},  // craft
    Position{-10, 0},   // sell
    Position{-15, 0});  // sleep

  create_crafter(ecs, 15, 0,
    Position{15, 5},    // eat
    Position{20, 0},    // buy
    Position{15, -5},   // craft
    Position{10, 0},    // sell
    Position{15, 0});   // sleep

  create_player(ecs, 0, 0);

  create_powerup(ecs, 7, 7, 10.f);
  create_powerup(ecs, 10, -6, 10.f);
  create_powerup(ecs, 10, -4, 10.f);

  create_heal(ecs, -5, -5, 50.f);
  create_heal(ecs, -5, 5, 50.f);
}

static bool is_player_acted(flecs::world &ecs)
{
  auto processPlayer = ecs.query<const IsPlayer, const Action>();
  bool playerActed = false;
  processPlayer.each([&](const IsPlayer, const Action &a)
  {
    playerActed = a.action != EA_NOP;
  });
  return playerActed;
}

static bool upd_player_actions_count(flecs::world &ecs)
{
  auto updPlayerActions = ecs.query<const IsPlayer, NumActions>();
  bool actionsReached = false;
  updPlayerActions.each([&](const IsPlayer, NumActions &na)
  {
    na.curActions = (na.curActions + 1) % na.numActions;
    actionsReached |= na.curActions == 0;
  });
  return actionsReached;
}

static Position move_pos(Position pos, int action)
{
  if (action == EA_MOVE_LEFT)
    pos.x--;
  else if (action == EA_MOVE_RIGHT)
    pos.x++;
  else if (action == EA_MOVE_UP)
    pos.y--;
  else if (action == EA_MOVE_DOWN)
    pos.y++;
  return pos;
}

static void process_actions(flecs::world &ecs)
{
  auto processActions = ecs.query<Action, Position, MovePos, const MeleeDamage, const Team>();
  auto checkAttacks = ecs.query<const MovePos, Hitpoints, const Team>();
  auto rangedAttackers = ecs.query<const Action, const Position, const RangedDamage, const Team>();
  auto spawners = ecs.query<const Action, const Position, const Hitpoints, const MeleeDamage, const Team>();
  auto healers = ecs.query<const Action, const Position, const HealCooldown>();
  auto playerQuery = ecs.query<Position, Hitpoints, const IsPlayer>();

  // Process all actions
  ecs.defer([&]
  {
    // Handle ranged attacks
    rangedAttackers.each([&](flecs::entity attacker, const Action &a, const Position &pos, const RangedDamage &rdmg, const Team &team)
    {
      if (a.action == EA_RANGED_ATTACK)
      {
        checkAttacks.each([&](flecs::entity target, const MovePos &tpos, Hitpoints &hp, const Team &target_team)
        {
          if (attacker != target && team.team != target_team.team)
          {
            float d = dist(pos, tpos);
            if (d <= rdmg.range)
            {
              hp.hitpoints -= rdmg.damage;
            }
          }
        });
      }
    });

    // Handle spawn offspring
    spawners.each([&](flecs::entity spawner, const Action &a, const Position &pos, const Hitpoints &hp, const MeleeDamage &dmg, const Team &team)
    {
      if (a.action == EA_SPAWN_OFFSPRING)
      {
        // Find empty adjacent position
        int offsets[4][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}};
        for (int i = 0; i < 4; ++i)
        {
          Position spawnPos = {pos.x + offsets[i][0], pos.y + offsets[i][1]};
          bool occupied = false;
          checkAttacks.each([&](const MovePos &tpos, const Hitpoints &, const Team &)
          {
            if (tpos == spawnPos)
              occupied = true;
          });
          if (!occupied)
          {
            // Spawn smaller slime with half HP
            create_slime(ecs, spawnPos.x, spawnPos.y, hp.hitpoints * 0.5f);
            break;
          }
        }
      }
    });

    // Handle healing
    healers.each([&](const Action &a, const Position &healer_pos, const HealCooldown &cooldown)
    {
      if (a.action == EA_HEAL_ALLY)
      {
        playerQuery.each([&](Position &ppos, Hitpoints &php, const IsPlayer &)
        {
          if (dist(healer_pos, ppos) <= 2.f)
          {
            php.hitpoints += cooldown.healAmount;
          }
        });
      }
    });

    // Handle movement and melee attacks
    processActions.each([&](flecs::entity entity, Action &a, Position &pos, MovePos &mpos, const MeleeDamage &dmg, const Team &team)
    {
      // Skip special actions
      if (a.action == EA_RANGED_ATTACK || a.action == EA_SPAWN_OFFSPRING || a.action == EA_HEAL_ALLY)
      {
        // Don't move for these actions
        return;
      }

      Position nextPos = move_pos(pos, a.action);
      bool blocked = false;
      checkAttacks.each([&](flecs::entity enemy, const MovePos &epos, Hitpoints &hp, const Team &enemy_team)
      {
        if (entity != enemy && epos == nextPos)
        {
          blocked = true;
          if (team.team != enemy_team.team)
            hp.hitpoints -= dmg.damage;
        }
      });
      if (blocked)
        a.action = EA_NOP;
      else
        mpos = nextPos;
    });
    // now move
    processActions.each([&](flecs::entity entity, Action &a, Position &pos, MovePos &mpos, const MeleeDamage &, const Team&)
    {
      pos = mpos;
      a.action = EA_NOP;
    });
  });

  auto deleteAllDead = ecs.query<const Hitpoints>();
  ecs.defer([&]
  {
    deleteAllDead.each([&](flecs::entity entity, const Hitpoints &hp)
    {
      if (hp.hitpoints <= 0.f)
        entity.destruct();
    });
  });

  auto playerPickup = ecs.query<const IsPlayer, const Position, Hitpoints, MeleeDamage>();
  auto healPickup = ecs.query<const Position, const HealAmount>();
  auto powerupPickup = ecs.query<const Position, const PowerupAmount>();
  ecs.defer([&]
  {
    playerPickup.each([&](const IsPlayer&, const Position &pos, Hitpoints &hp, MeleeDamage &dmg)
    {
      healPickup.each([&](flecs::entity entity, const Position &ppos, const HealAmount &amt)
      {
        if (pos == ppos)
        {
          hp.hitpoints += amt.amount;
          entity.destruct();
        }
      });
      powerupPickup.each([&](flecs::entity entity, const Position &ppos, const PowerupAmount &amt)
      {
        if (pos == ppos)
        {
          dmg.damage += amt.amount;
          entity.destruct();
        }
      });
    });
  });
}

void process_turn(flecs::world &ecs)
{
  auto stateMachineAct = ecs.query<StateMachine>();
  auto healCooldownUpdate = ecs.query<HealCooldown>();
  auto crafterStatsUpdate = ecs.query<CrafterStats>();
  auto crafterDebug = ecs.query<const IsCrafter, const CrafterStats, const Position, const Action>();

  if (is_player_acted(ecs))
  {
    if (upd_player_actions_count(ecs))
    {
      printf("\n=== NPC TURN START ===\n");

      // Debug crafter state before AI
      crafterDebug.each([&](flecs::entity e, const IsCrafter &, const CrafterStats &stats, const Position &pos, const Action &a)
      {
        printf("[CRAFTER %llu] Before AI: pos(%d,%d) hunger=%.1f energy=%.1f money=%.1f res=%d goods=%d action=%d\n",
          (unsigned long long)e.id(), pos.x, pos.y, stats.hunger, stats.energy, stats.money,
          stats.resources, stats.craftedGoods, a.action);
      });

      // Plan action for NPCs
      ecs.defer([&]
      {
        stateMachineAct.each([&](flecs::entity e, StateMachine &sm)
        {
          if (e.has<IsCrafter>())
            printf("[CRAFTER %llu] Running state machine...\n", (unsigned long long)e.id());
          sm.act(0.f, ecs, e);
        });
        // Update heal cooldowns
        healCooldownUpdate.each([&](HealCooldown &cooldown)
        {
          if (cooldown.turnsSinceLastHeal < cooldown.cooldownTurns)
            cooldown.turnsSinceLastHeal++;
        });
        // Decay crafter stats each turn
        crafterStatsUpdate.each([&](CrafterStats &stats)
        {
          float oldHunger = stats.hunger;
          float oldEnergy = stats.energy;
          stats.hunger -= 2.f;  // Hunger decreases over time
          if (stats.hunger < 0.f) stats.hunger = 0.f;

          stats.energy -= 1.f;  // Energy decreases slowly
          if (stats.energy < 0.f) stats.energy = 0.f;

          printf("[CRAFTER DECAY] hunger %.1f->%.1f, energy %.1f->%.1f\n",
            oldHunger, stats.hunger, oldEnergy, stats.energy);
        });
      });

      // Debug crafter state after AI
      crafterDebug.each([&](flecs::entity e, const IsCrafter &, const CrafterStats &stats, const Position &pos, const Action &a)
      {
        printf("[CRAFTER %llu] After AI: pos(%d,%d) hunger=%.1f energy=%.1f money=%.1f res=%d goods=%d action=%d\n",
          (unsigned long long)e.id(), pos.x, pos.y, stats.hunger, stats.energy, stats.money, 
          stats.resources, stats.craftedGoods, a.action);
      });

      printf("=== NPC TURN END ===\n\n");
    }
    process_actions(ecs);
  }
}

void print_stats(flecs::world &ecs)
{
  auto playerStatsQuery = ecs.query<const IsPlayer, const Hitpoints, const MeleeDamage>();
  auto crafterStatsQuery = ecs.query<const IsCrafter, const CrafterStats, const Position>();

  playerStatsQuery.each([&](const IsPlayer &, const Hitpoints &hp, const MeleeDamage &dmg)
  {
    DrawText(TextFormat("hp: %d", int(hp.hitpoints)), 20, 20, 20, WHITE);
    DrawText(TextFormat("power: %d", int(dmg.damage)), 20, 40, 20, WHITE);
  });

  // Display crafter stats
  int crafterIndex = 0;
  crafterStatsQuery.each([&](const IsCrafter &, const CrafterStats &stats, const Position &pos)
  {
    int yOffset = 80 + crafterIndex * 80;
    DrawText(TextFormat("Crafter %d (x:%d y:%d)", crafterIndex + 1, pos.x, pos.y), 20, yOffset, 16, ORANGE);
    DrawText(TextFormat("  Hunger: %d", int(stats.hunger)), 20, yOffset + 18, 14, stats.hunger < 30.f ? RED : GREEN);
    DrawText(TextFormat("  Energy: %d", int(stats.energy)), 20, yOffset + 32, 14, stats.energy < 20.f ? RED : GREEN);
    DrawText(TextFormat("  Money: %.0f", stats.money), 20, yOffset + 46, 14, WHITE);
    DrawText(TextFormat("  Res: %d  Goods: %d", stats.resources, stats.craftedGoods), 20, yOffset + 60, 14, WHITE);
    crafterIndex++;
  });
}

