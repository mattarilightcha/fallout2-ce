// nettoge.com development / screenshot build ("shoot build").
// MODIFIED FILE NOTICE: this file is an addition to fallout2-ce (Sustainable
// Use License 1.0, see LICENSE.md). It is not part of the original sources.
//
// Compiled only with -DNTG_SHOOT=ON (fallout2-ce-shoot.exe). The play build
// contains none of this. The shoot build keeps its window hidden, ignores the
// real mouse and focus changes, and is driven by command files:
//
//   <game folder>/shoot/cmd.txt   one command per line, first line "id <n>"
//   <game folder>/shoot/done.txt  written when all lines are done: "id <n>"
//                                 followed by the output of the commands
//
// Commands (see tools/fo.py):
//   key <code>            game key code (27 = Esc, 13 = Enter, 112 = 'p' ...)
//   text <string>         types the characters
//   move <x> <y>          mouse position in game pixels (640x480)
//   click <x> <y>         left click      rclick <x> <y>   right click
//   down / up             left button held / released (drag)
//   wait <ms>
//   shot <file.bmp>       the game screen as an 8-bit BMP
//   state                 map, tile, mouse, game state
//   critters              critters on this elevation: name, tile, screen x y
//   map <name> [elev] [tile]   go to a map (e.g. ARVILLAG.MAP)
//   tp <tile>             move the player
//   talk <target>         walk to the critter and talk
//   pip                   give the Pip-Boy (marks the vault suit movie as seen)
//   xp <n>                experience for the player (level up, perks)
//   give <pid> [count]    an item for the player
//   wield <pid> [hand]    a new item in a hand (0 = left, 1 = right)
//   idle [ms]             wait until the player stands still
//   objects [type] [name] things on this elevation (item critter scenery misc wall all)
//   elev <n>              another elevation of the map
//   walk <tile>           on foot (steps on traps)   attack <critter>   tag <skill> <skill> <skill>
//   goto <target>         next to a thing, facing it. <target>: name, tile or pid:0x...
//   center <target|me>    the middle of the view
//   face <target|0-5>  turn <target> <0-5>
//   hud on|off  cursor on|off  roof on|off
//   msg                   lines of the message window since the last msg
//   dlg / opt <n>         text of the dialog / choose an option
//   use|loot|pickup|look <target>   useon <pid> <target>   skilluse <skill> [target]
//   fight|slay|kill <critter>       drop <pid>   arm <pid> <seconds>
//   inv [target]  item <pid> [n]  wear <pid>  party
//   gvar <n> [value]  gvars  mvar <n> [value]
//   stats  stat <n> <v>  pcstat <n> [v]  skill <n> <points>  perk <n>  hp <n>  name <text>
//   area <n> [go]         a place on the world map becomes visited [the party is there]
//   time [h] [m] [day]    light <percent>
//   save <slot> [text]    load <slot> [menu]
//   dumpmap <file.bmp> [nodude] [lit]   the whole map in one picture;  tilexy <tile>
//   die                   the player dies (game over screen)
//   quit

#ifndef FALLOUT_NTG_SHOOT_H_
#define FALLOUT_NTG_SHOOT_H_

#ifdef NTG_SHOOT

namespace fallout {

// Called from _process_bk() instead of reading the real mouse.
void shoot_tick();

} // namespace fallout

#endif

#endif /* FALLOUT_NTG_SHOOT_H_ */
