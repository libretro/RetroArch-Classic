/* Copyright  (C) 2010-2019 The RetroArch team
 *
 * ---------------------------------------------------------------------------------------
 * The following license statement only applies to this file (core_updater_list.c).
 * ---------------------------------------------------------------------------------------
 *
 * Permission is hereby granted, free of charge,
 * to any person obtaining a copy of this software and associated documentation files (the "Software"),
 * to deal in the Software without restriction, including without limitation the rights to
 * use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software,
 * and to permit persons to whom the Software is furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.
 * IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY,
 * WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
 */

#include <file/file_path.h>
#include <string/stdstring.h>
#include <lists/string_list.h>
#include <net/net_http.h>
#include <array/rbuf.h>
#include <retro_miscellaneous.h>

#include "file_path_special.h"
#include "core_info.h"

#include "core_updater_list.h"

/* Holds all entries in a core updater list */
struct core_updater_list
{
   core_updater_list_entry_t *entries;
   enum core_updater_list_type type;
};

/* Cached ('global') core updater list */
static core_updater_list_t *core_list_cached = NULL;

/**
 * The type of core that this is.
 *
 * @since 2027/01/01
 */
typedef enum libretro_classic_ai_type
{
   /** Unknown. */
   LIBRETRO_CLASSIC_TYPE_UNKNOWN,

   /** Official. */
   LIBRETRO_CLASSIC_TYPE_OFFICIAL,

   /** Fork. */
   LIBRETRO_CLASSIC_TYPE_FORK,

   /** Number of types. */
   NUM_LIBRETRO_CLASSIC_TYPES,
} libretro_classic_ai_type;

/**
 * Is this an upstream or down stream core?
 *
 * @since 2027/01/01
 */
typedef enum libretro_classic_ai_stream
{
   /** Unknown. */
   LIBRETRO_CLASSIC_STREAM_UNKNOWN,

   /** Upstream maintains the core. */
   LIBRETRO_CLASSIC_STREAM_UP,

   /** Downstream (libretro) maintains the core. */
   LIBRETRO_CLASSIC_STREAM_DOWN,

   /** The number of streams. */
   NUM_LIBRETRO_CLASSIC_STREAMS,
} libretro_classic_ai_stream;

/**
 * The level of AI usage.
 *
 * @since 2027/01/01
 */
typedef enum libretro_classic_ai_level
{
   /** Unknown. */
   LIBRETRO_CLASSIC_AI_UNKNOWN,

   /** No-AI Policy, No-AI Used. */
   LIBRETRO_CLASSIC_AI_NO_AI,

   /** No policy is in place. */
   LIBRETRO_CLASSIC_AI_NO_POLICY,

   /** Core is under maintenance. */
   LIBRETRO_CLASSIC_AI_MAINTENANCE,

   /** AI Permitted only for research. */
   LIBRETRO_CLASSIC_AI_RESEARCH_ONLY,

   /**
    * Full AI Assistance, with a human "in-the-loop".
    *
    * Criteria for this is:
    * - AI is being used, however code is being reviewed and rewritten.
    * - Generally this code is readable and organized, opposite of vibecoded
    *   where it is not readable.
    */
   LIBRETRO_CLASSIC_AI_AI_ASSISTED,

   /** Normal project, until it became vibecoded. */
   LIBRETRO_CLASSIC_AI_NOW_VIBECODED,

   /**
    * Purely vibecoded, AI is used for the entire project.
    *
    * The criteria for this is:
    * - The project lifespan is less than two years.
    * - Most of the last 100 commits are generative AI.
    * - Obvious AI usage.
    * - Very long AI generated commit messages.
    * - Multiple bursts of at least 3-4 commits within seconds of each other.
    *
    * Forks do not consider the original authors or forking point.
    */
   LIBRETRO_CLASSIC_AI_FULLY_VIBECODED,

   /** The number of AI levels. */
   NUM_LIBRETRO_CLASSIC_AI_LEVELS,
} libretro_classic_ai_level;

/**
 * A core AI classification entry.
 *
 * @since 2027/01/01
 */
typedef struct libretro_classic_ai_entry
{
   /** The name of the core. */
   char* coreName;

   /** The type of core this is. */
   libretro_classic_ai_type type;

   /** The stream of this core. */
   libretro_classic_ai_stream stream;

   /** The level of AI usage. */
   libretro_classic_ai_level level;
} libretro_classic_ai_entry;

