# The game's systems

The whole game consists of 92 "systems": players, objects, sound, AI and so on. One list at `0x820397F0` has them all, 48 bytes for each, with a function for every
moment in the life of a game. Whoever wants to know how a part of the game works can begin here: find the system, and read what it does when it starts.

Nine functions (in the original file `game.cpp`) go through this list:

| Place | Name of a system's function | When | Who calls them | Order |
| --- | --- | --- | --- | --- |
| +0 | `<system>_initialize` | the game starts; the system asks for its memory | `821B7098` game_initialize | first to last |
| +4 | `<system>_dispose` | the game ends | `821A9678` game_dispose | last to first |
| +8 | `<system>_initialize_for_new_map` | a map begins: everything back to the beginning | `821B7160` game_initialize_for_new_map | first to last |
| +12 | `<system>_dispose_from_old_map` | a map is over | `821B7258` game_dispose_from_old_map | last to first |
| +16 | `<system>_prepare_for_new_structure_bsp` | other parts of the level are about to be loaded. In: r3 which are there, r4 which will be (one bit each) | `82199360` game_change_structure_bsps | first to last |
| +20 | `<system>_initialize_for_new_structure_bsp` | parts of the level have come. In: r3 which (one bit each) | the same | first to last |
| +24 | `<system>_dispose_from_old_structure_bsp` | parts of the level go away. In: r3 which | `820D5310` game_dispose_from_old_structure_bsp | last to first |
| +28, +32 | `<system>_clusters_changed` | the players see other rooms ("clusters") than before. In: r3 before, r4 now, one bit for each room | `821B9548` game_update_clusters | first to last |
| +36 | `<system>_zones_will_change` | another set of zones is about to be loaded | `82199730` game_zones_will_change | first to last |
| +40 | `<system>_zones_changed` | it is loaded | `821998F0` game_zones_changed | first to last |

The systems start in the order of the list, and end the other way round. So a system can rely on all those before it, as long as it runs.

The table has no names. These are ours, mostly after the memory that a system asks for: it has a name there (`types/game_state_slots.h` says where to find
that memory). Print the list with all functions like this: `python3 tools/re/name_tables.py <snapshot.mem> --systems`.

| No. | Name | What it is |
| --- | --- | --- |
| 3 | network_transport | the connection itself (sockets) |
| 7 | async_xoverlapped | work that the console does in the background |
| 8 | random_math | the random numbers |
| 9 | networking | sessions and messages between consoles |
| 10 | simulation | keeps the consoles of one game in step |
| 17 | levels | the list of campaigns and maps |
| 22 | game_time | the clock of the game: ticks and speed |
| 24 | game_allegiance | which teams are friends |
| 25 | players | the players: who they are, their unit, their respawn |
| 26 | player_control | what the players do with their controllers |
| 27 | player_training | hints for new players ("press A to jump") |
| 28 | game_engine | the rules of multiplayer games (Slayer, CTF ..) |
| 29 | simulation_entities | the objects that the consoles have to agree on |
| 30 | structure_seams | the borders between the parts of a level |
| 31 | physics_constants | gravity and the like |
| 33 | objects | everything that stands or moves in the level; also damage and lights |
| 34 | object_early_movers | things like elevators that move before what stands on them |
| 35 | object_scripting | objects that a script moves |
| 36 | object_schedule | which objects are updated in which tick |
| 37 | object_activation_regions | which objects are near enough to a player to be active |
| 38 | kill_trigger_volumes | places that kill whoever enters |
| 40 | soft_surfaces | surfaces that give way (sand, snow) |
| 41 | campaign_metagame | points and medals in the campaign |
| 42 | autosaved_films | the last recorded films |
| 43 | saved_film | recording and playing films |
| 44 | rasterizer | draws on the graphics chip |
| 45 | render_objects | what is kept from one frame to the next to draw objects |
| 47 | breakable_surfaces | glass that breaks |
| 48 | director | which camera is used |
| 49 | observer | the camera itself, and its soft movements |
| 50 | depth_of_field | blurs what is far or near |
| 51 | water_ripples | ripples where something touches water |
| 52 | render_textures | pictures that the game draws into itself (screens) |
| 53 | scripted_exposure | how bright a script wants the picture |
| 54 | render_game_globals | what drawing needs to know from the game |
| 55 | decals | bullet holes, blood, burn marks |
| 56 | effects | explosions, sparks, smoke |
| 57 | particle_gravity | the gravity for particles |
| 58 | weather | rain and dust |
| 59 | screen_effects | effects on the whole picture |
| 60 | sound_classes | which kinds of sounds are louder than others |
| 61 | sound | plays sounds |
| 62 | deterministic_game_sound | the part of the sounds that films have to repeat exactly |
| 63 | game_sound | sounds of the level: music, background |
| 64 | game_sound_player_effects | what a player hears after an explosion |
| 65 | rumble | the vibration of the controller |
| 66 | player_effects | shaking and flashes when a player is hit |
| 67 | user_interface | the menus |
| 68 | first_person_weapons | the hands and weapon that a player sees of themself |
| 69 | chud | the display in the visor: health, ammunition, sight |
| 72 | cinematics | the film scenes |
| 76 | hs | the scripts of the level (HaloScript) |
| 77 | recorded_animations | recorded movements that a script plays |
| 79 | object_placement | puts the objects of a level where they belong |
| 80 | havok | the physics engine |
| 81 | object_broadphase | which objects could touch each other |
| 82 | havok_proxies | the bodies with which characters walk |
| 84 | ai | the computer-controlled characters |
| 85 | visibility_active_portals | which doors between the rooms are open for the eye |
| 86 | scenario_interpolators | values that change over time, for scripts and shaders |
| 87 | game_save | checkpoints |
| 89 | bink | plays video files |

Numbers 1, 2, 4, 5, 15, 18, 19, 20, 21, 70, 73, 74, 75, 83, 88, 91 have functions, but what they are for isn't known yet. All others are empty: probably tools for the developers that were left out of the finished game.
