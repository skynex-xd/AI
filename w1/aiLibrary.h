#pragma once

#include "stateMachine.h"

// Forward declarations
struct Position;

// states
State *create_attack_enemy_state();
State *create_move_to_enemy_state();
State *create_flee_from_enemy_state();
State *create_patrol_state(float patrol_dist);
State *create_nop_state();
State *create_ranged_attack_state();
State *create_spawn_offspring_state();
State *create_follow_player_state();
State *create_heal_player_state();
State *create_defend_player_state();

// Crafter states
State *create_go_to_eat_state();
State *create_eat_state();
State *create_go_to_buy_state();
State *create_buy_state();
State *create_go_to_craft_state();
State *create_craft_state();
State *create_go_to_sell_state();
State *create_sell_state();
State *create_go_to_sleep_state();
State *create_find_crafter_state();
State *create_talk_state();
State *create_wander_state();

// transitions
StateTransition *create_enemy_available_transition(float dist);
StateTransition *create_enemy_reachable_transition();
StateTransition *create_hitpoints_less_than_transition(float thres);
StateTransition *create_negate_transition(StateTransition *in);
StateTransition *create_and_transition(StateTransition *lhs, StateTransition *rhs);
StateTransition *create_enemy_within_range_transition(float min_dist, float max_dist);
StateTransition *create_player_low_hp_transition(float hp_threshold);
StateTransition *create_heal_cooldown_ready_transition();
StateTransition *create_enemy_near_player_transition(float dist);
StateTransition *create_spawn_threshold_crossed_transition();

// Crafter transitions
StateTransition *create_hunger_low_transition(float threshold);
StateTransition *create_energy_low_transition(float threshold);
StateTransition *create_has_money_transition(float min_money);
StateTransition *create_has_resources_transition();
StateTransition *create_has_goods_transition();
StateTransition *create_at_location_transition(Position target);
StateTransition *create_other_crafter_nearby_transition(float dist);

