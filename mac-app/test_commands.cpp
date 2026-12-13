// Commands for the macOS test build only, from "cmd <text>" lines of the scripted gamepad
// (input_script.cpp). Not part of the iOS app.
//
// The game's script functions ("natives") are registered by the hash of their plain name, so any
// of them can be called by name:
//
//   cmd n <NAME> <argument>...   call a native and print what it returns. An argument with a '.' is
//                                a float, @text is a string, #text the hash of a name, and ped, veh
//                                and player stand for the player's character, its car and its number
//   cmd tp <x> <y> <z> [heading] move the player (and the car they are in)
//   cmd blips                    list the markers on the radar
//   cmd go [index]               move the player to a marker from that list
//   cmd kill                     end every character that has a red marker
//   cmd pos                      print where the player is
//   cmd output <n>               the game's Audio > Output setting: 0 Speakers, 1 TV, 2 Headphones
//   cmd car <model>              put the player in a new car
//   cmd cheat <n>                run a cheat by its place in the list in cheats.cpp, from 0
//
// Addresses belong to default.xex 0.0.0.9 (title 545408A7, media 79E465C5).

#include "cheats.h"
#include "generated/default/gtav_pch.h"

#include <bit>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <initializer_list>
#include <mutex>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

namespace {

std::mutex g_mutex;
std::deque<std::string> g_commands;
std::unordered_map<u32, u32> g_natives;  // name hash to handler
std::string g_car;                       // model still loading

u32 HashName(const std::string& name) {
  if (name.starts_with("0x")) {
    return static_cast<u32>(std::strtoul(name.c_str(), nullptr, 16));
  }
  u32 hash = 0;
  for (char c : name) {
    hash += static_cast<u8>(std::tolower(static_cast<unsigned char>(c)));
    hash += hash << 10;
    hash ^= hash >> 6;
  }
  hash += hash << 3;
  hash ^= hash >> 11;
  return hash + (hash << 15);
}

struct Caller {
  PPCContext& ctx;
  u8* base;
  u32 result[3] = {};

  // Calls a native with its argument words. Strings have to be in guest memory already.
  u32 Call(const char* name, std::initializer_list<u32> words) {
    return Call(std::string(name), std::vector<u32>(words));
  }
  u32 Call(const std::string& name, const std::vector<u32>& words) {
    const auto found = g_natives.find(HashName(name));
    std::memset(result, 0, sizeof(result));
    if (found == g_natives.end()) {
      std::fprintf(stderr, "cmd: no native %s\n", name.c_str());
      return 0;
    }
    const PPCContext saved = ctx;
    ctx.r1.u64 = saved.r1.u32 - 0x800;
    REX_STORE_U32(ctx.r1.u32, saved.r1.u32);
    const u32 call = ctx.r1.u32 + 0x200;
    const u32 results = call + 0x80;
    const u32 arguments = call + 0xC0;
    for (u32 offset = 0; offset < 0x140; offset += 4) {
      REX_STORE_U32(call + offset, 0);
    }
    for (size_t i = 0; i < words.size() && i < 24; ++i) {
      REX_STORE_U32(arguments + static_cast<u32>(i) * 4, words[i]);
    }
    REX_STORE_U32(call, results);
    REX_STORE_U32(call + 4, static_cast<u32>(words.size()));
    REX_STORE_U32(call + 8, arguments);
    ctx.r3.u64 = call;
    rex::ppc::ResolveFunction(found->second)(ctx, base);
    for (u32 i = 0; i < 3; ++i) {
      result[i] = REX_LOAD_U32(results + i * 4);
    }
    ctx = saved;
    return result[0];
  }
  float Float(int i) const { return std::bit_cast<float>(result[i]); }

