#pragma once
// Hand-drawn room templates for the catacomb generator. Each entry is a header
// block (name, tags, ceil) followed by '---' and the cell grid. Legend:
//   #  solid wall        .  floor 0          ,  sunken floor -0.3
//   ^  raised floor 0.4  =  ledge 0.9        ~  water (-0.4)
//   _  crawlspace (ceil 1.25)                P  pillar
//   +  doorway socket (outer border only; corridors attach here)
//   c  candles   B  brazier   S/s  sarcophagus (S on top, s directly below)
//   R  reliquary spot   @  player start   E  portal block (exit room only)
//   a  acolyte   d  deacon   n  censer-bearer   g  gargoyle
// See src/rooms.hpp for the parser and src/generator.hpp for how they are used.

static const char* ROOM_TEMPLATES[] = {
R"TPL(name: start_vestibule
tags: start
ceil: 4.0
---
####+#####
#c......c#
#........#
#...@....#
#........+
#c......c#
##########
)TPL",

R"TPL(name: exit_shrine
tags: exit
ceil: 4.5
---
############
#....EE....#
#..B.....B.#
#..........#
#.d........#
+..........#
#.......d..#
#..........#
####+#######
)TPL",

R"TPL(name: ossuary_hall
tags: normal
ceil: 4.0
---
####+########
#...........#
#.P.P.P.P.P.#
#...a.....a.#
#.P.........#
#...........+
#.P.P.P.P.P.#
#.....a.....#
#...........#
######+######
)TPL",

R"TPL(name: sarcophagus_chamber
tags: normal
ceil: 4.0
---
####++####
#c......c#
#.S....S.#
#.s....s.#
+...g....+
#........#
#..a..a..#
####++####
)TPL",

R"TPL(name: flooded_crypt
tags: normal
ceil: 4.0
---
#####+######
#..........#
#..~~~~~~..#
#..~~~~~~..#
#..~~~~~~..+
#..~~~~~~..#
#..........#
#.......n..#
#..........#
####+#######
)TPL",

R"TPL(name: deacon_gallery
tags: normal
ceil: 4.0
---
#############
#==d=====d==#
#===========#
#^^^^^^^^^^^#
#...........#
+...........+
#...........#
#...........#
#####+#######
)TPL",

R"TPL(name: bone_crossroads
tags: normal
ceil: 4.0
---
####+####
#.......#
#.P...P.#
#.......#
+...g...+
#.......#
#.P...P.#
#.......#
####+####
)TPL",

R"TPL(name: long_gallery
tags: normal
ceil: 4.0
---
##############
#..a......a..#
#.P.P.P.P.P.P#
+............+
#.P.P.P.P.P.P#
#.....a......#
##############
)TPL",

R"TPL(name: relic_niche
tags: relic
ceil: 3.5
---
###+###
#c...c#
#.....#
#..R..+
#.a...#
#c...c#
#######
)TPL",

R"TPL(name: relic_vault
tags: relic
ceil: 4.5
---
#####+######
#..........#
#S........S#
#s........s#
#...g..g...#
+..........#
#....RR....#
#..........#
#..........+
############
)TPL",

R"TPL(name: collapsed_tomb
tags: normal
ceil: 4.0
---
#####+#######
#.,,,....,,.#
#.,,,....,,.#
#####_#####_#
#...........#
#.,,,.......#
#######_#####
#...........+
####+########
)TPL",
};

static const int ROOM_TEMPLATE_COUNT = (int)(sizeof(ROOM_TEMPLATES) / sizeof(ROOM_TEMPLATES[0]));
