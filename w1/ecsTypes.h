#pragma once

struct Position;
struct MovePos;

struct MovePos
{
  int x = 0;
  int y = 0;

  MovePos &operator=(const Position &rhs);
};

struct Position
{
  int x = 0;
  int y = 0;

  Position &operator=(const MovePos &rhs);
};

inline Position &Position::operator=(const MovePos &rhs)
{
  x = rhs.x;
  y = rhs.y;
  return *this;
}

inline MovePos &MovePos::operator=(const Position &rhs)
{
  x = rhs.x;
  y = rhs.y;
  return *this;
}

inline bool operator==(const Position &lhs, const Position &rhs) { return lhs.x == rhs.x && lhs.y == rhs.y; }
inline bool operator==(const Position &lhs, const MovePos &rhs) { return lhs.x == rhs.x && lhs.y == rhs.y; }
inline bool operator==(const MovePos &lhs, const MovePos &rhs) { return lhs.x == rhs.x && lhs.y == rhs.y; }
inline bool operator==(const MovePos &lhs, const Position &rhs) { return lhs.x == rhs.x && lhs.y == rhs.y; }


struct PatrolPos
{
  int x = 0;
  int y = 0;
};

struct Hitpoints
{
  float hitpoints = 10.f;
};

enum Actions
{
  EA_NOP = 0,
  EA_MOVE_START,
  EA_MOVE_LEFT = EA_MOVE_START,
  EA_MOVE_RIGHT,
  EA_MOVE_DOWN,
  EA_MOVE_UP,
  EA_MOVE_END,
  EA_ATTACK = EA_MOVE_END,
  EA_RANGED_ATTACK,
  EA_SPAWN_OFFSPRING,
  EA_HEAL_ALLY,
  EA_EAT,
  EA_BUY,
  EA_CRAFT,
  EA_SELL,
  EA_TALK,
  EA_NUM
};

struct Action
{
  int action = 0;
};

struct NumActions
{
  int numActions = 1;
  int curActions = 0;
};

struct MeleeDamage
{
  float damage = 2.f;
};

struct RangedDamage
{
  float damage = 10.f;
  float range = 5.f;
};

struct LastSpawnHP
{
  float lastSpawnThreshold = 50.f;
};

struct HealCooldown
{
  int turnsSinceLastHeal = 0;
  int cooldownTurns = 10;
  float healAmount = 30.f;
};

// Crafter components
struct CrafterStats
{
  float hunger = 100.f;       // 0 = starving, 100 = full
  float energy = 100.f;       // 0 = exhausted, 100 = full energy
  float money = 50.f;         // Currency
  int resources = 0;          // Raw materials
  int craftedGoods = 0;       // Finished products
};

struct CrafterLocations
{
  Position eatPos = {0, 0};
  Position buyPos = {0, 0};
  Position craftPos = {0, 0};
  Position sellPos = {0, 0};
  Position sleepPos = {0, 0};
};

struct IsCrafter {};

struct HealAmount
{
  float amount = 0.f;
};

struct PowerupAmount
{
  float amount = 0.f;
};

struct PlayerInput
{
  bool left = false;
  bool right = false;
  bool up = false;
  bool down = false;
};

struct Symbol
{
  char symb;
};

struct IsPlayer {};

struct Team
{
  int team = 0;
};

struct TextureSource {};