  // A string just below the area Call uses.
  u32 GuestString(const std::string& text, int slot) {
    const u32 address = ctx.r1.u32 - 0x1000 - 0x100 * static_cast<u32>(slot + 1);
    for (size_t i = 0; i <= text.size() && i < 0xFF; ++i) {
      REX_STORE_U8(address + static_cast<u32>(i), i < text.size() ? text[i] : 0);
    }
    return address;
  }
};

u32 F(float value) { return std::bit_cast<u32>(value); }

struct Blip {
  u32 id, sprite, type, colour, entity;
  float x, y, z;
};

std::vector<Blip> ListBlips(Caller& call) {
  std::vector<Blip> blips;
  for (u32 sprite = 0; sprite < 400; ++sprite) {
    for (u32 id = call.Call("GET_FIRST_BLIP_INFO_ID", {sprite}); id && blips.size() < 200;
         id = call.Call("GET_NEXT_BLIP_INFO_ID", {sprite})) {
      if (!call.Call("DOES_BLIP_EXIST", {id})) {
        break;
      }
      Blip blip{id, sprite, 0, 0, 0, 0, 0, 0};
      blip.type = call.Call("GET_BLIP_INFO_ID_TYPE", {id});
      blip.colour = call.Call("GET_BLIP_COLOUR", {id});
      if (blip.type >= 1 && blip.type <= 3) {
        blip.entity = call.Call("GET_BLIP_INFO_ID_ENTITY_INDEX", {id});
      }
      call.Call("GET_BLIP_INFO_ID_COORD", {id});
      blip.x = call.Float(0), blip.y = call.Float(1), blip.z = call.Float(2);
      blips.push_back(blip);
    }
  }
  return blips;
}

void Teleport(Caller& call, u32 ped, float x, float y, float z) {
  if (call.Call("IS_PED_IN_ANY_VEHICLE", {ped, 0})) {
    call.Call("SET_PED_COORDS_KEEP_VEHICLE", {ped, F(x), F(y), F(z)});
  } else {
    call.Call("SET_ENTITY_COORDS", {ped, F(x), F(y), F(z), 1, 0, 0, 1});
  }
}

void Run(Caller& call, const std::string& text) {
  std::istringstream in(text);
  std::string verb;
  in >> verb;
  const u32 player = call.Call("PLAYER_ID", {});
  const u32 ped = call.Call("PLAYER_PED_ID", {});
  if (verb == "n") {
    std::string name, word;
    in >> name;
    std::vector<u32> words;
    int strings = 0;
    while (in >> word) {
      if (word == "ped") {
        words.push_back(ped);
      } else if (word == "player") {
        words.push_back(player);
      } else if (word == "veh") {
        words.push_back(call.Call("GET_VEHICLE_PED_IS_IN", {ped, 0}));
      } else if (word[0] == '@') {
        words.push_back(call.GuestString(word.substr(1), strings++));
      } else if (word[0] == '#') {
        words.push_back(HashName(word.substr(1)));
      } else if (word.find('.') != std::string::npos) {
        words.push_back(F(std::strtof(word.c_str(), nullptr)));
      } else {
        words.push_back(static_cast<u32>(std::strtoll(word.c_str(), nullptr, 0)));
      }
    }
    call.Call(name, words);
    std::fprintf(stderr, "cmd: %s -> %d (0x%08X) | %f %f %f\n", name.c_str(),
                 static_cast<int>(call.result[0]), call.result[0], call.Float(0), call.Float(1),
                 call.Float(2));
  } else if (verb == "tp") {
    float x = 0, y = 0, z = 0, heading = -1;
    in >> x >> y >> z >> heading;
    Teleport(call, ped, x, y, z);
    if (heading >= 0) {
      const u32 car = call.Call("GET_VEHICLE_PED_IS_IN", {ped, 0});
      call.Call("SET_ENTITY_HEADING", {car ? car : ped, F(heading)});
    }
  } else if (verb == "blips") {
    int i = 0;
    for (const Blip& blip : ListBlips(call)) {
      std::fprintf(stderr, "cmd: blip %d sprite %u type %u colour %u entity %u at %.1f %.1f %.1f\n",
                   i++, blip.sprite, blip.type, blip.colour, blip.entity, blip.x, blip.y, blip.z);
    }
    std::fprintf(stderr, "cmd: %d blips\n", i);
  } else if (verb == "go") {
    size_t index = 0;
    in >> index;
    const std::vector<Blip> blips = ListBlips(call);
    if (index < blips.size()) {
      Teleport(call, ped, blips[index].x, blips[index].y, blips[index].z);
    }
  } else if (verb == "kill") {
    int count = 0;
    for (const Blip& blip : ListBlips(call)) {
      if (blip.type == 2 && blip.entity && blip.entity != ped) {
        const u32 alive = !call.Call("IS_ENTITY_DEAD", {blip.entity});
        // 5: the player hates them; the colour alone does not tell friend from enemy.
        const u32 relation = call.Call("GET_RELATIONSHIP_BETWEEN_PEDS", {blip.entity, ped});
        if (alive && (relation >= 4 && relation <= 5)) {
          call.Call("SET_ENTITY_HEALTH", {blip.entity, 0});
          ++count;
        }
      }
    }
    std::fprintf(stderr, "cmd: killed %d\n", count);
  } else if (verb == "pos") {
    call.Call("GET_ENTITY_COORDS", {ped, 1});
    const float x = call.Float(0), y = call.Float(1), z = call.Float(2);
    call.Call("GET_ENTITY_HEADING", {ped});
    std::fprintf(stderr, "cmd: pos %.2f %.2f %.2f heading %.1f\n", x, y, z, call.Float(0));
  } else if (verb == "output") {
    u32 output = 0;
    in >> output;
    u8* base = call.base;
    REX_STORE_U32(0x83895A48, output);
  } else if (verb == "car") {
    in >> g_car;
    call.Call("REQUEST_MODEL", {HashName(g_car)});
  } else {
    std::fprintf(stderr, "cmd: no command '%s'\n", text.c_str());
  }
}

}  // namespace