/** Macro to more easily set the AI level. */
#define LC_AI(name, type, stream, level) \
   {name, LIBRETRO_CLASSIC_TYPE_##type, \
   LIBRETRO_CLASSIC_STREAM_##stream, LIBRETRO_CLASSIC_AI_##level}

/**
 * Classification of cores in regard to their AI usage, this list is derived
 * from the list of libretro-super cores.
 *
 * NOTE: This audited list is not perfect and there will likely be some
 * inaccuracies, naturally these should be reported.
 *
 * @since 2027/01/01
 */
static const libretro_classic_ai_entry libretro_classic_ai_cores[] =
{
   LC_AI("00_example",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("2048",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("3dengine",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("81",
      FORK, DOWN, AI_ASSISTED),
   LC_AI("86box",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("a5200",
      FORK, DOWN, AI_ASSISTED),
   LC_AI("advanced_tests",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("amiarcadia",
      FORK, UP, FULLY_VIBECODED),
   LC_AI("amiberry",
      OFFICIAL, UP, NOW_VIBECODED),
   LC_AI("anarch",
      OFFICIAL, UP, NO_POLICY),
   LC_AI("anybor",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("anygm",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("applewin",
      FORK, UP, AI_ASSISTED),
   LC_AI("ardens",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("arduous",
      FORK, DOWN, MAINTENANCE),
   LC_AI("armsx2",
      FORK, UP, FULLY_VIBECODED),
   LC_AI("arq_snes",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("atari800",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("azahar",
      OFFICIAL, UP, RESEARCH_ONLY),
   LC_AI("azahar_splitscreen",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("b2",
      FORK, UP, AI_ASSISTED),
   LC_AI("bbkemu",
      OFFICIAL, UP, FULLY_VIBECODED),
   LC_AI("beetle_saturn",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("bennugd",
      FORK, UP, AI_ASSISTED),
   LC_AI("bk",
      FORK, DOWN, MAINTENANCE),
   LC_AI("blastem",
      FORK, DOWN, NOW_VIBECODED),
   LC_AI("bluemsx",
      FORK, DOWN, NOW_VIBECODED),
   LC_AI("bnes",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("boom3",
      FORK, DOWN, FULLY_VIBECODED),
   LC_AI("boytacean",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("brimir",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("bsnes2014_accuracy",
      FORK, DOWN, MAINTENANCE),
   LC_AI("bsnes2014_balanced",
      FORK, DOWN, MAINTENANCE),
   LC_AI("bsnes2014_performance",
      FORK, DOWN, MAINTENANCE),
   LC_AI("bsnes_cplusplus98",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("bsnes_hd_beta",
      FORK, UP, MAINTENANCE),
   LC_AI("bsnes-jg",
      FORK, DOWN, AI_ASSISTED),
   LC_AI("bsnes",
      FORK, DOWN, MAINTENANCE),
   LC_AI("bsnes_mercury_accuracy",
      FORK, DOWN, MAINTENANCE),
   LC_AI("bsnes_mercury_balanced",
      FORK, DOWN, MAINTENANCE),
   LC_AI("bsnes_mercury_performance",
      FORK, DOWN, MAINTENANCE),
   LC_AI("cannonball",
      FORK, DOWN, NOW_VIBECODED),
   LC_AI("cap32",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("cdi2015",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("cemu",
      FORK, UP, FULLY_VIBECODED),
   LC_AI("chailove",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("chimerasnes",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("citra2018",
      FORK, DOWN, MAINTENANCE),
   LC_AI("citra_canary",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("citra",
      FORK, DOWN, MAINTENANCE),
   LC_AI("clownmdemu",
      OFFICIAL, UP, NO_POLICY),
   LC_AI("colortvgame",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("coolbaremu",
      OFFICIAL, UP, FULLY_VIBECODED),
   LC_AI("craft",
      FORK, DOWN, MAINTENANCE),
   LC_AI("crocods",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("cruzes",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("cubspielecom",
      OFFICIAL, UP, FULLY_VIBECODED),
   LC_AI("daphne",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("desmume2015",
      FORK, DOWN, MAINTENANCE),
   LC_AI("desmume",
      FORK, DOWN, MAINTENANCE),
   LC_AI("dice",
      OFFICIAL, UP, NO_POLICY),
   LC_AI("dingooemu",
      OFFICIAL, UP, FULLY_VIBECODED),
   LC_AI("dinothawr",
      FORK, DOWN, NOW_VIBECODED),
   LC_AI("directxbox",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("dirksimple",
      OFFICIAL, UP, NO_POLICY),
   LC_AI("dolphin_launcher",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("dolphin",
      FORK, DOWN, NOW_VIBECODED),
   LC_AI("dosbox_core",
      FORK, DOWN, MAINTENANCE),
   LC_AI("dosbox",
      FORK, DOWN, MAINTENANCE),
   LC_AI("dosbox_pure",
      OFFICIAL, UP, NO_AI),
   LC_AI("dosbox_staging",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("dosbox_svn_ce",
      FORK, DOWN, UNKNOWN),
   LC_AI("dosbox_svn",
      FORK, DOWN, NOW_VIBECODED),
   LC_AI("DoubleCherryGB",
      FORK, DOWN, NOW_VIBECODED),
   LC_AI("doukutsu_rs",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("duckstation",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("easyrpg",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("ecwolf",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("eduke32",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("eka2l1",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("emucv",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("emuscv",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("emux_chip8",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("emux_gb",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("emux_nes",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("emux_sms",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("ep128emu_core",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("eternal",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("fake08",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("fbalpha2012_cps1",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("fbalpha2012_cps2",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("fbalpha2012_cps3",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("fbalpha2012",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("fbalpha2012_neogeo",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("fbneo_cps12",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("fbneo",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("fbneo_neogeo",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("fceumm",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("ffmpeg",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("fixgb",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("fixnes",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("flashem",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("flycast_gles2",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("flycast",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("fmsx",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("freechaf",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("freeintv",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("FreeIntvTSOverlay",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("freej2me",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("freej2me_plus",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("frodo",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("fsuae",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("funacan",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("fuse",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("galaksija",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("gam4980",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("gambatte",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("gametank",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("gba_ds",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("gearboy",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("gearcoleco",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("geardox",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("geargrafx",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("gearlynx",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("gearsystem",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("geartowns",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("genesis_plus_gx",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("genesis_plus_gx_wide",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("geolith",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("gloopy",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("gme",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("gong",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("gpsp",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("gw",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("hakux-lr",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("handy",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("hatari2014",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("hatarib",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("hatari",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("hbmame",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("higan_sfc",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("holani",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("hyperscanemu",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("hypseushw",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("imageviewer",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("irogb",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("ishiiruka",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("jaxe",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("jgenesis",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("jollycv",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("jraemu",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("jumpnbump",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("kronos",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("lavaxemu",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("linuxloader",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("lisaem",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("livadix",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("lotusgba",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("lotusgb",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("lowresnx",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("lutro",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("m2000",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("makecode_arcade",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("mame2000",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("mame2003",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("mame2003_midway",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("mame2003_plus",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("mame2009",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("mame2010",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("mame2015",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("mame2016",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("mamearcade",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("mame",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("mamemess",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("mcsoftserve",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("mednafen_gba",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("mednafen_lynx",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("mednafen_ngp",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("mednafen_pce_fast",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("mednafen_pce",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("mednafen_pcfx",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("mednafen_psx_hw",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("mednafen_psx",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("mednafen_saturn",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("mednafen_snes",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("mednafen_supafaust",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("mednafen_supergrafx",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("mednafen_vb",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("mednafen_wswan",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("melondsds",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("melonds",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("mesen2",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("mesen",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("mesen-s",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("mess2015",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("meteor",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("mgba",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("mgba_splitscreen",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("minivmac",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("mkxp-z",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("mojozork",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("moonlight",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("mpv",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("mrboom",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("mrpemu",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("mu",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("mupen64plus_next_develop",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("mupen64plus_next_gles2",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("mupen64plus_next_gles3",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("mupen64plus_next",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("my386",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("n64emu",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("nano_j2me",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("native32emu",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("nekop2",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("neocd",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("nes",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("nestopia",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("noods",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("np2kai",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("nside_sfc_balanced",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("nuance",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("numero",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("nxengine",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("o2em",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("oberon",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("odin",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("omicron",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("onscripter",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("onsyuri",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("opencdi",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("openlara",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("openmsx",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("open-source-notices.info",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("opentyrian",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("opera",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("oricutron",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("panda3ds",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("parallel_dc",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("parallel_gx1",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("parallel_gx2",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("parallel_n64_debug",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("parallel_n64",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("parallel_ps3",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("parallel_ps4",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("parallel_psp",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("parallel_xbox360",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("parallel_xbox",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("pascal_pong",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("pcee2",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("pcem",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("pcsx1",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("pcsx2",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("pcsx_rearmed_interpreter",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("pcsx_rearmed",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("pcsx_rearmed_neon",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("pd777",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("picodrive",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("piece",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("playdiaemu",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("play",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("pocketcdg",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("pokemini",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("pokket",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("pom2",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("portux",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("potator",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("ppsspp",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("prboom",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("prosystem",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("puae2021",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("puae",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("puzzlescript",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("px68k",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("qemu",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("quasi88",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("quicknes",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("race",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("radio",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("redbook",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("reminiscence",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("remotejoy",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("retro8",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("retrodream",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("riverhorse",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("romcleaner",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("rp6502",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("rpcs3",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("rustation",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("rust_dos",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("rustynes",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("rvvm",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("sameboy",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("same_cdi",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("sameduck",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("scummvm",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("sdlpal",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("shadps4",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("simcp",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("skyemu",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("sm2",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("smsplus",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("snes9x2002",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("snes9x2005",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("snes9x2005_plus",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("snes9x2010",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("snes9x",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("snowfishemu",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("spmp8000emu",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("squirreljme",
      OFFICIAL, UP, NO_AI),
   LC_AI("stella2014",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("stella2023",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("stella",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("stonesoup",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("superbroswar",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("supermodel",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("supersnes9x",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("swanstation",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("syobonaction",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("tamalibretro",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("tempgba",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("testaudio_callback",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("testaudio_no_callback",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("testaudio_playback_wav",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("testgl_compute_shaders",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("testgl_ff",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("testgl",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("testinput_buttontest",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("test",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("test_netplay",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("testretroluxury",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("testsw",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("testsw_vram",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("testvulkan_async_compute",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("testvulkan",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("tgbdual",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("tgpulse_next_m1",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("theodore",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("thepowdertoy",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("tia",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("tic80",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("trident",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("tyrquake",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("uae4arm",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("ume2015",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("uw8",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("uxn",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("uzdoom",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("uzem",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("vaporspec",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("vbam",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("vba_next",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("v_bear",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("vecx",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("vemulator",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("vice_x128",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("vice_x64dtv",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("vice_x64",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("vice_x64sc",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("vice_xcbm2",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("vice_xcbm5x0",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("vice_xpet",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("vice_xplus4",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("vice_xscpu64",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("vice_xvic",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("video_capture",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("video_processor",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("vidtest",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("vircon32",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("virtualjaguar",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("virtualxt",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("vita3k",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("vitaquake2",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("vitaquake2-rogue",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("vitaquake2-xatrix",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("vitaquake2-zaero",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("vitaquake3",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("vitavoyager",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("vxpemu",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("wasm4",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("wqxemu",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("x16emu",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("x1",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("x64sdl",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("xemu",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("xenia_edge",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("xrick",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("yabasanshiro",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("yabause",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("yap8c",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("yaps2",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("ymir",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("zcdi",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("zesarpcw",
      UNKNOWN, UNKNOWN, UNKNOWN),
   LC_AI("zmaeeemu",
      UNKNOWN, UNKNOWN, UNKNOWN),

   /* End. */
   {NULL, NUM_LIBRETRO_CLASSIC_AI_LEVELS},
};

#undef LC_AI

/**************************************/
/* Initialisation / De-Initialisation */
/**************************************/

/* Frees contents of specified core updater
 * list entry */
static void core_updater_list_free_entry(core_updater_list_entry_t *entry)
{
   if (!entry)
      return;

   if (entry->remote_filename)
   {
      free(entry->remote_filename);
      entry->remote_filename = NULL;
   }

   if (entry->remote_core_path)
   {
      free(entry->remote_core_path);
      entry->remote_core_path = NULL;
   }

   if (entry->local_core_path)
   {
      free(entry->local_core_path);
      entry->local_core_path = NULL;
   }

   if (entry->local_info_path)
   {
      free(entry->local_info_path);
      entry->local_info_path = NULL;
   }

   if (entry->display_name)
   {
      free(entry->display_name);
      entry->display_name = NULL;
   }

   if (entry->description)
   {
      free(entry->description);
      entry->description = NULL;
   }

   if (entry->licenses_list)
   {
      string_list_free(entry->licenses_list);
      entry->licenses_list = NULL;
   }
}

/* Creates a new, empty core updater list.
 * Returns a handle to a new core_updater_list_t object
 * on success, otherwise returns NULL. */
core_updater_list_t *core_updater_list_init(void)
{
   /* Create core updater list */
   core_updater_list_t *core_list = (core_updater_list_t*)
         malloc(sizeof(*core_list));

   if (!core_list)
      return NULL;

   /* Initialise members */
   core_list->entries = NULL;
   core_list->type    = CORE_UPDATER_LIST_TYPE_UNKNOWN;

   return core_list;
}

/* Resets (removes all entries of) specified core
 * updater list */
void core_updater_list_reset(core_updater_list_t *core_list)
{
   if (!core_list)
      return;

   if (core_list->entries)
   {
      size_t i;

      for (i = 0; i < RBUF_LEN(core_list->entries); i++)
         core_updater_list_free_entry(&core_list->entries[i]);

      RBUF_FREE(core_list->entries);
   }

   core_list->type = CORE_UPDATER_LIST_TYPE_UNKNOWN;
}

/* Frees specified core updater list */
void core_updater_list_free(core_updater_list_t *core_list)
{
   if (!core_list)
      return;

   core_updater_list_reset(core_list);
   free(core_list);
}

/***************/
/* Cached List */
/***************/

/* Creates a new, empty cached core updater list
 * (i.e. 'global' list).
 * Returns false in the event of an error. */
bool core_updater_list_init_cached(void)
{
   /* Free any existing cached core updater list */
   if (core_list_cached)
   {
      core_updater_list_free(core_list_cached);
      core_list_cached = NULL;
   }

   core_list_cached = core_updater_list_init();

   if (!core_list_cached)
      return false;

   return true;
}

/* Fetches cached core updater list */
core_updater_list_t *core_updater_list_get_cached(void)
{
   if (core_list_cached)
      return core_list_cached;

   return NULL;
}

/* Frees cached core updater list */
void core_updater_list_free_cached(void)
{
   core_updater_list_free(core_list_cached);
   core_list_cached = NULL;
}

/***********/
/* Getters */
/***********/

/* Returns number of entries in core updater list */
size_t core_updater_list_size(core_updater_list_t *core_list)
{
   if (!core_list)
      return 0;

   return RBUF_LEN(core_list->entries);
}

/* Returns 'type' (core delivery method) of
 * specified core updater list */
enum core_updater_list_type core_updater_list_get_type(
      core_updater_list_t *core_list)
{
   if (!core_list)
      return CORE_UPDATER_LIST_TYPE_UNKNOWN;

   return core_list->type;
}

/* Fetches core updater list entry corresponding
 * to the specified entry index.
 * Returns false if index is invalid. */
bool core_updater_list_get_index(
      core_updater_list_t *core_list,
      size_t idx,
      const core_updater_list_entry_t **entry)
{
   if (!core_list || !entry)
      return false;

   if (idx >= RBUF_LEN(core_list->entries))
      return false;

   *entry = &core_list->entries[idx];

   return true;
}

/* Fetches core updater list entry corresponding
 * to the specified remote core filename.
 * Returns false if core is not found. */
bool core_updater_list_get_filename(
      core_updater_list_t *core_list,
      const char *remote_filename,
      const core_updater_list_entry_t **entry)
{

   if (core_list && entry && !string_is_empty(remote_filename))
   {
      size_t num_entries = RBUF_LEN(core_list->entries);

      if (num_entries >= 1)
      {
         size_t i;
         /* Search for specified filename */
         for (i = 0; i < num_entries; i++)
         {
            core_updater_list_entry_t *current_entry = &core_list->entries[i];

            if (string_is_empty(current_entry->remote_filename))
               continue;

            if (string_is_equal(remote_filename, current_entry->remote_filename))
            {
               *entry = current_entry;
               return true;
            }
         }
      }
   }

   return false;
}

/* Fetches core updater list entry corresponding
 * to the specified core.
 * Returns false if core is not found. */
bool core_updater_list_get_core(
      core_updater_list_t *core_list,
      const char *local_core_path,
      const core_updater_list_entry_t **entry)
{
   bool resolve_symlinks;
   size_t num_entries;
   size_t i;
   char real_core_path[PATH_MAX_LENGTH];

   if (!core_list || !entry || string_is_empty(local_core_path))
      return false;
   if ((num_entries = RBUF_LEN(core_list->entries)) < 1)
      return false;

   /* Resolve absolute pathname of local_core_path */
   strlcpy(real_core_path, local_core_path, sizeof(real_core_path));
   /* Can't resolve symlinks when dealing with cores
    * installed via play feature delivery, because the
    * source files have non-standard file names (which
    * will not be recognised by regular core handling
    * routines) */
   resolve_symlinks = (core_list->type != CORE_UPDATER_LIST_TYPE_PFD);
   path_resolve_realpath(real_core_path, sizeof(real_core_path),
         resolve_symlinks);

   if (string_is_empty(real_core_path))
      return false;

   /* Search for specified core */
   for (i = 0; i < num_entries; i++)
   {
      core_updater_list_entry_t *current_entry = &core_list->entries[i];

      if (string_is_empty(current_entry->local_core_path))
         continue;

#ifdef _WIN32
      /* Handle case-insensitive operating systems*/
      if (string_is_equal_noncase(real_core_path, current_entry->local_core_path))
      {
#else
      if (string_is_equal(real_core_path, current_entry->local_core_path))
      {
#endif
         *entry = current_entry;
         return true;
      }
   }

   return false;
}

/***********/
/* Setters */
/***********/

/* Parses date string and adds contents to
 * specified core updater list entry */
static bool core_updater_list_set_date(
      core_updater_list_entry_t *entry, const char *date_str)
{
   char *tok, *save   = NULL;
   char *elem0        = NULL;
   char *elem1        = NULL;
   char *elem2        = NULL;
   unsigned list_size = 0;
   char *date_str_cpy = NULL;

   if (!entry || string_is_empty(date_str))
      return false;

   date_str_cpy = strdup(date_str);

   /* Split date string into component values */
   if ((tok = strtok_r(date_str_cpy, "-", &save)))
   {
      elem0 = strdup(tok);
      list_size++;
   }
   if ((tok = strtok_r(NULL, "-", &save)))
   {
      elem1 = strdup(tok);
      list_size++;
   }
   if ((tok = strtok_r(NULL, "-", &save)))
   {
      elem2 = strdup(tok);
      list_size++;
   }
   free(date_str_cpy);

   /* Date string must have 3 values:
    * [year] [month] [day] */
   if (list_size < 3)
   {
      if (elem0)
         free(elem0);
      if (elem1)
         free(elem1);
      if (elem2)
         free(elem2);

      return false;
   }

   /* Convert date string values */
   entry->date.year  = string_to_unsigned(elem0);
   entry->date.month = string_to_unsigned(elem1);
   entry->date.day   = string_to_unsigned(elem2);

   /* Clean up */
   free(elem0);
   free(elem1);
   free(elem2);

   return true;
}

/* Parses crc string and adds value to
 * specified core updater list entry */
static bool core_updater_list_set_crc(
      core_updater_list_entry_t *entry, const char *crc_str)
{
   uint32_t crc;

   if (!entry || string_is_empty(crc_str))
      return false;

   if ((crc = (uint32_t)string_hex_to_unsigned(crc_str)) == 0)
      return false;

   entry->crc = crc;

   return true;
}

/* Parses core filename string and adds all
 * associated paths to the specified core
 * updater list entry */
static bool core_updater_list_set_paths(
      core_updater_list_entry_t *entry,
      const char *path_dir_libretro,
      const char *path_libretro_info,
      const char *network_buildbot_url,
      const char *filename_str,
      enum core_updater_list_type list_type)
{
   char *last_underscore                  = NULL;
   char *tmp_url                          = NULL;
   bool is_archive                        = true;
   /* Can't resolve symlinks when dealing with cores
    * installed via play feature delivery, because the
    * source files have non-standard file names (which
    * will not be recognised by regular core handling
    * routines) */
   char remote_core_path[PATH_MAX_LENGTH];
   char local_core_path[PATH_MAX_LENGTH];
   char local_info_path[PATH_MAX_LENGTH];
   bool resolve_symlinks = (list_type != CORE_UPDATER_LIST_TYPE_PFD);

   if (  !entry
       || string_is_empty(filename_str)
       || string_is_empty(path_dir_libretro)
       || string_is_empty(path_libretro_info))
      return false;

   /* Only buildbot cores require the buildbot URL */
   if ((list_type == CORE_UPDATER_LIST_TYPE_BUILDBOT) &&
       string_is_empty(network_buildbot_url))
      return false;

   /* Check whether remote file is an archive */
   is_archive = path_is_compressed_file(filename_str);

   /* remote_filename */
   if (entry->remote_filename)
   {
      free(entry->remote_filename);
      entry->remote_filename = NULL;
   }

   entry->remote_filename = strdup(filename_str);

   /* remote_core_path
    * > Leave blank if this is not a buildbot core */
   if (list_type == CORE_UPDATER_LIST_TYPE_BUILDBOT)
   {
      fill_pathname_join_special(
            remote_core_path,
            network_buildbot_url,
            filename_str,
            sizeof(remote_core_path));

      /* > Apply proper URL encoding (messy...) */
      tmp_url             = strdup(remote_core_path);
      remote_core_path[0] = '\0';
      net_http_urlencode_full(
            remote_core_path, tmp_url, sizeof(remote_core_path));
      if (tmp_url)
         free(tmp_url);
   }

   if (entry->remote_core_path)
   {
      free(entry->remote_core_path);
      entry->remote_core_path = NULL;
   }

   entry->remote_core_path = strdup(remote_core_path);

   fill_pathname_join_special(
         local_core_path,
         path_dir_libretro,
         filename_str,
         sizeof(local_core_path));

   if (is_archive)
      path_remove_extension(local_core_path);

   path_resolve_realpath(local_core_path, sizeof(local_core_path),
         resolve_symlinks);

   if (entry->local_core_path)
   {
      free(entry->local_core_path);
      entry->local_core_path = NULL;
   }

   entry->local_core_path = strdup(local_core_path);

   fill_pathname_join_special(
         local_info_path,
         path_libretro_info,
         filename_str,
         sizeof(local_info_path));
   path_remove_extension(local_info_path);

   if (is_archive)
      path_remove_extension(local_info_path);

   /* > Remove any non-standard core filename
    *   additions (i.e. info files end with
    *   '_libretro' but core files may have
    *   a platform specific addendum,
    *   e.g. '_android')*/
   last_underscore = (char*)strrchr(local_info_path, '_');

   if (!string_is_empty(last_underscore))
      if (!string_is_equal(last_underscore, "_libretro"))
         *last_underscore = '\0';

   /* > Add proper file extension */
   strlcat(
         local_info_path,
         FILE_PATH_CORE_INFO_EXTENSION,
         sizeof(local_info_path));

   if (entry->local_info_path)
   {
      free(entry->local_info_path);
      entry->local_info_path = NULL;
   }

   entry->local_info_path = strdup(local_info_path);

   return true;
}

/* Reads info file associated with core and
 * adds relevant information to updater list
 * entry */
static bool core_updater_list_set_core_info(
      core_updater_list_entry_t *entry,
      const char *local_info_path,
      const char *filename_str)
{
   core_updater_info_t *core_info = NULL;

   if (  !entry
       || string_is_empty(local_info_path)
       || string_is_empty(filename_str))
      return false;

   /* Clear any existing core info */
   if (entry->display_name)
   {
      free(entry->display_name);
      entry->display_name = NULL;
   }

   if (entry->description)
   {
      free(entry->description);
      entry->description = NULL;
   }

   if (entry->licenses_list)
   {
      /* Note: We can safely leave this as NULL if
       * the core info file is invalid */
      string_list_free(entry->licenses_list);
      entry->licenses_list = NULL;
   }

   entry->is_experimental = false;

   /* Read core info file
    * > Note: It's a bit rubbish that we have to
    *   read the actual core info files here...
    *   Would be better to cache this globally
    *   (at present, we only cache info for
    *    *installed* cores...) */
   if ((core_info = core_info_get_core_updater_info(local_info_path)))
   {
      /* display_name + is_experimental */
      if (!string_is_empty(core_info->display_name))
      {
         entry->display_name    = strdup(core_info->display_name);
         entry->is_experimental = core_info->is_experimental;
      }
      else
      {
         /* If display name is blank, use core filename and
          * assume core is experimental (i.e. all 'fit for consumption'
          * cores must have a valid/complete core info file) */
         entry->display_name    = strdup(filename_str);
         entry->is_experimental = true;
      }

      /* description */
      if (!string_is_empty(core_info->description))
         entry->description     = strdup(core_info->description);
      else
         entry->description     = strldup("", sizeof(""));

      /* licenses_list */
      if (!string_is_empty(core_info->licenses))
         entry->licenses_list   = string_split(core_info->licenses, "|");

      /* Clean up */
      core_info_free_core_updater_info(core_info);
   }
   else
   {
      /* If info file is missing, use core filename and
       * assume core is experimental (i.e. all 'fit for consumption'
       * cores must have a valid/complete core info file) */
      entry->display_name       = strdup(filename_str);
      entry->is_experimental    = true;
      entry->description        = strldup("", sizeof(""));
   }

   return true;
}

/* Adds entry to the end of the specified core
 * updater list
 * NOTE: Entry string values are passed by
 * reference - *do not free the entry passed
 * to this function* */
static bool core_updater_list_push_entry(
      core_updater_list_t *core_list, core_updater_list_entry_t *entry)
{
   core_updater_list_entry_t *list_entry = NULL;
   size_t num_entries;

   if (!core_list || !entry)
      return false;

   /* Get current number of list entries */
   num_entries = RBUF_LEN(core_list->entries);

   /* Attempt to allocate memory for new entry */
   if (!RBUF_TRYFIT(core_list->entries, num_entries + 1))
      return false;

   /* Allocation successful - increment array size */
   RBUF_RESIZE(core_list->entries, num_entries + 1);

   /* Get handle of new entry at end of list, and
    * zero-initialise members */
   list_entry = &core_list->entries[num_entries];
   memset(list_entry, 0, sizeof(*list_entry));

   /* Assign paths */
   list_entry->remote_filename  = entry->remote_filename;
   list_entry->remote_core_path = entry->remote_core_path;
   list_entry->local_core_path  = entry->local_core_path;
   list_entry->local_info_path  = entry->local_info_path;

   /* Assign core info */
   list_entry->display_name     = entry->display_name;
   list_entry->description      = entry->description;
   list_entry->licenses_list    = entry->licenses_list;
   list_entry->is_experimental  = entry->is_experimental;

   /* Copy crc */
   list_entry->crc              = entry->crc;

   /* Copy date */
   memcpy(&list_entry->date, &entry->date, sizeof(core_updater_list_date_t));

   return true;
}

/* Parses the contents of a single buildbot
 * core listing and adds it to the specified
 * core updater list */
static void core_updater_list_add_entry(
      core_updater_list_t *core_list,
      const char *path_dir_libretro,
      const char *path_libretro_info,
      const char *network_buildbot_url,
      const char *date_str,
      const char *crc_str,
      const char *filename_str)
{
   const core_updater_list_entry_t *search_entry = NULL;
   core_updater_list_entry_t entry               = {0};

   /* Check whether core file is already included
    * in the list (this is *not* an error condition,
    * it just means we can skip the current listing) */
   if (core_updater_list_get_filename(core_list,
         filename_str, &search_entry))
      goto error;

   /* Parse individual listing strings */
   if (!core_updater_list_set_date(&entry, date_str))
      goto error;

   if (!core_updater_list_set_crc(&entry, crc_str))
      goto error;

   if (!core_updater_list_set_paths(
            &entry,
            path_dir_libretro,
            path_libretro_info,
            network_buildbot_url,
            filename_str,
            CORE_UPDATER_LIST_TYPE_BUILDBOT))
      goto error;

   if (!core_updater_list_set_core_info(
         &entry,
         entry.local_info_path,
         filename_str))
      goto error;

   /* Add entry to list */
   if (!core_updater_list_push_entry(core_list, &entry))
      goto error;

   return;

error:
   /* This is not a *fatal* error - it just
    * means one of the following:
    * - The current line of entry text received
    *   from the buildbot is broken somehow
    *   (could be the case that the network buffer
    *    wasn't large enough to cache the entire
    *    string, so the last line was truncated)
    * - We had insufficient memory to allocate a new
    *   entry in the core updater list
    * In either case, the current entry is discarded
    * and we move on to the next one
    * (network transfers are fishy business, so we
    * choose to ignore this sort of error - don't
    * want the whole fetch to fail because of a
    * trivial glitch...) */
   core_updater_list_free_entry(&entry);
}

/* Core updater list qsort helper function */
static int core_updater_list_qsort_func(
      const core_updater_list_entry_t *a, const core_updater_list_entry_t *b)
{
   if (!a || !b)
      return 0;

   if (string_is_empty(a->display_name) || string_is_empty(b->display_name))
      return 0;

   return strcasecmp(a->display_name, b->display_name);
}

/* Sorts core updater list into alphabetical order */
static void core_updater_list_qsort(core_updater_list_t *core_list)
{
   size_t num_entries;

   if (!core_list)
      return;
   if ((num_entries = RBUF_LEN(core_list->entries)) < 2)
      return;
   if (core_list->entries)
      qsort(
         core_list->entries, num_entries,
         sizeof(core_updater_list_entry_t),
         (int (*)(const void *, const void *))
               core_updater_list_qsort_func);
}

/* Reads the contents of a buildbot core list
 * network request into the specified
 * core_updater_list_t object.
 * Returns false in the event of an error. */
bool core_updater_list_parse_network_data(
      core_updater_list_t *core_list,
      const char *path_dir_libretro,
      const char *path_libretro_info,
      const char *network_buildbot_url,
      const char *data, size_t len)
{
   char *tok, *save   = NULL;
   unsigned list_size = 0;
   char *data_buf     = NULL;

   /* Sanity check */
   if (!core_list || string_is_empty(data) || (len < 1))
      return false;

   /* We're populating a list 'from scratch' - remove
    * any existing entries */
   core_updater_list_reset(core_list);

   /* Input data string is not terminated - have
    * to copy it to a temporary buffer... */
   if (!(data_buf = (char*)malloc((len + 1) * sizeof(char))))
      return false;

   memcpy(data_buf, data, len * sizeof(char));
   data_buf[len] = '\0';

   list_size     = string_count_occurrences_single_character(data_buf, '\n');

   if (list_size < 1)
   {
      free(data_buf);
      return false;
   }

   /* Split network listing request into lines */
   /* Loop over lines */
   for (tok = strtok_r(data_buf, "\n", &save); tok;
        tok = strtok_r(NULL, "\n", &save))
   {
      char *tok2, *save2 = NULL;
      char *elem0        = NULL;
      char *elem1        = NULL;
      char *elem2        = NULL;
      char *line_cpy     = NULL;
      const char *line   = tok;

      if (string_is_empty(line))
         continue;

      line_cpy = strdup(line);

      /* Split line into listings info components */
      if ((tok2 = strtok_r(line_cpy, " ", &save2)))
         elem0 = strdup(tok2); /* date */
      if ((tok2 = strtok_r(NULL, " ", &save2)))
         elem1 = strdup(tok2); /* crc  */
      if ((tok2 = strtok_r(NULL, " ", &save2)))
         elem2 = strdup(tok2); /* filename */

      free(line_cpy);

      /* Parse listings info and add to core updater
       * list */
      /* > Listings must have 3 entries:
       *   [date] [crc] [filename] */
      if (     !string_is_empty(elem0)
            && !string_is_empty(elem1)
            && !string_is_empty(elem2))
         core_updater_list_add_entry(
               core_list,
               path_dir_libretro,
               path_libretro_info,
               network_buildbot_url,
               elem0, elem1, elem2);

      /* Clean up */
      free(elem0);
      free(elem1);
      free(elem2);
   }

   /* Temporary data buffer is no longer required */
   free(data_buf);
   data_buf = NULL;

   /* Sanity check */
   if (RBUF_LEN(core_list->entries) < 1)
      return false;

   /* Sort completed list */
   core_updater_list_qsort(core_list);

   /* Set list type */
   core_list->type = CORE_UPDATER_LIST_TYPE_BUILDBOT;

   return true;
}

/* Parses a single play feature delivery core
 * listing and adds it to the specified core
 * updater list */
static void core_updater_list_add_pfd_entry(
      core_updater_list_t *core_list,
      const char *path_dir_libretro,
      const char *path_libretro_info,
      const char *filename_str)
{
   const core_updater_list_entry_t *search_entry = NULL;
   core_updater_list_entry_t entry               = {0};

   if (!core_list || string_is_empty(filename_str))
      goto error;

   /* Check whether core file is already included
    * in the list (this is *not* an error condition,
    * it just means we can skip the current listing) */
   if (core_updater_list_get_filename(core_list,
         filename_str, &search_entry))
      goto error;

   /* Note: Play feature delivery cores have no
    * timestamp or CRC info - leave these fields
    * zero initialised */

   /* Populate entry fields */
   if (!core_updater_list_set_paths(
            &entry,
            path_dir_libretro,
            path_libretro_info,
            NULL,
            filename_str,
            CORE_UPDATER_LIST_TYPE_PFD))
      goto error;

   if (!core_updater_list_set_core_info(
         &entry,
         entry.local_info_path,
         filename_str))
      goto error;

   /* Add entry to list */
   if (!core_updater_list_push_entry(core_list, &entry))
      goto error;

   return;

error:
   /* This is not a *fatal* error - it just
    * means one of the following:
    * - The core listing entry obtained from the
    *   play feature delivery interface is broken
    *   somehow
    * - We had insufficient memory to allocate a new
    *   entry in the core updater list
    * In either case, the current entry is discarded
    * and we move on to the next one */
   core_updater_list_free_entry(&entry);
}

/* Reads the list of cores currently available
 * via play feature delivery (PFD) into the
 * specified core_updater_list_t object.
 * Returns false in the event of an error. */
bool core_updater_list_parse_pfd_data(
      core_updater_list_t *core_list,
      const char *path_dir_libretro,
      const char *path_libretro_info,
      const struct string_list *pfd_cores)
{
   size_t i;

   /* Sanity check */
   if (!core_list || !pfd_cores || (pfd_cores->size < 1))
      return false;

   /* We're populating a list 'from scratch' - remove
    * any existing entries */
   core_updater_list_reset(core_list);

   /* Loop over play feature delivery core list */
   for (i = 0; i < pfd_cores->size; i++)
   {
      const char *filename_str = pfd_cores->elems[i].data;

      if (string_is_empty(filename_str))
         continue;

      /* Parse core file name and add to core
       * updater list */
      core_updater_list_add_pfd_entry(
            core_list,
            path_dir_libretro,
            path_libretro_info,
            filename_str);
   }

   /* Sanity check */
   if (RBUF_LEN(core_list->entries) < 1)
      return false;

   /* Sort completed list */
   core_updater_list_qsort(core_list);

   /* Set list type */
   core_list->type = CORE_UPDATER_LIST_TYPE_PFD;

   return true;
}