void RunConsoleCommand(const std::string& text) {
  if (text.starts_with("cheat ")) {  // at once, as the button in the iOS app does
    gtav::RequestCheat(std::strtoul(text.c_str() + 6, nullptr, 10));
    return;
  }
  std::lock_guard lock(g_mutex);
  g_commands.push_back(text);
}

// Registers a native: r3 the hash of its name, r4 its handler.
REX_EXTERN(__imp__sub_83438FE8);
REX_HOOK_RAW(sub_83438FE8) {
  g_natives[ctx.r3.u32] = ctx.r4.u32;
  __imp__sub_83438FE8(ctx, base);
}

// PLAYER_PED_ID, which the scripts call all the time: runs one waiting command first, as if the
// calling script had asked for it.
REX_EXTERN(__imp__sub_82DB2118);
REX_HOOK_RAW(sub_82DB2118) {
  thread_local bool running = false;
  if (!running) {
    running = true;
    std::string command;
    {
      std::lock_guard lock(g_mutex);
      if (!g_commands.empty()) {
        command = g_commands.front();
        g_commands.pop_front();
      }
    }
    Caller call{ctx, base};
    if (!command.empty()) {
      Run(call, command);
    }
    if (!g_car.empty() && call.Call("HAS_MODEL_LOADED", {HashName(g_car)})) {
      const u32 ped = call.Call("PLAYER_PED_ID", {});
      call.Call("GET_ENTITY_COORDS", {ped, 1});
      const u32 x = call.result[0], y = call.result[1], z = call.result[2];
      const u32 heading = call.Call("GET_ENTITY_HEADING", {ped});
      const u32 car = call.Call("CREATE_VEHICLE", {HashName(g_car), x, y, z, heading, 0, 0, 0});
      call.Call("SET_PED_INTO_VEHICLE", {ped, car, 0xFFFFFFFFu});
      call.Call("SET_VEHICLE_ENGINE_ON", {car, 1, 1});
      std::fprintf(stderr, "cmd: car %s is %u\n", g_car.c_str(), car);
      g_car.clear();
    }
    running = false;
  }
  __imp__sub_82DB2118(ctx, base);
}
